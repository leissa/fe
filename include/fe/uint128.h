#pragma once

#include <cassert>
#include <charconv>
#include <compare>
#include <concepts>
#include <cstdint>

#include <algorithm>
#include <bit>
#include <format>
#include <limits>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <utility>

namespace fe {

/// Portable unsigned 128-bit integer with wrap-around semantics.
/// It provides the arithmetic, bitwise, shift, and comparison operators of a built-in unsigned integer;
/// use it through fe::u128, which is the compiler's native type where there is one.
/// Unlike a built-in integer, it only converts *explicitly* to a narrower type, so code that compiles against it
/// spells out every truncation.
/// Its alignment is only 8, so store a fe::u128 as a UInt128 where a native one's 16 is too much, e.g. in a fe::Vector,
/// which caps it at `__STDCPP_DEFAULT_NEW_ALIGNMENT__` (8 on wasm32).
class UInt128 {
public:
    /// @name Construction & Conversion
    ///@{
    constexpr UInt128() noexcept = default;
    /// Like a built-in integer, a negative @p v sign-extends.
    template<std::integral T>
    constexpr UInt128(T v) noexcept
        : lo_(static_cast<uint64_t>(v)) {
        if constexpr (sizeof(T) > sizeof(uint64_t))
            hi_ = static_cast<uint64_t>(v >> 64);
        else if constexpr (std::is_signed_v<T>)
            hi_ = v < 0 ? ~uint64_t(0) : 0;
    }
    /// Truncates toward zero; @p v must be within `[0, 2^128)`, as for a built-in integer.
    template<std::floating_point T>
    explicit constexpr UInt128(T v) noexcept
        : lo_(static_cast<uint64_t>(v - T(Two64) * static_cast<T>(static_cast<uint64_t>(v / T(Two64)))))
        , hi_(static_cast<uint64_t>(v / T(Two64))) {}

    template<std::integral T>
    explicit constexpr operator T() const noexcept {
        if constexpr (std::is_same_v<T, bool>)
            return (lo_ | hi_) != 0;
        else if constexpr (sizeof(T) > sizeof(uint64_t))
            return static_cast<T>(hi_) << 64 | lo_;
        else
            return static_cast<T>(lo_);
    }
    template<std::floating_point T>
    explicit constexpr operator T() const noexcept {
        return static_cast<T>(hi_) * T(Two64) + static_cast<T>(lo_);
    }
    ///@}

    /// @name Arithmetic
    ///@{
    friend constexpr UInt128 operator+(UInt128 a, UInt128 b) noexcept {
        auto lo = a.lo_ + b.lo_;
        return {a.hi_ + b.hi_ + (lo < a.lo_), lo};
    }
    friend constexpr UInt128 operator-(UInt128 a, UInt128 b) noexcept {
        return {a.hi_ - b.hi_ - (a.lo_ < b.lo_), a.lo_ - b.lo_};
    }
    friend constexpr UInt128 operator*(UInt128 a, UInt128 b) noexcept {
        auto r = mul(a.lo_, b.lo_);
        r.hi_ += a.hi_ * b.lo_ + a.lo_ * b.hi_;
        return r;
    }
    friend constexpr UInt128 operator/(UInt128 a, UInt128 b) noexcept { return divmod(a, b).first; }
    friend constexpr UInt128 operator%(UInt128 a, UInt128 b) noexcept { return divmod(a, b).second; }
    constexpr UInt128 operator-() const noexcept { return UInt128() - *this; }
    constexpr UInt128 operator+() const noexcept { return *this; }
    ///@}

    /// @name Bitwise
    ///@{
    friend constexpr UInt128 operator&(UInt128 a, UInt128 b) noexcept { return {a.hi_ & b.hi_, a.lo_ & b.lo_}; }
    friend constexpr UInt128 operator|(UInt128 a, UInt128 b) noexcept { return {a.hi_ | b.hi_, a.lo_ | b.lo_}; }
    friend constexpr UInt128 operator^(UInt128 a, UInt128 b) noexcept { return {a.hi_ ^ b.hi_, a.lo_ ^ b.lo_}; }
    constexpr UInt128 operator~() const noexcept { return {~hi_, ~lo_}; }
    constexpr bool operator!() const noexcept { return (lo_ | hi_) == 0; }

