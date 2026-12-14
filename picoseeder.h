#pragma once

#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <chrono>
#include <climits>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <ranges>
#include <stdexcept>
#include <tuple>
#include <type_traits>
#include <utility>
#include <variant>

namespace picoseeder {

static_assert(std::endian::native == std::endian::little);
static_assert(CHAR_BIT == 8);

/**
 * @brief Seeder implementation.
 *
 * The seeder hashes msgpack-encoded seeds by BLAKE3 in key derivation mode, where the fixed context string for
 * key derivation is "jp.grafi.picoseeder". The context string is preprocessed into `kKey` constants.
 */
class Seeder {
public:
    constexpr Seeder() noexcept = default;

    template <typename T, typename... Ts>
    explicit constexpr Seeder(const T& v, const Ts&... vs) {
        ((*this << v) << ... << vs);
    }

    constexpr void feed_raw(const char* msg, size_t len) { return feed_raw_impl(msg, len); }
    constexpr void feed_raw(const signed char* msg, size_t len) {
        if (std::is_constant_evaluated()) {
            return feed_raw_impl(msg, len);
        }
        return feed_raw_impl(reinterpret_cast<const char*>(msg), len);
    }
    constexpr void feed_raw(const unsigned char* msg, size_t len) {
        if (std::is_constant_evaluated()) {
            return feed_raw_impl(msg, len);
        }
        return feed_raw_impl(reinterpret_cast<const char*>(msg), len);
    }
    constexpr void feed_raw(const std::byte* msg, size_t len) {
        if (std::is_constant_evaluated()) {
            return feed_raw_impl(msg, len);
        }
        return feed_raw_impl(reinterpret_cast<const char*>(msg), len);
    }

    template <typename T>
    constexpr T emit() {
        static_assert(std::is_trivially_copyable_v<T>);
        std::array<char, sizeof(T)> v;
        emit_impl(v.data(), v.size());
        return std::bit_cast<T>(v);
    }

    template <size_t N = 4>
    std::seed_seq emit_seed_seq() {
        auto v = emit<std::array<uint32_t, N>>();
        return std::seed_seq{v.begin(), v.end()};
    }

    static constexpr size_t kMaxInputBits = 32;

private:
    template <typename T>
    constexpr void feed_raw_impl(const T* msg, size_t len) {
        if (len > (UINT64_C(1) << kMaxInputBits) - bytes_) {
            throw std::out_of_range{"bytes exceeds kMaxInputBits"};
        }
        if (emitting_) {
            chain_ = kKey;
            block_ = {};
            bytes_ = 0;
            stack_len_ = 0;
            emitting_ = 0;
        }
        size_t rest_size = block_.size() - bytes_ % block_.size();
        if (bytes_ && rest_size == block_.size()) {
            rest_size = 0;
        }
        while (true) {
            size_t copy_len = std::min(len, rest_size);
            std::transform(msg, msg + copy_len, block_.begin() + bytes_ % block_.size(),
                           [](auto c) { return static_cast<char>(c); });
            msg += copy_len;
            bytes_ += copy_len;
            if (!(len -= copy_len)) {
                return;
            }
            renew_block();
            rest_size = block_.size();
        }
    }

    constexpr void renew_block() noexcept {
        uint64_t t = (bytes_ - UINT64_C(1)) >> 10;
        uint32_t chunk_end = !(bytes_ % UINT64_C(1024));
        uint32_t d = uint32_t{bytes_ % UINT64_C(1024) == UINT64_C(64)} | chunk_end << 1 | UINT64_C(1) << 6;
        std::array<uint32_t, 16> m = std::bit_cast<std::array<uint32_t, 16>>(block_);
        block_ = {};
        std::array<uint32_t, 16> x = compress(t, 64, d, m);
        if (chunk_end) {
            chain_ = kKey;
            d = UINT32_C(1) << 2 | UINT32_C(1) << 6;
            while (t & UINT64_C(1)) {
                --stack_len_;
                t >>= 1;
                for (int i = 0; i < 8; ++i) {
                    m[i] = chain_stack_[stack_len_][i];
                }
                for (int i = 0; i < 8; ++i) {
                    m[i + 8] = x[i];
                }
                x = compress(0, 64, d, m);
            }
            for (int i = 0; i < 8; ++i) {
                chain_stack_[stack_len_][i] = x[i];
            }
            ++stack_len_;
        } else {
            for (int i = 0; i < 8; ++i) {
                chain_[i] = x[i];
            }
        }
    }

