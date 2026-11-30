#include <cstdint>

#include <random>

#include <doctest/doctest.h>
#include <fe/uint128.h>

using fe::UInt128;

namespace {

constexpr UInt128 make(uint64_t hi, uint64_t lo) { return UInt128(hi) << 64 | lo; }

constexpr auto Max = ~UInt128(0);

static_assert(UInt128(-1) == Max);
static_assert(Max + 1 == 0);
static_assert(UInt128(0) - 1 == Max);
static_assert(-UInt128(1) == Max);
static_assert(make(0, ~uint64_t(0)) + 1 == make(1, 0));
static_assert(make(1, 0) - 1 == make(0, ~uint64_t(0)));
static_assert(UInt128(~uint64_t(0)) * ~uint64_t(0) == make(~uint64_t(0) - 1, 1));
static_assert((make(1, 0) >> 1) == make(0, uint64_t(1) << 63));
static_assert((UInt128(1) << 127 >> 127) == 1);
static_assert(Max / 3 * 3 + Max % 3 == Max);
static_assert(make(7, 0) / make(2, 0) == 3 && make(7, 0) % make(2, 0) == make(1, 0));
static_assert(UInt128(5) / make(1, 0) == 0 && UInt128(5) % make(1, 0) == 5);
static_assert(UInt128(1) < make(1, 0) && make(1, 0) > ~uint64_t(0) && Max >= Max);
static_assert(static_cast<uint32_t>(make(1, 0x1'0000'0002)) == 2);
static_assert(static_cast<bool>(make(1, 0)) && !static_cast<bool>(UInt128(0)));

constexpr bool counters() {
    UInt128 x = ~uint64_t(0);
    if (x++ != ~uint64_t(0) || x != make(1, 0)) return false;
    if (--x != ~uint64_t(0)) return false;
    x <<= 4;
    x |= 0xf;
    x ^= 1;
    x &= ~UInt128(2);
    return x == make(0xf, ~uint64_t(0) - 3);
}
static_assert(counters());

} // namespace

#ifdef __SIZEOF_INT128__
TEST_CASE("UInt128 matches native") {
    using native = fe::u128;
    auto conv    = [](UInt128 x) { return native(uint64_t(x >> 64)) << 64 | uint64_t(x); };

    std::mt19937_64 rng(42);
    auto rand = [&] {
        uint64_t hi = rng(), lo = rng();
        switch (rng() % 4) {
            case 0: hi = 0; break;
            case 1: hi >>= rng() % 64; break;
            case 2: lo = 0; break;
            default: break;
        }
        return make(hi, lo);
    };

    for (int i = 0; i != 100'000; ++i) {
        auto a = rand(), b = rand();
        auto s  = int(rng() % 128);
        auto na = conv(a), nb = conv(b);

        CHECK(conv(a + b) == na + nb);
        CHECK(conv(a - b) == na - nb);
        CHECK(conv(a * b) == na * nb);
        CHECK(conv(a & b) == (na & nb));
        CHECK(conv(a | b) == (na | nb));
        CHECK(conv(a ^ b) == (na ^ nb));
        CHECK(conv(~a) == native(~na));
        CHECK(conv(-a) == native(-na));
        CHECK(conv(a << s) == na << s);
        CHECK(conv(a >> s) == na >> s);
        CHECK((a < b) == (na < nb));
        CHECK((a == b) == (na == nb));
        if (b != 0) {
            CHECK(conv(a / b) == na / nb);
            CHECK(conv(a % b) == na % nb);
        }
    }
}
#endif

TEST_CASE("UInt128 u128") {
    fe::u128 x = ~uint64_t(0);
    ++x;
    CHECK(uint64_t(x >> 64) == 1);
    CHECK(uint64_t(x) == 0);
    CHECK(x * x == 0);
    CHECK(fe::u128(-1) / 2 == ~fe::u128(0) >> 1);
}
