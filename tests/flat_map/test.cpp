// Include the header first to check that its standard-library includes suffice.
#include <nonstd/flat_map.hpp>

#include <catch2/catch_test_macros.hpp>
#include <string>

namespace {
struct key_view {
    const char* data;
};

struct transparent_less {
    typedef void is_transparent;
    bool operator()(const std::string& a, const std::string& b) const { return a < b; }
    bool operator()(const std::string& a, key_view b) const { return a.compare(b.data) < 0; }
    bool operator()(key_view a, const std::string& b) const { return b.compare(a.data) > 0; }
};
} // namespace

TEST_CASE("flat_map construction sorts keys and preserves associations", "[flat_map]") {
    nonstd::flat_map<int, int> map(std::vector<int>{3, 1, 2, 1}, std::vector<int>{30, 10, 20, 10});
    REQUIRE(map.size() == 3);
    REQUIRE(map.begin()->first == 1);
    REQUIRE(map.at(1) == 10);
    REQUIRE(map.at(2) == 20);
    REQUIRE(map.at(3) == 30);
}

TEST_CASE("flat_map const reverse iterators use the correct boundaries", "[flat_map][regression]") {
    const nonstd::flat_map<int, int> map{{{1, 10}, {2, 20}, {3, 30}}};
    REQUIRE(map.crbegin().base() == map.end());
    REQUIRE(map.crend().base() == map.begin());
    int expected = 3;
    for(auto it = map.crbegin(); it != map.crend(); ++it, --expected) {
        CAPTURE(expected);
        REQUIRE(it->first == expected);
        REQUIRE(it->second == expected * 10);
    }
    REQUIRE(expected == 0);

    const nonstd::flat_map<int, int> empty;
    REQUIRE(empty.crbegin() == empty.crend());
}

TEST_CASE("flat_map bounds handle present and missing keys", "[flat_map]") {
    nonstd::flat_map<int, int> map{{{1, 10}, {2, 20}, {3, 30}}};
    const auto& view = map;
    REQUIRE(view.lower_bound(2) != view.end());
    REQUIRE(view.lower_bound(2)->first == 2);
    REQUIRE(view.upper_bound(2) != view.end());
    REQUIRE(view.upper_bound(2)->first == 3);
    REQUIRE(view.equal_range(2).second - view.equal_range(2).first == 1);
    REQUIRE(map.lower_bound(4) == map.end());
    REQUIRE(map.upper_bound(0) == map.begin());
}

TEST_CASE("flat_map sorted insertion retains existing values", "[flat_map][regression]") {
    nonstd::flat_map<int, int> map{{{2, 20}, {4, 40}}};
    std::pair<int, int> input[] = {{1, 10}, {2, 200}, {3, 30}, {5, 50}};
    map.insert(nonstd::sorted_unique, input, input + 4);
    REQUIRE(map.size() == 5);
    REQUIRE(map.at(2) == 20);
    const nonstd::flat_map<int, int> expected{{{1, 10}, {2, 20}, {3, 30}, {4, 40}, {5, 50}}};
    REQUIRE(map == expected);

    map.insert(nonstd::sorted_unique, {{6, 60}, {7, 70}});
    REQUIRE(map.size() == 7);
    REQUIRE(map.at(7) == 70);
    map.insert(nonstd::sorted_unique, input, input);
    REQUIRE(map.size() == 7);
}

TEST_CASE("flat_map comparisons handle equal sizes and unequal sizes", "[flat_map][regression]") {
    nonstd::flat_map<int, int> map{{{1, 10}, {2, 20}}};
    nonstd::flat_map<int, int> expected = map;
    REQUIRE(map == expected);
    REQUIRE_FALSE(map != expected);
    const nonstd::flat_map<int, int> shorter{{{1, 10}}};
    REQUIRE(map != shorter);
    REQUIRE(shorter != map);
    REQUIRE(shorter < map);
    REQUIRE(map > shorter);
    REQUIRE(shorter <= map);
    REQUIRE(map >= shorter);

    expected.at(2) = 200;
    REQUIRE(map != expected);
}

TEST_CASE("flat_map supports heterogeneous lookup without key conversion", "[flat_map]") {
    nonstd::flat_map<std::string, int, transparent_less> map{{{"alpha", 1}, {"gamma", 3}}};
    const auto& view = map;
    const key_view alpha = {"alpha"}, beta = {"beta"}, gamma = {"gamma"};
    REQUIRE(map.find(alpha) != map.end());
    REQUIRE(map.find(alpha)->second == 1);
    REQUIRE(view.find(gamma) != view.end());
    REQUIRE(view.find(gamma)->second == 3);
    REQUIRE(map.count(alpha) == 1);
    REQUIRE(view.count(beta) == 0);
    REQUIRE(map.contains(gamma));
    REQUIRE_FALSE(view.contains(beta));
    REQUIRE(map.lower_bound(beta) != map.end());
    REQUIRE(map.lower_bound(beta)->first == "gamma");
    REQUIRE(view.lower_bound(beta) != view.end());
    REQUIRE(view.lower_bound(beta)->first == "gamma");
    REQUIRE(map.upper_bound(alpha) != map.end());
    REQUIRE(map.upper_bound(alpha)->first == "gamma");
    REQUIRE(view.upper_bound(alpha) != view.end());
    REQUIRE(view.upper_bound(alpha)->first == "gamma");
    REQUIRE(map.equal_range(alpha).second - map.equal_range(alpha).first == 1);
    REQUIRE(view.equal_range(beta).first == view.equal_range(beta).second);
}

TEST_CASE("flat_map allocator aware constructors retain entries", "[flat_map]") {
    typedef nonstd::flat_map<int, int> map_type;
    std::allocator<int> allocator;
    map_type map(allocator);
    map.try_emplace(2, 20);
    map.insert_or_assign(2, 22);
    map.emplace(1, 10);
    map_type copy(map, allocator);
    REQUIRE(copy == map);
    map_type moved(std::move(copy), allocator);
    REQUIRE(moved == map);
    map_type range(map.begin(), map.end(), allocator);
    REQUIRE(range == map);
    map_type sorted(nonstd::sorted_unique, map.begin(), map.end(), allocator);
    REQUIRE(sorted == map);
}

TEST_CASE("flat_map extract replace erase and swap preserve entries", "[flat_map]") {
    typedef nonstd::flat_map<int, int> map_type;
    const map_type expected{{{1, 10}, {2, 22}}};
    map_type source = expected;
    map_type::containers extracted = std::move(source).extract();
    REQUIRE(source.empty());
    map_type map;
    map.replace(std::move(extracted.keys), std::move(extracted.values));
    REQUIRE(map == expected);
    map.erase(map.begin());
    REQUIRE(map.size() == 1);
    REQUIRE(map.at(2) == 22);
    map_type other = expected;
    map.swap(other);
    REQUIRE(map == expected);
    REQUIRE(other.size() == 1);
    REQUIRE(other.at(2) == 22);
}

TEST_CASE("flat_map supports move only mapped values", "[flat_map]") {
    nonstd::flat_map<int, std::unique_ptr<int>> owning;
    owning.try_emplace(1, new int(42));
    owning.emplace(2, std::unique_ptr<int>(new int(43)));
    REQUIRE(*owning.at(1) == 42);
    REQUIRE(*owning.at(2) == 43);
}