    constexpr void emit_impl(char* p, size_t len) noexcept {
        if (!emitting_) {
            prepare_emit();
        }
        size_t rest_size = -bytes_ % block_.size();
        while (true) {
            size_t copy_len = std::min(len, rest_size);
            std::copy(block_.begin() + bytes_ % block_.size(), block_.begin() + bytes_ % block_.size() + copy_len, p);
            p += copy_len;
            bytes_ += copy_len;
            if (!(len -= copy_len)) {
                return;
            }
            std::array<uint32_t, 16> m = get_prepared_m();
            std::array<uint32_t, 16> x = compress(bytes_ / block_.size(), prepared_b(), prepared_d(), m);
            block_ = std::bit_cast<std::array<char, 64>>(x);
            rest_size = block_.size();
        }
    }

    constexpr void prepare_emit() noexcept {
        uint64_t t = 0;
        uint32_t b = 0;
        uint32_t d = UINT32_C(1) | UINT32_C(1) << 1 | UINT64_C(1) << 6;
        if (bytes_) {
            t = (bytes_ - UINT64_C(1)) >> 10;
            b = (static_cast<uint32_t>(bytes_) - UINT32_C(1)) % UINT32_C(64) + UINT32_C(1);
            d &= ~uint32_t{(bytes_ - 1) % UINT64_C(1024) >= UINT64_C(64)};
        }
        std::array<uint32_t, 16> m = std::bit_cast<std::array<uint32_t, 16>>(block_);
        if (stack_len_) {
            std::array<uint32_t, 16> x = compress(t, b, d, m);
            chain_ = kKey;
            b = 64;
            d = UINT32_C(1) << 2 | UINT32_C(1) << 6;
            while (true) {
                --stack_len_;
                for (int i = 0; i < 8; ++i) {
                    m[i] = chain_stack_[stack_len_][i];
                }
                for (int i = 0; i < 8; ++i) {
                    m[i + 8] = x[i];
                }
                if (!stack_len_) {
                    break;
                }
                x = compress(0, b, d, m);
            }
        }
        bytes_ = 0;
        prepared_b() = b;
        prepared_d() = d | UINT32_C(1) << 3;
        ;
        set_prepared_m(m);
    }

    constexpr uint32_t& prepared_b() noexcept { return stack_len_; }
    constexpr uint32_t& prepared_d() noexcept { return emitting_; }
    constexpr void set_prepared_m(const std::array<uint32_t, 16>& m) noexcept {
        for (int i = 0; i < 16; ++i) {
            chain_stack_[i / 8][i % 8] = m[i];
        }
    }
    constexpr std::array<uint32_t, 16> get_prepared_m() noexcept {
        std::array<uint32_t, 16> m;
        for (int i = 0; i < 16; ++i) {
            m[i] = chain_stack_[i / 8][i % 8];
        }
        return m;
    }

    constexpr std::array<uint32_t, 16> compress(uint64_t t, uint32_t b, uint32_t d,
                                                std::array<uint32_t, 16>& m) noexcept {
        uint32_t t0 = static_cast<uint32_t>(t);
        uint32_t t1 = static_cast<uint32_t>(t >> 32);
        std::array<uint32_t, 16> x = {
            chain_[0], chain_[1], chain_[2], chain_[3], chain_[4], chain_[5], chain_[6], chain_[7],
            kIV[0],    kIV[1],    kIV[2],    kIV[3],    t0,        t1,        b,         d,
        };
        for (int r = 0; r < 7; ++r) {
            round(x, m);
        }
        for (int i = 0; i < 8; ++i) {
            x[i] ^= x[i + 8];
        }
        for (int i = 0; i < 8; ++i) {
            x[i + 8] ^= chain_[i];
        }
        return x;
    }

    static constexpr void round(std::array<uint32_t, 16>& x, std::array<uint32_t, 16>& m) noexcept {
        g(x, 0, 4, 8, 12, m[0], m[1]);
        g(x, 1, 5, 9, 13, m[2], m[3]);
        g(x, 2, 6, 10, 14, m[4], m[5]);
        g(x, 3, 7, 11, 15, m[6], m[7]);
        g(x, 0, 5, 10, 15, m[8], m[9]);
        g(x, 1, 6, 11, 12, m[10], m[11]);
        g(x, 2, 7, 8, 13, m[12], m[13]);
        g(x, 3, 4, 9, 14, m[14], m[15]);
        m = {m[2], m[6], m[3], m[10], m[7], m[0], m[4], m[13], m[1], m[11], m[12], m[5], m[9], m[14], m[15], m[8]};
    }

