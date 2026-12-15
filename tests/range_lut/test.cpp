#include <util/range_lut.h>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <iterator>
#include <limits>
#include <sstream>
#include <string>

using lut_type = util::range_lut<int>;

TEST_CASE("range_lut safely removes absent entries", "[range_lut][regression]") {
    lut_type lut(-1);
    REQUIRE_FALSE(lut.removeEntry(3));
    lut.addEntry(1, 10, 5);
    REQUIRE_FALSE(lut.removeEntry(3));
    REQUIRE(lut.size() == 1);
    REQUIRE(lut.getEntry(10) == 1);
    REQUIRE(lut.removeEntry(1));
    REQUIRE_FALSE(lut.removeEntry(1));
}

TEST_CASE("range_lut starts empty with a configurable null entry", "[range_lut]") {
    const lut_type lut(-1);

    REQUIRE(lut.null_entry == -1);
    REQUIRE(lut.size() == 0);
    REQUIRE(lut.begin() == lut.end());
    REQUIRE(lut.lower_bound(0) == lut.end());
    REQUIRE(lut.getEntry(0) == -1);
    REQUIRE(lut.getEntry(42) == -1);
    REQUIRE(lut.getEntry(std::numeric_limits<uint64_t>::max()) == -1);
    REQUIRE(lut.toString().empty());
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut maps inclusive boundaries and interior addresses", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(0, 0x100, 0x10);
    const auto& view = lut;

    REQUIRE(view.size() == 1);
    REQUIRE(view.getEntry(0xff) == -1);
    for(uint64_t addr = 0x100; addr <= 0x10f; ++addr) {
        CAPTURE(addr);
        REQUIRE(view.getEntry(addr) == 0);
    }
    REQUIRE(view.getEntry(0x110) == -1);
    REQUIRE_NOTHROW(view.validate());
}

TEST_CASE("range_lut maps a single byte without mapping its neighbors", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(7, 0x100, 1);

    REQUIRE(lut.size() == 1);
    REQUIRE(lut.getEntry(0xff) == -1);
    REQUIRE(lut.getEntry(0x100) == 7);
    REQUIRE(lut.getEntry(0x101) == -1);
    REQUIRE(std::distance(lut.begin(), lut.end()) == 1);
    REQUIRE(lut.begin()->second.type == lut_type::SINGLE_BYTE_RANGE);
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut supports both ends of the uint64 address space", "[range_lut]") {
    lut_type lut(-1);
    const auto max_addr = std::numeric_limits<uint64_t>::max();

    SECTION("single byte ranges") {
        lut.addEntry(1, 0, 1);
        lut.addEntry(2, max_addr, 1);
        REQUIRE(lut.getEntry(0) == 1);
        REQUIRE(lut.getEntry(1) == -1);
        REQUIRE(lut.getEntry(max_addr - 1) == -1);
        REQUIRE(lut.getEntry(max_addr) == 2);
    }
    SECTION("multiple byte ranges") {
        lut.addEntry(1, 0, 2);
        lut.addEntry(2, max_addr - 1, 2);
        REQUIRE(lut.getEntry(0) == 1);
        REQUIRE(lut.getEntry(1) == 1);
        REQUIRE(lut.getEntry(2) == -1);
        REQUIRE(lut.getEntry(max_addr - 2) == -1);
        REQUIRE(lut.getEntry(max_addr - 1) == 2);
        REQUIRE(lut.getEntry(max_addr) == 2);
    }
    REQUIRE(lut.size() == 2);
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut looks up unsorted insertions including gaps and adjacent ranges", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(3, 30, 5);
    lut.addEntry(1, 10, 5);
    lut.addEntry(4, 35, 1);
    lut.addEntry(2, 15, 5);

    REQUIRE(lut.size() == 4);
    for(uint64_t addr = 0; addr < 40; ++addr) {
        CAPTURE(addr);
        const int expected = addr >= 10 && addr < 15 ? 1 : addr >= 15 && addr < 20 ? 2 : addr >= 30 && addr < 35 ? 3 : addr == 35 ? 4 : -1;
        REQUIRE(lut.getEntry(addr) == expected);
    }
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut rejects insertion at an existing boundary without changing the table", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(1, 10, 5);
    lut.addEntry(2, 20, 1);
    const auto before = lut.toString();

    SECTION("begin boundary") { REQUIRE_THROWS_AS(lut.addEntry(3, 10, 2), std::runtime_error); }
    SECTION("end boundary") { REQUIRE_THROWS_AS(lut.addEntry(3, 14, 2), std::runtime_error); }
    SECTION("single byte boundary") { REQUIRE_THROWS_AS(lut.addEntry(3, 20, 1), std::runtime_error); }

    REQUIRE(lut.size() == 2);
    REQUIRE(lut.toString() == before);
    REQUIRE(lut.getEntry(10) == 1);
    REQUIRE(lut.getEntry(14) == 1);
    REQUIRE(lut.getEntry(20) == 2);
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut rejects address wraparound without changing existing mappings", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(1, 10, 5);
    const auto max_addr = std::numeric_limits<uint64_t>::max();

    SECTION("overflow by one") { REQUIRE_THROWS_AS(lut.addEntry(2, max_addr, 2), std::runtime_error); }
    SECTION("overflow by several bytes") { REQUIRE_THROWS_AS(lut.addEntry(2, max_addr - 3, 8), std::runtime_error); }
    SECTION("zero size at a nonzero base") { REQUIRE_THROWS_AS(lut.addEntry(2, 30, 0), std::runtime_error); }

    REQUIRE(lut.size() == 1);
    REQUIRE(std::distance(lut.begin(), lut.end()) == 2);
    REQUIRE(lut.getEntry(10) == 1);
    REQUIRE(lut.getEntry(14) == 1);
    REQUIRE(lut.getEntry(30) == -1);
    REQUIRE(lut.getEntry(max_addr) == -1);
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut validates overlapping ranges after insertion", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(1, 10, 10);

    SECTION("partially overlapping ranges") { lut.addEntry(2, 15, 10); }
    SECTION("nested range") { lut.addEntry(2, 12, 3); }
    SECTION("enclosing range") { lut.addEntry(2, 5, 20); }
    SECTION("single byte within a range") { lut.addEntry(2, 15, 1); }

    // Overlap checking is deferred to validate(); addEntry only checks the base boundary.
    REQUIRE(lut.size() == 2);
    REQUIRE_THROWS_AS(lut.validate(), std::runtime_error);
}

