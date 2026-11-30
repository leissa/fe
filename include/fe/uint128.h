#pragma once

#include <cassert>
#include <compare>
#include <concepts>
#include <cstdint>

#include <bit>
#include <type_traits>
#include <utility>

namespace fe {

/// Portable unsigned 128-bit integer with wrap-around semantics.
/// It provides the arithmetic, bitwise, shift, and comparison operators of a built-in unsigned integer;
/// use it through fe::u128, which is the compiler's native type where there is one.
class UInt128 {
public:
    /// @name Construction & Conversion
    ///@{
    constexpr UInt128() noexcept = default;
    /// Like a built-in integer, a negative @p v sign-extends.
    template<std::integral T>
    constexpr UInt128(T v) noexcept
        : lo_(static_cast<uint64_t>(v))
        , hi_(std::is_signed_v<T> && v < 0 ? ~uint64_t(0) : 0) {}

    template<std::integral T>
    explicit constexpr operator T() const noexcept {
        if constexpr (std::is_same_v<T, bool>)
            return (lo_ | hi_) != 0;
        else
            return static_cast<T>(lo_);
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
    constexpr UInt128(uint64_t hi, uint64_t lo) noexcept
        : lo_(lo)
        , hi_(hi) {}

    constexpr int countl_zero() const noexcept { return hi_ != 0 ? std::countl_zero(hi_) : 64 + std::countl_zero(lo_); }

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

        int shift = d.countl_zero() - n.countl_zero();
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

#ifdef __SIZEOF_INT128__
__extension__ typedef unsigned __int128 u128; ///< Native unsigned 128-bit integer.
#else
using u128 = UInt128; ///< No native unsigned 128-bit integer available: fall back to fe::UInt128.
#endif

} // namespace fe
