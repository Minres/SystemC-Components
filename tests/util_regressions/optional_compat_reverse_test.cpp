#include <nonstd/optional.hpp>
#include <nonstd/span.h>
#include <nonstd/variant.hpp>

#include <catch2/catch_test_macros.hpp>
#include <utility>

TEST_CASE("optional coexists with span and variant when included last", "[nonstd][regression]") {
    using std::get;
    nonstd::variant<int, double> variant(42);
    nonstd::optional<int> value(get<int>(variant));
    nonstd::span<int> view(&*value, 1);
    REQUIRE(view[0] == 42);
    value.reset();
    REQUIRE(value.value_or(17) == 17);
}