TEST_CASE("range_lut removes a mapped range and preserves other mappings", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(1, 10, 5);
    lut.addEntry(2, 20, 1);
    lut.addEntry(3, 30, 5);
    int removed = 0;

    SECTION("first range") { removed = 1; }
    SECTION("single byte range") { removed = 2; }
    SECTION("last range") { removed = 3; }

    REQUIRE(lut.removeEntry(removed));
    REQUIRE(lut.size() == 2);
    for(uint64_t addr = 0; addr < 40; ++addr) {
        CAPTURE(addr, removed);
        int expected = addr >= 10 && addr < 15 ? 1 : addr == 20 ? 2 : addr >= 30 && addr < 35 ? 3 : -1;
        if(expected == removed)
            expected = -1;
        REQUIRE(lut.getEntry(addr) == expected);
    }
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut removes the last mapping and permits reuse", "[range_lut]") {
    lut_type lut(-1);
    const auto size = GENERATE(1, 5);
    lut.addEntry(1, 10, size);

    REQUIRE(lut.removeEntry(1));
    REQUIRE(lut.size() == 0);
    REQUIRE(lut.begin() == lut.end());
    REQUIRE(lut.getEntry(10) == -1);
    REQUIRE_NOTHROW(lut.validate());

    lut.addEntry(2, 10, size);
    REQUIRE(lut.size() == 1);
    REQUIRE(lut.getEntry(10) == 2);
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut removes one range per call when values repeat", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(7, 30, 1);
    lut.addEntry(7, 10, 5);

    REQUIRE(lut.removeEntry(7));
    REQUIRE(lut.size() == 1);
    REQUIRE(lut.getEntry(10) == -1);
    REQUIRE(lut.getEntry(14) == -1);
    REQUIRE(lut.getEntry(30) == 7);
    REQUIRE_NOTHROW(lut.validate());

    REQUIRE(lut.removeEntry(7));
    REQUIRE(lut.size() == 0);
    REQUIRE(lut.begin() == lut.end());
}