    /// @p s must be in `[0, 128)`, as for a built-in integer.
    friend constexpr UInt128 operator<<(UInt128 a, int s) noexcept {
        assert(0 <= s && s < 128);
        if (s == 0) return a;
        if (s >= 64) return {a.lo_ << (s - 64), 0};
        return {a.hi_ << s | a.lo_ >> (64 - s), a.lo_ << s};
    }
    /// @p s must be in `[0, 128)`, as for a built-in integer.
    friend constexpr UInt128 operator>>(UInt128 a, int s) noexcept {
        assert(0 <= s && s < 128);
        if (s == 0) return a;
        if (s >= 64) return {0, a.hi_ >> (s - 64)};
        return {a.hi_ >> s, a.lo_ >> s | a.hi_ << (64 - s)};
    }
    friend constexpr UInt128 operator<<(UInt128 a, UInt128 s) noexcept { return a << int(s.lo_); }
    friend constexpr UInt128 operator>>(UInt128 a, UInt128 s) noexcept { return a >> int(s.lo_); }
    ///@}

    /// @name Compound Assignment
    ///@{
    constexpr UInt128& operator+=(UInt128 b) noexcept { return *this = *this + b; }
    constexpr UInt128& operator-=(UInt128 b) noexcept { return *this = *this - b; }
    constexpr UInt128& operator*=(UInt128 b) noexcept { return *this = *this * b; }
    constexpr UInt128& operator/=(UInt128 b) noexcept { return *this = *this / b; }
    constexpr UInt128& operator%=(UInt128 b) noexcept { return *this = *this % b; }
    constexpr UInt128& operator&=(UInt128 b) noexcept { return *this = *this & b; }
    constexpr UInt128& operator|=(UInt128 b) noexcept { return *this = *this | b; }
    constexpr UInt128& operator^=(UInt128 b) noexcept { return *this = *this ^ b; }
    constexpr UInt128& operator<<=(int s) noexcept { return *this = *this << s; }
    constexpr UInt128& operator>>=(int s) noexcept { return *this = *this >> s; }
    constexpr UInt128& operator++() noexcept { return *this += 1; }
    constexpr UInt128& operator--() noexcept { return *this -= 1; }
    constexpr UInt128 operator++(int) noexcept { return std::exchange(*this, *this + 1); }
    constexpr UInt128 operator--(int) noexcept { return std::exchange(*this, *this - 1); }
    ///@}

    /// @name Comparison
    ///@{
    friend constexpr bool operator==(UInt128, UInt128) noexcept = default;
    friend constexpr std::strong_ordering operator<=>(UInt128 a, UInt128 b) noexcept {
        if (auto c = a.hi_ <=> b.hi_; c != 0) return c;
        return a.lo_ <=> b.lo_;
    }
    ///@}

private:
    static constexpr double Two64 = 18446744073709551616.0;

    constexpr UInt128(uint64_t hi, uint64_t lo) noexcept
        : lo_(lo)
        , hi_(hi) {}

    static constexpr UInt128 mul(uint64_t a, uint64_t b) noexcept {
        uint64_t a0 = uint32_t(a), a1 = a >> 32, b0 = uint32_t(b), b1 = b >> 32;
        uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
        uint64_t mid = (p00 >> 32) + uint32_t(p01) + uint32_t(p10);
        return {p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32), mid << 32 | uint32_t(p00)};
    }

    static constexpr std::pair<UInt128, UInt128> divmod(UInt128 n, UInt128 d) noexcept {
        assert(d != 0 && "division by zero");
        if (n.hi_ == 0 && d.hi_ == 0) return {n.lo_ / d.lo_, n.lo_ % d.lo_};
        if (d > n) return {0, n};

        auto clz  = [](UInt128 x) { return x.hi_ != 0 ? std::countl_zero(x.hi_) : 64 + std::countl_zero(x.lo_); };
        int shift = clz(d) - clz(n);
        d <<= shift;
        UInt128 q;
        for (int i = 0; i <= shift; ++i, d >>= 1) {
            q <<= 1;
            if (n >= d) {
                n -= d;
                q.lo_ |= 1;
            }
        }
        return {q, n};
    }

