#include <nonstd/optional.hpp>
#include <nonstd/span.h>
#include <nonstd/variant.hpp>

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <memory>
#include <utility>

TEST_CASE("optional coexists with span and variant when included first", "[nonstd][regression]") {
    using std::get;
    nonstd::optional<int> value;
    REQUIRE_FALSE(value.has_value());
    value.emplace(42);
    REQUIRE(std::hash<nonstd::optional<int>>{}(value) == std::hash<int>{}(42));

    nonstd::span<int> view(&*value, 1);
    nonstd::variant<int, double> variant(view[0]);
    REQUIRE(get<int>(variant) == 42);

    nonstd::optional<std::unique_ptr<int>> owned(std::make_unique<int>(17));
    REQUIRE(**owned == 17);
    owned.reset();
    REQUIRE_FALSE(owned.has_value());
}
