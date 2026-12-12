#include "picoseeder.h"

#include <array>
#include <iostream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace picoseeder {

template <typename T>
using AnySeedDef =
    std::variant<std::monostate, bool, int64_t, uint64_t, double, float, std::string, std::vector<uint8_t>,
                 std::chrono::sys_time<std::chrono::seconds>, std::chrono::sys_time<std::chrono::nanoseconds>,
                 std::vector<T>, std::map<std::string, T>>;

template <template <typename> typename K>
struct Fix : K<Fix<K>> {
    using K<Fix>::K;
};

using AnySeed = Fix<AnySeedDef>;

namespace {

AnySeed Parse(std::stringstream& ss, bool use_single_float) {
    if (ss.peek() == '[') {
        ss.ignore();
        std::vector<AnySeed> a;
        while (true) {
            ss >> std::ws;
            if (ss.eof()) {
                throw std::invalid_argument{"non-closing array"};
            }
            if (ss.peek() == ']') {
                ss.ignore();
                return a;
            }
            a.push_back(Parse(ss, use_single_float));
        }
    }

    if (ss.peek() == '{') {
        ss.ignore();
        std::map<std::string, AnySeed> m;
        while (true) {
            ss >> std::ws;
            if (ss.eof()) {
                throw std::invalid_argument{"non-closing map"};
            }
            if (ss.peek() == '}') {
                ss.ignore();
                return m;
            }
            std::string k;
            ss >> k >> std::ws;
            if (ss.eof()) {
                throw std::invalid_argument{"non-paired map"};
            }
            AnySeed v = Parse(ss, use_single_float);
            m.emplace(std::move(k), std::move(v));
        }
    }

    std::string s;
    ss >> s;
    if (s.empty()) {
        throw std::invalid_argument{"empty-string unexpected"};
    }

    if (s == "null") {
        return std::monostate{};
    }
    if (s == "false") {
        return false;
    }
    if (s == "true") {
        return true;
    }

    if (('0' <= s[0] && s[0] <= '9') || s[0] == '-') {
        std::stringstream nss{s};
        if (s.find('.') != std::string::npos) {
            double d;
            nss >> d;
            if (nss.fail() || nss.peek() != std::char_traits<char>::eof()) {
                throw std::invalid_argument{"invalid floating point"};
            }
            if (use_single_float) {
                return static_cast<float>(d);
            } else {
                return d;
            }
        } else if (s[0] == '-') {
            int64_t i;
            nss >> i;
            if (nss.fail() || nss.peek() != std::char_traits<char>::eof()) {
                throw std::invalid_argument{"invalid int"};
            }
            return i;
        } else {
            uint64_t u;
            nss >> u;
            if (nss.fail() || nss.peek() != std::char_traits<char>::eof()) {
                throw std::invalid_argument{"invalid uint"};
            }
            return u;
        }
    }

    if (s.starts_with("hex:")) {
        const char* p = s.data() + 4;
        const char* end = s.data() + s.size();
        if ((end - p) % 2) {
            throw std::invalid_argument{"odd hex chars"};
        }
        std::vector<uint8_t> v;
        while (p < end) {
            uint8_t b = 0;
            for (int i = 0; i < 2; ++i) {
                int c = *p++;
                c -= '0';
                if (c < 0) {
                    throw std::invalid_argument{"less than '0'"};
                }
                if (c > 9) {
                    c -= 'A' - '0' - 10;
                    c &= ~32;
                    if (c < 10 || c >= 16) {
                        throw std::invalid_argument{"out of [A-F] or [a-f]"};
                    }
                }
                b = b << 4 | static_cast<uint8_t>(c);
            }
            v.push_back(b);
        }
        return v;
    }

    if (s.starts_with("date:")) {
        std::string ds = s.substr(5);
        std::stringstream dss{ds};
        if (ds.find('.') != std::string::npos) {
            std::chrono::sys_time<std::chrono::nanoseconds> tp;
            dss >> std::chrono::parse("%Y-%m-%dT%H:%M:%SZ", tp);
            if (dss.fail() || dss.peek() != std::char_traits<char>::eof()) {
                throw std::invalid_argument{"invalid date (contains '.')"};
            }
            return tp;
        } else {
            std::chrono::sys_time<std::chrono::seconds> tp;
            dss >> std::chrono::parse("%Y-%m-%dT%H:%M:%SZ", tp);
            if (dss.fail() || dss.peek() != std::char_traits<char>::eof()) {
                throw std::invalid_argument{"invalid date (not contains '.')"};
            }
            return tp;
        }
    }

    if (ss.fail()) {
        throw std::invalid_argument{"stringstream error"};
    }
    return s;
}

}  // namespace

void FeedLine(const std::string& line, Seeder& s, bool use_single_float) {
    std::stringstream ss{line};
    ss >> std::noskipws >> std::ws;
    while (!ss.eof()) {
        s << Parse(ss, use_single_float);
        ss >> std::ws;
    }
}

}  // namespace picoseeder

int main(int argc, const char** argv) {
    using namespace picoseeder;
    bool use_single_float = false;
    if (argc > 1) {
        if (argc == 2 && argv[1] == std::string_view{"--use-single-float"}) {
            use_single_float = true;
        } else {
            std::cerr << "invalid argument" << std::endl;
            return 1;
        }
    }
    std::string line;
    while (std::getline(std::cin, line)) {
        Seeder s;
        FeedLine(line, s, use_single_float);
        std::array<uint8_t, 96> out = s.emit<std::array<uint8_t, 96>>();
        std::array<char, 192> hex;
        char* p = hex.data();
        for (uint8_t b : out) {
            uint8_t b0 = b >> 4;
            uint8_t b1 = b % 16;
            *p++ = (b0 < 10 ? '0' : 'a' - static_cast<char>(10)) + static_cast<char>(b0);
            *p++ = (b1 < 10 ? '0' : 'a' - static_cast<char>(10)) + static_cast<char>(b1);
        }
        std::cout << std::string_view{hex.data(), hex.size()} << std::endl;
    }
}