    uint64_t lo_ = 0;
    uint64_t hi_ = 0;
};

#if defined(__SIZEOF_INT128__) && !defined(FE_NO_INT128)
__extension__ typedef unsigned __int128 u128; ///< Native unsigned 128-bit integer.
#else
/// No native unsigned 128-bit integer available - or `FE_NO_INT128` is defined to test the fallback:
/// use fe::UInt128 instead.
using u128 = UInt128;
#endif

/// @name u128 Helpers
/// These work alike for a native fe::u128 and for fe::UInt128.
/// @note Neither has an `operator<<` for `std::ostream`, nor a useful `std::hash`: use `std::format` and fe/hash.h.
///@{

/// Yields `hi * 2^64 + lo`.
constexpr u128 make_u128(uint64_t hi, uint64_t lo) noexcept { return u128(hi) << 64 | lo; }

/// Either fe::u128 or fe::UInt128 - which differ only where the compiler has a native 128-bit integer.
template<class T>
concept Unsigned128 = std::same_as<T, u128> || std::same_as<T, UInt128>;

/// @name Bit Manipulation
/// The counterparts of `<bit>`.
///@{
template<Unsigned128 T>
constexpr int countl_zero(T x) noexcept {
    auto hi = uint64_t(x >> 64);
    return hi != 0 ? std::countl_zero(hi) : 64 + std::countl_zero(uint64_t(x));
}
template<Unsigned128 T>
constexpr int countr_zero(T x) noexcept {
    auto lo = uint64_t(x);
    return lo != 0 ? std::countr_zero(lo) : 64 + std::countr_zero(uint64_t(x >> 64));
}
template<Unsigned128 T>
constexpr int popcount(T x) noexcept {
    return std::popcount(uint64_t(x)) + std::popcount(uint64_t(x >> 64));
}
template<Unsigned128 T>
constexpr int bit_width(T x) noexcept {
    return 128 - countl_zero(x);
}
template<Unsigned128 T>
constexpr bool has_single_bit(T x) noexcept {
    return popcount(x) == 1;
}
///@}

/// Like `std::to_chars` for an unsigned integer; @p base must be in `[2, 36]`.
template<Unsigned128 T>
constexpr std::to_chars_result to_chars(char* first, char* last, T x, int base = 10) noexcept {
    assert(2 <= base && base <= 36);
    char buf[128];
    char* p = buf + sizeof(buf);
    do {
        auto d = int(x % T(base));
        *--p   = char(d < 10 ? '0' + d : 'a' + d - 10);
        x /= T(base);
    } while (x != 0);

    auto n = buf + sizeof(buf) - p;
    if (last - first < n) return {last, std::errc::value_too_large};
    return {std::copy(p, buf + sizeof(buf), first), std::errc()};
}

/// Like `std::from_chars` for an unsigned integer: no sign, no base prefix; @p base must be in `[2, 36]`.
template<Unsigned128 T>
constexpr std::from_chars_result from_chars(const char* first, const char* last, T& value, int base = 10) noexcept {
    assert(2 <= base && base <= 36);
    auto digit = [base](char c) {
        int d = '0' <= c && c <= '9' ? c - '0'
              : 'a' <= c && c <= 'z' ? c - 'a' + 10
              : 'A' <= c && c <= 'Z' ? c - 'A' + 10
                                     : 36;
        return d < base ? d : -1;
    };

    constexpr auto Max = ~T(0);
    T res              = 0;
    bool overflow      = false;
    auto p             = first;
    for (int d; p != last && (d = digit(*p)) >= 0; ++p) {
        if (res > (Max - T(d)) / T(base)) overflow = true;
        res = res * T(base) + T(d);
    }

    if (p == first) return {first, std::errc::invalid_argument};
    if (overflow) return {p, std::errc::result_out_of_range};
    value = res;
    return {p, std::errc()};
}

