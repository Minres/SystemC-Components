// Keep this translation unit independent of Catch2's C++14 requirement.
#include <nonstd/flat_map.hpp>

namespace {
struct transparent_less {
    typedef void is_transparent;
    bool operator()(int a, int b) const { return a < b; }
};
} // namespace

// Instantiating these bodies checks library compatibility as well as syntax.
bool flat_map_cpp11_compile_check() {
    typedef nonstd::flat_map<int, int, transparent_less> map_type;
    map_type map(std::vector<int>{3, 1, 2}, std::vector<int>{30, 10, 20});
    std::pair<int, int> input[] = {{4, 40}, {5, 50}};
    map.insert(nonstd::sorted_unique, input, input + 2);
    const map_type& view = map;
    map.lower_bound(2L);
    map.upper_bound(2L);
    map.equal_range(2L);
    view.lower_bound(2L);
    view.upper_bound(2L);
    view.equal_range(2L);
    view.crbegin();
    view.crend();
    std::allocator<int> allocator;
    map_type copy(map, allocator);
    nonstd::flat_map<int, std::unique_ptr<int>> owning;
    owning.try_emplace(1, new int(42));
    return map == copy;
}