TEST_CASE("range_lut clear resets boundaries and count and allows reuse", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(1, 10, 5);
    lut.addEntry(2, 20, 1);

    lut.clear();
    lut.clear();
    REQUIRE(lut.size() == 0);
    REQUIRE(lut.begin() == lut.end());
    REQUIRE(lut.getEntry(10) == -1);
    REQUIRE(lut.getEntry(20) == -1);
    REQUIRE(lut.toString().empty());
    REQUIRE_NOTHROW(lut.validate());

    lut.addEntry(3, 10, 5);
    REQUIRE(lut.size() == 1);
    REQUIRE(lut.getEntry(14) == 3);
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut iterators expose sorted boundary markers", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(3, 30, 1);
    lut.addEntry(1, 10, 5);
    const auto& view = lut;
    auto iter = view.begin();

    REQUIRE(iter != view.end());
    REQUIRE(iter->first == 10);
    REQUIRE(iter->second.index == 1);
    REQUIRE(iter->second.type == lut_type::BEGIN_RANGE);
    ++iter;
    REQUIRE(iter != view.end());
    REQUIRE(iter->first == 14);
    REQUIRE(iter->second.index == 1);
    REQUIRE(iter->second.type == lut_type::END_RANGE);
    ++iter;
    REQUIRE(iter != view.end());
    REQUIRE(iter->first == 30);
    REQUIRE(iter->second.index == 3);
    REQUIRE(iter->second.type == lut_type::SINGLE_BYTE_RANGE);
    REQUIRE(++iter == view.end());
    REQUIRE(view.size() == 2); // Logical ranges, rather than boundary marker count.

    for(const auto addr : {0, 10, 11, 14, 15, 30, 31}) {
        CAPTURE(addr);
        const auto boundary = view.lower_bound(addr);
        if(addr > 30) {
            REQUIRE(boundary == view.end());
        } else {
            REQUIRE(boundary != view.end());
            REQUIRE(boundary->first == (addr <= 10 ? 10 : addr <= 14 ? 14 : 30));
        }
    }
}

TEST_CASE("range_lut supports nonintegral entries", "[range_lut]") {
    util::range_lut<std::string> lut("unmapped");
    lut.addEntry("memory", 0x100, 0x10);
    lut.addEntry("register", 0x200, 1);

    REQUIRE(lut.getEntry(0xff) == "unmapped");
    REQUIRE(lut.getEntry(0x108) == "memory");
    REQUIRE(lut.getEntry(0x200) == "register");
    REQUIRE(lut.removeEntry("memory"));
    REQUIRE(lut.getEntry(0x108) == "unmapped");
    REQUIRE(lut.getEntry(0x200) == "register");
    REQUIRE_NOTHROW(lut.validate());
}

TEST_CASE("range_lut formats ranges in address order with hexadecimal addresses and decimal values", "[range_lut]") {
    lut_type lut(-1);
    lut.addEntry(42, 0xab00, 0x10);
    lut.addEntry(26, 0x10, 2);
    const std::string expected = "  from 0x0000000000000010 to 0x0000000000000011 as 26\n"
                                 "  from 0x000000000000AB00 to 0x000000000000AB0F as 42\n";

    REQUIRE(lut.toString() == expected);
    std::ostringstream stream;
    REQUIRE(&(stream << lut) == &stream);
    REQUIRE(stream.str() == expected);
}

// These tests describe intended behavior for known defects without changing the header.
// Catch2 reports their failures as expected, and flags an unexpected pass after a fix.
TEST_CASE("range_lut rejects zero size at address zero", "[range_lut][known-defect][!shouldfail]") {
    lut_type lut(-1);
    REQUIRE_THROWS_AS(lut.addEntry(1, 0, 0), std::runtime_error);
}

TEST_CASE("range_lut includes single byte mappings in text output", "[range_lut][known-defect][!shouldfail]") {
    lut_type lut(-1);
    lut.addEntry(7, 0xab, 1);
    REQUIRE(lut.toString() == "  from 0x00000000000000AB to 0x00000000000000AB as 7\n");
}