namespace literals {
/// A fe::u128 literal such as `0xffff'ffff'ffff'ffff'ffff_u128`, which no built-in literal can spell.
/// Takes decimal, `0x` hexadecimal, `0b` binary, and `0` octal digits as well as `'` separators.
template<char... Cs>
consteval u128 operator""_u128() {
    constexpr char str[] = {Cs...};
    std::string_view s(str, sizeof...(Cs));

    int base = 10;
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
        base = 16, s.remove_prefix(2);
    else if (s.size() > 2 && s[0] == '0' && (s[1] == 'b' || s[1] == 'B'))
        base = 2, s.remove_prefix(2);
    else if (s.size() > 1 && s[0] == '0')
        base = 8, s.remove_prefix(1);

    char digits[sizeof...(Cs)] = {};
    size_t n                   = 0;
    for (auto c : s)
        if (c != '\'') digits[n++] = c;

    u128 res     = 0;
    auto [p, ec] = fe::from_chars(digits, digits + n, res, base);
    if (ec != std::errc() || p != digits + n) throw std::invalid_argument("invalid or out-of-range u128 literal");
    return res;
}
} // namespace literals

///@}

} // namespace fe

#ifndef DOXYGEN
template<>
class std::numeric_limits<fe::UInt128> : public std::numeric_limits<uint64_t> {
public:
    static constexpr int digits   = 128;
    static constexpr int digits10 = 38;

    static constexpr fe::UInt128 min() noexcept { return 0; }
    static constexpr fe::UInt128 lowest() noexcept { return 0; }
    static constexpr fe::UInt128 max() noexcept { return ~fe::UInt128(0); }
};

/// Takes the spec of an unsigned integer except for the locale: `[[fill]align][#][0][width][bBdoxX]`.
template<>
struct std::formatter<fe::UInt128> {
    constexpr auto parse(std::format_parse_context& ctx) {
        auto i = ctx.begin(), e = ctx.end();
        auto is_align = [](char c) { return c == '<' || c == '>' || c == '^'; };
        if (i != e && i + 1 != e && is_align(*(i + 1)) && *i != '}')
            fill_ = *i++, align_ = *i++;
        else if (i != e && is_align(*i))
            align_ = *i++;
        if (i != e && *i == '#') alt_ = true, ++i;
        if (i != e && *i == '0') zero_ = true, ++i;
        while (i != e && '0' <= *i && *i <= '9')
            width_ = width_ * 10 + size_t(*i++ - '0');
        if (i != e && *i != '}') type_ = *i++;
        if (i != e && *i != '}') throw std::format_error("invalid format spec for fe::UInt128");
        return i;
    }

    template<class Ctx>
    auto format(fe::UInt128 x, Ctx& ctx) const {
        int base = type_ == 'x' || type_ == 'X' ? 16 : type_ == 'o' ? 8 : type_ == 'b' || type_ == 'B' ? 2 : 10;
        char buf[128];
        auto [end, _] = fe::to_chars(buf, buf + sizeof(buf), x, base);
        if (type_ == 'X')
            for (auto p = buf; p != end; ++p)
                if ('a' <= *p && *p <= 'z') *p = char(*p - 'a' + 'A');

        std::string_view prefix;
        if (alt_)
            prefix = base == 16 ? (type_ == 'X' ? "0X" : "0x")
                   : base == 8  ? "0"
                   : base == 2  ? (type_ == 'B' ? "0B" : "0b")
                                : "";

        auto len = prefix.size() + size_t(end - buf);
        auto pad = width_ > len ? width_ - len : 0;
        auto out = ctx.out();
        if (zero_ && align_ == 0) {
            out = std::ranges::copy(prefix, out).out;
            out = std::fill_n(out, pad, '0');
            return std::ranges::copy(std::string_view(buf, end - buf), out).out;
        }
        auto left = align_ == '<' ? 0 : align_ == '^' ? pad / 2 : pad;
        out       = std::fill_n(out, left, fill_);
        out       = std::ranges::copy(prefix, out).out;
        out       = std::ranges::copy(std::string_view(buf, end - buf), out).out;
        return std::fill_n(out, pad - left, fill_);
    }

private:
    char fill_    = ' ';
    char align_   = 0;
    char type_    = 'd';
    bool alt_     = false;
    bool zero_    = false;
    size_t width_ = 0;
};
#endif
