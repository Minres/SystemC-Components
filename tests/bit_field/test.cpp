#include <catch2/catch_all.hpp>

#include <cstdint>

#include <util/bit_field.h>

namespace {
// The fields a RISC-V hart touches on trap entry (mstatus.MPP, MPIE and MIE).
BEGIN_BF_DECL(status_t, uint32_t);
BF_FIELD(PP, 11, 2);
BF_FIELD(PIE, 7, 1);
BF_FIELD(IE, 3, 1);
END_BF_DECL();

#if defined(_MSC_VER)
#define TEST_NOINLINE __declspec(noinline)
#else
#define TEST_NOINLINE __attribute__((noinline))
#endif

// Kept out of line so the compiler sees the three member writes together through a reference, as it does inside a
// hart's trap entry.
TEST_NOINLINE void save_and_clear_ie(status_t& status) {
    status.PP = 3;
    status.PIE = status.IE;
    status.IE = false;
}
} // namespace

TEST_CASE("Writing one bit field keeps the value just written to another field of the same word", "[bit_field]") {
    status_t status = 0x8; // IE set

    save_and_clear_ie(status);

    REQUIRE(status() == 0x1880); // PP = 3, PIE = 1, IE = 0
}