    static constexpr void g(std::array<uint32_t, 16>& x, int a, int b, int c, int d, uint32_t ma,
                            uint32_t mb) noexcept {
        x[a] = x[a] + x[b] + ma;
        x[d] = std::rotr(x[d] ^ x[a], 16);
        x[c] = x[c] + x[d];
        x[b] = std::rotr(x[b] ^ x[c], 12);
        x[a] = x[a] + x[b] + mb;
        x[d] = std::rotr(x[d] ^ x[a], 8);
        x[c] = x[c] + x[d];
        x[b] = std::rotr(x[b] ^ x[c], 7);
    }

    static constexpr std::array<uint32_t, 4> kIV = {
        UINT32_C(0x6a09e667), UINT32_C(0xbb67ae85), UINT32_C(0x3c6ef372), UINT32_C(0xa54ff53a)  //
    };
    static constexpr std::array<uint32_t, 8> kKey = {
        UINT32_C(0x58179767), UINT32_C(0x6ff5091e), UINT32_C(0x8d4b153f), UINT32_C(0x25c5f85e),  //
        UINT32_C(0xa4eab621), UINT32_C(0xa020df96), UINT32_C(0x7f10859d), UINT32_C(0x2f11b6fc),  //
    };

    std::array<uint32_t, 8> chain_ = kKey;
    std::array<char, 64> block_{};
    std::array<std::array<uint32_t, 8>, kMaxInputBits - 10> chain_stack_{};
    uint64_t bytes_{};
    uint32_t stack_len_{};
    uint32_t emitting_{};
};

// Compile-time assertion for sanity checking: the expected value can be obtained by the following Python code.
//
//   from blake3 import blake3
//   print(blake3(b"", derive_key_context="jp.grafi.picoseeder").hexdigest(length=96))
static_assert(Seeder{}.emit<std::array<uint32_t, 24>>() ==
              std::array{
                  UINT32_C(0xd6cab80e), UINT32_C(0x699d7a52), UINT32_C(0x49c9f66b), UINT32_C(0x0739544a),  //
                  UINT32_C(0x5e72cb98), UINT32_C(0xa203c84e), UINT32_C(0x493ba7c7), UINT32_C(0xb9c98c05),  //
                  UINT32_C(0x723d4c2e), UINT32_C(0x67a908d9), UINT32_C(0x5b1ed25d), UINT32_C(0x8b6c0fdf),  //
                  UINT32_C(0xded0737c), UINT32_C(0x2c016e8f), UINT32_C(0x2becdb8b), UINT32_C(0xe314ce55),  //
                  UINT32_C(0x61f2145f), UINT32_C(0xa0c83a76), UINT32_C(0x62434554), UINT32_C(0xbb27a635),  //
                  UINT32_C(0x84e94126), UINT32_C(0x0e276e5a), UINT32_C(0x56a72bc5), UINT32_C(0xd219e4fe),  //
              });

namespace detail {

template <typename T>
concept UInt64Like = requires(const T& v) {
    requires std::unsigned_integral<T>;
    requires std::convertible_to<T, uint64_t>;
    requires !std::same_as<T, bool>;
    { uint64_t{v} };
};

template <typename T>
concept Int64Like = requires(const T& v) {
    requires std::signed_integral<T>;
    requires std::convertible_to<T, int64_t>;
    { int64_t{v} };
};

template <typename T>
concept BoolLike = requires(const T& v) {
    requires std::convertible_to<T, bool>;
    { bool{v} };
};

template <typename T>
concept MapLike = requires {
    requires std::ranges::sized_range<T>;
    typename T::key_type;
    typename T::mapped_type;
};

template <typename T>
concept BinaryLike = requires(const T& v) {
    requires std::ranges::contiguous_range<T>;
    { Seeder{}.feed_raw(std::ranges::data(v), size_t{}) };
    requires !std::convertible_to<T, std::string_view>;
};

template <typename T>
concept ArrayLike = requires {
    requires std::ranges::sized_range<T>;
    requires !MapLike<T>;
    requires !BinaryLike<T>;
    requires !std::convertible_to<T, std::string_view>;
    typename T::value_type;
};

}  // namespace detail

inline constexpr Seeder& operator<<(Seeder& s, std::monostate) {
    char input[1];
    input[0] = static_cast<char>(0xc0);
    s.feed_raw(input, sizeof(input));
    return s;
}

template <detail::BoolLike T>
inline constexpr Seeder& operator<<(Seeder& s, const T& v) {
    char input[1];
    input[0] = static_cast<char>(0xc2 + int{v});
    s.feed_raw(input, sizeof(input));
    return s;
}

template <detail::UInt64Like T>
inline constexpr Seeder& operator<<(Seeder& s, const T& v) {
    uint64_t u = v;
    char input[9];
    input[0] = static_cast<char>(0xcf);
    input[4] = static_cast<char>(0xce);
    input[6] = static_cast<char>(0xcd);
    input[7] = static_cast<char>(0xcc);
    size_t len = 1;
    input[8] = static_cast<char>(static_cast<uint8_t>(u));
    ([&]() {
        if (u < UINT64_C(1) << 7) {
            return;
        }
        len += 1;
        if (u < UINT64_C(1) << 8) {
            return;
        }
        input[7] = static_cast<char>(static_cast<uint8_t>(u >> 8));
        len += 1;
        if (u < UINT64_C(1) << 16) {
            return;
        }
        input[6] = static_cast<char>(static_cast<uint8_t>(u >> 16));
        input[5] = static_cast<char>(static_cast<uint8_t>(u >> 24));
        len += 2;
        if (u < UINT64_C(1) << 32) {
            return;
        }
        input[4] = static_cast<char>(static_cast<uint8_t>(u >> 32));
        input[3] = static_cast<char>(static_cast<uint8_t>(u >> 40));
        input[2] = static_cast<char>(static_cast<uint8_t>(u >> 48));
        input[1] = static_cast<char>(static_cast<uint8_t>(u >> 56));
        len += 4;
    })();
    s.feed_raw(input + sizeof(input) - len, len);
    return s;
}

template <detail::Int64Like T>
inline constexpr Seeder& operator<<(Seeder& s, const T& v) {
    int64_t i = v;
    uint64_t u = static_cast<uint64_t>(i);
    if (i >= 0) {
        return s << u;
    }
    char input[9];
    input[0] = static_cast<char>(0xd3);
    input[4] = static_cast<char>(0xd2);
    input[6] = static_cast<char>(0xd1);
    input[7] = static_cast<char>(0xd0);
    size_t len = 1;
    input[8] = static_cast<char>(static_cast<uint8_t>(u));
    ([&]() {
        if (i >= -INT64_C(1) << 5) {
            return;
        }
        len += 1;
        if (i >= -INT64_C(1) << 7) {
            return;
        }
        input[7] = static_cast<char>(static_cast<uint8_t>(u >> 8));
        len += 1;
        if (i >= -INT64_C(1) << 15) {
            return;
        }
        input[6] = static_cast<char>(static_cast<uint8_t>(u >> 16));
        input[5] = static_cast<char>(static_cast<uint8_t>(u >> 24));
        len += 2;
        if (i >= -INT64_C(1) << 31) {
            return;
        }
        input[4] = static_cast<char>(static_cast<uint8_t>(u >> 32));
        input[3] = static_cast<char>(static_cast<uint8_t>(u >> 40));
        input[2] = static_cast<char>(static_cast<uint8_t>(u >> 48));
        input[1] = static_cast<char>(static_cast<uint8_t>(u >> 56));
        len += 4;
    })();
    s.feed_raw(input + sizeof(input) - len, len);
    return s;
}

inline constexpr Seeder& operator<<(Seeder& s, float v) {
    auto c = std::bit_cast<std::array<char, 4>>(v);
    char input[5] = {static_cast<char>(0xca), c[3], c[2], c[1], c[0]};
    s.feed_raw(input, sizeof(input));
    return s;
}

inline constexpr Seeder& operator<<(Seeder& s, double v) {
    auto c = std::bit_cast<std::array<char, 8>>(v);
    char input[9] = {static_cast<char>(0xcb), c[7], c[6], c[5], c[4], c[3], c[2], c[1], c[0]};
    s.feed_raw(input, sizeof(input));
    return s;
}

inline constexpr Seeder& operator<<(Seeder& s, std::string_view v) {
    if (v.size() >= UINT64_C(1) << 32) {
        throw std::out_of_range{"string exceeds 32bit"};
    }
    uint32_t u = static_cast<uint32_t>(v.size());
    char head[5];
    head[0] = static_cast<char>(0xdb);
    head[2] = static_cast<char>(0xda);
    head[3] = static_cast<char>(0xd9);
    size_t head_len = 1;
    head[4] = static_cast<char>(static_cast<uint8_t>(u));
    ([&]() {
        if (u < UINT64_C(1) << 5) {
            head[4] |= 0xa0;
            return;
        }
        head_len += 1;
        if (u < UINT64_C(1) << 8) {
            return;
        }
        head[3] = static_cast<char>(static_cast<uint8_t>(u >> 8));
        head_len += 1;
        if (u < UINT64_C(1) << 16) {
            return;
        }
        head[2] = static_cast<char>(static_cast<uint8_t>(u >> 16));
        head[1] = static_cast<char>(static_cast<uint8_t>(u >> 24));
        head_len += 2;
    })();
    s.feed_raw(head + sizeof(head) - head_len, head_len);
    s.feed_raw(v.data(), u);
    return s;
}

template <detail::BinaryLike T>
inline constexpr Seeder& operator<<(Seeder& s, const T& v) {
    if (std::ranges::size(v) >= UINT64_C(1) << 32) {
        throw std::out_of_range{"binary exceeds 32bit"};
    }
    uint32_t u = static_cast<uint32_t>(std::ranges::size(v));
    char head[5];
    head[0] = static_cast<char>(0xc6);
    head[2] = static_cast<char>(0xc5);
    head[3] = static_cast<char>(0xc4);
    size_t head_len = 2;
    head[4] = static_cast<char>(static_cast<uint8_t>(u));
    ([&]() {
        if (u < UINT64_C(1) << 8) {
            return;
        }
        head[3] = static_cast<char>(static_cast<uint8_t>(u >> 8));
        head_len += 1;
        if (u < UINT64_C(1) << 16) {
            return;
        }
        head[2] = static_cast<char>(static_cast<uint8_t>(u >> 16));
        head[1] = static_cast<char>(static_cast<uint8_t>(u >> 24));
        head_len += 2;
    })();
    s.feed_raw(head + sizeof(head) - head_len, head_len);
    s.feed_raw(std::ranges::data(v), u);
    return s;
}

inline constexpr Seeder& operator<<(Seeder& s, std::nullopt_t) {
    return s << std::monostate{};
}

template <typename T>
inline constexpr Seeder& operator<<(Seeder& s, std::optional<T> v) {
    if (v.has_value()) {
        return s << *v;
    } else {
        return s << std::monostate{};
    }
}

template <typename... Ts>
inline constexpr Seeder& operator<<(Seeder& s, const std::variant<Ts...>& v) {
    return std::visit([&](const auto& x) -> Seeder& { return s << x; }, v);
}

namespace detail {

template <typename T>
inline void feed_array_size(Seeder& s, T sz) {
    if (sz >= UINT64_C(1) << 32) {
        throw std::out_of_range{"array exceeds 32bit"};
    }
    uint32_t u = static_cast<uint32_t>(sz);
    char head[5];
    head[0] = static_cast<char>(0xdd);
    head[2] = static_cast<char>(0xdc);
    size_t head_len = 1;
    head[4] = static_cast<char>(static_cast<uint8_t>(u));
    ([&]() {
        if (u < UINT64_C(1) << 4) {
            head[4] |= 0x90;
            return;
        }
        head[3] = static_cast<char>(static_cast<uint8_t>(u >> 8));
        head_len += 2;
        if (u < UINT64_C(1) << 16) {
            return;
        }
        head[2] = static_cast<char>(static_cast<uint8_t>(u >> 16));
        head[1] = static_cast<char>(static_cast<uint8_t>(u >> 24));
        head_len += 2;
    })();
    s.feed_raw(head + sizeof(head) - head_len, head_len);
}

}  // namespace detail

template <detail::ArrayLike T>
inline constexpr Seeder& operator<<(Seeder& s, const T& v) {
    detail::feed_array_size(s, std::ranges::size(v));
    for (const auto& x : v) {
        s << x;
    }
    return s;
}

template <typename... Ts>
inline constexpr Seeder& operator<<(Seeder& s, const std::tuple<Ts...>& v) {
    detail::feed_array_size(s, sizeof...(Ts));
    std::apply([&](const auto... vs) { (s << ... << vs); }, v);
    return s;
}

template <size_t N>
inline constexpr Seeder& operator<<(Seeder& s, const std::bitset<N>& v) {
    detail::feed_array_size(s, N);
    for (size_t i = 0; i < N; ++i) {
        s << v[i];
    }
    return s;
}

template <typename T, typename U>
inline constexpr Seeder& operator<<(Seeder& s, const std::pair<T, U>& v) {
    detail::feed_array_size(s, UINT32_C(2));
    return s << v.first << v.second;
}

template <detail::MapLike T>
inline constexpr Seeder& operator<<(Seeder& s, const T& v) {
    if (std::ranges::size(v) >= UINT64_C(1) << 32) {
        throw std::out_of_range{"map exceeds 32bit"};
    }
    uint32_t u = static_cast<uint32_t>(std::ranges::size(v));
    char head[5];
    head[0] = static_cast<char>(0xde);
    head[2] = static_cast<char>(0xdf);
    size_t head_len = 1;
    head[4] = static_cast<char>(static_cast<uint8_t>(u));
    ([&]() {
        if (u < UINT64_C(1) << 4) {
            head[4] |= 0x80;
            return;
        }
        head[3] = static_cast<char>(static_cast<uint8_t>(u >> 8));
        head_len += 2;
        if (u < UINT64_C(1) << 16) {
            return;
        }
        head[2] = static_cast<char>(static_cast<uint8_t>(u >> 16));
        head[1] = static_cast<char>(static_cast<uint8_t>(u >> 24));
        head_len += 2;
    })();
    s.feed_raw(head + sizeof(head) - head_len, head_len);
    for (const auto& x : v) {
        s << x.first << x.second;
    }
    return s;
}

template <typename Duration>
inline constexpr Seeder& operator<<(Seeder& s, const std::chrono::sys_time<Duration>& v) {
    Duration t = v.time_since_epoch();
    auto orig_sec = std::chrono::floor<std::chrono::seconds>(t).count();
    if (orig_sec > static_cast<int64_t>((UINT64_C(1) << 63) - UINT64_C(1)) ||
        orig_sec < static_cast<int64_t>(UINT64_C(1) << 63)) {
        throw std::out_of_range{"second exceeds signed 64bit"};
    }
    int64_t sec = static_cast<int64_t>(orig_sec);
    uint32_t nsec = 0;
    static_assert(Duration::period::num > 0 && Duration::period::den > 0);
    static_assert(Duration::period::num >= Duration::period::den || Duration::period::num == 1);
    if (Duration::period::num < Duration::period::den) {
        auto xsec = t.count() % Duration::period::den;
        if (xsec < 0) {
            xsec += Duration::period::den;
        }
        constexpr int64_t nano_den = INT64_C(1000000000);
        if (Duration::period::den <= nano_den) {
            nsec = static_cast<uint32_t>(static_cast<int64_t>(xsec) * nano_den / Duration::period::den);
        } else if (Duration::period::den % nano_den == 0) {
            nsec = static_cast<uint32_t>(xsec / (Duration::period::den / nano_den));
        } else {
            double r = static_cast<double>(nano_den) / static_cast<double>(Duration::period::den);
            nsec = static_cast<uint32_t>(static_cast<double>(xsec) * r);
        }
    }
    char input[15];
    input[0] = static_cast<char>(0xc7);
    input[1] = static_cast<char>(12);
    input[2] = static_cast<char>(-1);
    input[5] = static_cast<char>(0xd7);
    input[6] = static_cast<char>(-1);
    input[9] = static_cast<char>(0xd6);
    input[10] = static_cast<char>(-1);
    size_t len = 6;
    ([&]() {
        uint64_t u = static_cast<uint64_t>(sec);
        input[11] = static_cast<uint8_t>(u >> 24);
        input[12] = static_cast<uint8_t>(u >> 16);
        input[13] = static_cast<uint8_t>(u >> 8);
        input[14] = static_cast<uint8_t>(u);
        if (nsec == 0 && u < UINT64_C(1) << 32) {
            return;
        }
        bool merge_nsec = false;
        if (u < UINT64_C(1) << 34) {
            merge_nsec = true;
            u |= static_cast<uint64_t>(nsec) << 34;
        }
        input[7] = static_cast<uint8_t>(u >> 56);
        input[8] = static_cast<uint8_t>(u >> 48);
        input[9] = static_cast<uint8_t>(u >> 40);
        input[10] = static_cast<uint8_t>(u >> 32);
        len += 4;
        if (merge_nsec) {
            return;
        }
        input[3] = static_cast<uint8_t>(nsec >> 24);
        input[4] = static_cast<uint8_t>(nsec >> 16);
        input[5] = static_cast<uint8_t>(nsec >> 8);
        input[6] = static_cast<uint8_t>(nsec);
        len += 5;
    })();
    s.feed_raw(input + sizeof(input) - len, len);
    return s;
}

}  // namespace picoseeder
