#include <cstdint>

#include <format>
#include <random>
#include <string_view>

#include <doctest/doctest.h>
#include <fe/hash.h>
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

#if defined(__SIZEOF_INT128__) && !defined(FE_NO_INT128)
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

        CHECK(native(a) == na);
        CHECK(UInt128(na) == a);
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

namespace {

using namespace fe::literals;

static_assert(0xffff'ffff'ffff'ffff'ffff_u128 == fe::make_u128(0xffff, ~uint64_t(0)));
static_assert(340282366920938463463374607431768211455_u128 == ~fe::u128(0));
static_assert(0b101_u128 == 5 && 017_u128 == 15);
static_assert(fe::bit_width(fe::make_u128(1, 0)) == 65 && fe::bit_width(fe::u128(0)) == 0);
static_assert(fe::countl_zero(fe::u128(1)) == 127 && fe::countr_zero(fe::make_u128(1, 0)) == 64);
static_assert(fe::popcount(~fe::u128(0)) == 128 && fe::has_single_bit(fe::make_u128(1, 0)));
static_assert(fe::bit_width(make(1, 0)) == 65 && fe::countr_zero(make(1, 0)) == 64);
static_assert(UInt128(true) == 1);
static_assert(std::numeric_limits<UInt128>::max() == Max);

} // namespace

TEST_CASE("UInt128 to_chars/from_chars") {
    char buf[128];
    for (auto x : {fe::u128(0), fe::u128(42), ~fe::u128(0), fe::make_u128(0x1234, 0x5678)}) {
        for (int base : {2, 8, 10, 16, 36}) {
            auto [end, ec] = fe::to_chars(buf, buf + sizeof(buf), x, base);
            CHECK(ec == std::errc());
            fe::u128 y;
            auto [p, ec2] = fe::from_chars(buf, end, y, base);
            CHECK(ec2 == std::errc());
            CHECK(p == end);
            CHECK(y == x);
        }
    }

    std::string_view too_big = "340282366920938463463374607431768211456";
    fe::u128 y               = 7;
    CHECK(fe::from_chars(too_big.data(), too_big.data() + too_big.size(), y).ec == std::errc::result_out_of_range);
    CHECK(y == 7);
    CHECK(fe::to_chars(buf, buf + 2, fe::u128(123)).ec == std::errc::value_too_large);
}

TEST_CASE("UInt128 format") {
    auto max = ~UInt128(0);
    CHECK(std::format("{}", max) == "340282366920938463463374607431768211455");
    CHECK(std::format("{:x}", make(1, 0)) == "10000000000000000");
    CHECK(std::format("{:#X}", UInt128(255)) == "0XFF");
    CHECK(std::format("{:#b}", UInt128(5)) == "0b101");
    CHECK(std::format("{:06}", UInt128(42)) == "000042");
    CHECK(std::format("{:>4}|{:<4}|{:*^5}", UInt128(1), UInt128(2), UInt128(3)) == "   1|2   |**3**");
    CHECK(std::format("{}", fe::make_u128(1, 0)) == "18446744073709551616");
}

TEST_CASE("UInt128 floating-point") {
    CHECK(double(make(1, 0)) == 18446744073709551616.0);
    CHECK(UInt128(1e20) == make(5, 0x6bc75e2d63100000));
    CHECK(UInt128(3.9) == 3);
}

TEST_CASE("UInt128 hash") {
    auto h = ankerl::unordered_dense::hash<fe::u128>();
    CHECK(h(fe::make_u128(1, 0)) != h(fe::make_u128(2, 0)));
    CHECK(fe::hash_combine(0, fe::make_u128(1, 0)) != fe::hash_combine(0, fe::make_u128(2, 0)));
}
