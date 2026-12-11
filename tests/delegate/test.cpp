#include <util/delegate.h>

#include <catch2/catch_test_macros.hpp>
#include <unordered_set>

namespace {
int increment(int value) { return value + 1; }
} // namespace

TEST_CASE("delegates can be used as unordered keys", "[delegate][regression]") {
    using callback = util::delegate<int(int)>;
    const auto original = callback::from<&increment>();
    const auto copy = original;
    std::unordered_set<callback> callbacks{original, copy, callback{}};

    REQUIRE(callbacks.size() == 2);
    const auto found = callbacks.find(copy);
    REQUIRE(found != callbacks.end());
    REQUIRE((*found)(41) == 42);
    REQUIRE(callbacks.count(callback{}) == 1);
}
