#include "picoseeder.h"

#include <array>
#include <bitset>
#include <cstdint>
#include <deque>
#include <iostream>
#include <optional>
#include <random>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

int main() {
    using namespace picoseeder;
    int n_err = 0;
    auto check_eq = [&]<typename T>(const T& a, const T& b, const char* name) {
        if (a != b) {
            ++n_err;
            std::cerr << name << std::endl;
        }
    };
    auto check_ne = [&]<typename T>(const T& a, const T& b, const char* name) {
        if (a == b) {
            ++n_err;
            std::cerr << name << std::endl;
        }
    };
    Seeder s;

    s << 42;
    std::array<uint32_t, 24> out0 = s.emit<std::array<uint32_t, 24>>();

    s << 42;
    std::array<uint32_t, 24> out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "int reuse after emit");

    s << unsigned{42};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "unsigned int and int");

    s << static_cast<char>(42);
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "char and int");

    s << 42;
    std::array<uint32_t, 13> outa = s.emit<std::array<uint32_t, 13>>();
    std::array<uint32_t, 11> outb = s.emit<std::array<uint32_t, 11>>();
    for (int i = 0; i < 13; ++i) {
        out1[i] = outa[i];
    }
    for (int i = 0; i < 11; ++i) {
        out1[i + 13] = outb[i];
    }
    check_eq(out0, out1, "multiple emit");

    s << std::optional<int>{42};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "optional int");

    s << std::monostate{};
    out0 = s.emit<std::array<uint32_t, 24>>();
    s << std::nullopt;
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "monostate and nullopt");
    s << std::optional<int>{};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "monostate and optional{}");

    s << std::vector{1, 2, 3};
    out0 = s.emit<std::array<uint32_t, 24>>();
    s << std::deque{1, 2, 3};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "deque as array");

    s << std::tuple{1, 2, 3};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "tuple as array");

    s << std::vector{5, 6};
    out0 = s.emit<std::array<uint32_t, 24>>();
    s << std::pair{5, 6};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "pair as array");

    s << std::string_view{"foo"};
    out0 = s.emit<std::array<uint32_t, 24>>();
    s << "foo";
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "string_view and const char*");

    s << std::vector{'f', 'o', 'o'};
    out0 = s.emit<std::array<uint32_t, 24>>();
    check_ne(out0, out1, "binary vs string");

    s << std::vector{int{'f'}, int{'o'}, int{'o'}};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_ne(out0, out1, "binary vs int array");

    s << std::vector{static_cast<uint8_t>('f'), static_cast<uint8_t>('o'), static_cast<uint8_t>('o')};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "uint8_t binary");

    s << std::vector{static_cast<int8_t>('f'), static_cast<int8_t>('o'), static_cast<int8_t>('o')};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "int8_t binary");

    s << std::vector{static_cast<std::byte>('f'), static_cast<std::byte>('o'), static_cast<std::byte>('o')};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "std::byte binary");

    s << std::array<char, 3>{'f', 'o', 'o'};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "std::array binary");

    s << std::tuple{true, false, true};
    out0 = s.emit<std::array<uint32_t, 24>>();
    s << std::vector{true, false, true};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "bool vector");

    s << std::bitset<3>{"101"};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "bitset");

    s << "foo" << "bar" << 42 << 3.14 << std::vector{-1, 2, -3};
    out0 = s.emit<std::array<uint32_t, 24>>();
    s = Seeder{"foo", "bar", 42, 3.14, std::vector{-1, 2, -3}};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_eq(out0, out1, "README example");

    s << std::tuple{"foo", "bar", 42, 3.14, std::vector{-1, 2, -3}};
    out1 = s.emit<std::array<uint32_t, 24>>();
    check_ne(out0, out1, "tuple is encoded");

    s << 42;
    std::array<uint32_t, 4> seq0_ary = s.emit<std::array<uint32_t, 4>>();
    std::seed_seq seq0{seq0_ary.begin(), seq0_ary.end()};
    s << 42;
    std::seed_seq seq1 = s.emit_seed_seq();
    seq0.generate(out0.begin(), out0.end());
    seq1.generate(out1.begin(), out1.end());
    check_eq(out0, out1, "seed_seq");

    return !!n_err;
}
