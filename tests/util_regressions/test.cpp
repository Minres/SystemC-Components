#include <util/pool_allocator.h>
#include <util/ring_buffer.h>
#include <util/sparse_array.h>
#include <util/thread_pool.h>

#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {
struct throwing_element {
    int value{0};
    bool fail{false};

    throwing_element() = default;
    throwing_element(int value, bool fail = false)
    : value(value)
    , fail(fail) {}

    throwing_element& operator=(throwing_element const& other) {
        value = other.value;
        if(other.fail)
            throw std::runtime_error("copy assignment failed");
        return *this;
    }

    throwing_element& operator=(throwing_element&& other) {
        value = other.value;
        if(other.fail)
            throw std::runtime_error("move assignment failed");
        return *this;
    }
};

struct task_receiver {
    int consume(std::unique_ptr<int> value) { return *value; }
};
} // namespace

TEST_CASE("ring_buffer preserves its state after failed insertions", "[util][regression]") {
    for(bool moving : {false, true}) {
        CAPTURE(moving);
        util::ring_buffer<throwing_element> buffer(2);
        throwing_element rejected(99, true);
        auto insert_rejected = [&]() {
            if(moving)
                buffer.push_back(std::move(rejected));
            else
                buffer.push_back(rejected);
        };
        REQUIRE_THROWS_AS(insert_rejected(), std::runtime_error);
        REQUIRE(buffer.size() == 0);
        REQUIRE(buffer.begin() == buffer.end());

        buffer.push_back(throwing_element(1));
        REQUIRE_THROWS_AS(insert_rejected(), std::runtime_error);
        REQUIRE(buffer.size() == 1);
        REQUIRE_FALSE(buffer.full());
        REQUIRE(buffer.front().value == 1);
        REQUIRE(buffer.back().value == 1);

        buffer.push_back(throwing_element(2));
        REQUIRE(buffer.full());
        buffer.pop_front();
        buffer.push_back(throwing_element(3));
        REQUIRE(buffer.front().value == 2);
        REQUIRE(buffer.back().value == 3);
    }
}

TEST_CASE("thread_pool consumes move-only arguments and propagates task results", "[util][regression]") {
    util::thread_pool pool;
    std::unique_ptr<int> value(new int(42));
    auto result = pool.enqueue([](std::unique_ptr<int> input) { return *input; }, std::move(value));
    REQUIRE_FALSE(value);
    task_receiver receiver;
    auto member_result = pool.enqueue(&task_receiver::consume, &receiver, std::unique_ptr<int>(new int(17)));
    int changed = 0;
    auto void_result = pool.enqueue([](int& target, std::unique_ptr<int> input) { target = *input; }, std::ref(changed),
                                    std::unique_ptr<int>(new int(23)));
    auto reference_result = pool.enqueue([](int& target) -> int& { return target; }, std::ref(changed));
    auto failure =
        pool.enqueue([](std::unique_ptr<int>) -> int { throw std::runtime_error("task failed"); }, std::unique_ptr<int>(new int(1)));
    pool.start(2);
    REQUIRE(result.get() == 42);
    REQUIRE(member_result.get() == 17);
    void_result.get();
    REQUIRE(changed == 23);
    REQUIRE(&reference_result.get() == &changed);
    REQUIRE_THROWS_AS(failure.get(), std::runtime_error);
}

TEST_CASE("pool allocator rounds sizes up and returns blocks to their source pool", "[util][allocator][regression]") {
    util::stl_pool_allocator<int> allocator;
    for(size_t count : {0, 1, 2, 3, 5, 255, 257, 511, 512, 513, 1024, 1025, 2048, 2049, 4095, 4096, 4097}) {
        CAPTURE(count);
        auto* first = allocator.allocate(count);
        auto* second = allocator.allocate(count);
        std::fill_n(first, count, 17);
        std::fill_n(second, count, 42);
        for(size_t i = 0; i < count; ++i) {
            REQUIRE(first[i] == 17);
            REQUIRE(second[i] == 42);
        }
        allocator.deallocate(first, count);
        if(count <= 4096) {
            auto* reused = allocator.allocate(count);
            REQUIRE(reused == first);
            allocator.deallocate(reused, count);
        }
        allocator.deallocate(second, count);
    }
    REQUIRE_THROWS_AS(allocator.allocate(allocator.max_size() + 1), std::bad_array_new_length);
}

TEST_CASE("ring_buffer clear releases resources and permits reuse", "[util][regression]") {
    util::ring_buffer<std::shared_ptr<std::string>> buffer(2);
    REQUIRE(buffer.begin() == buffer.end());
    auto value = std::make_shared<std::string>(100, 'x');
    std::weak_ptr<std::string> observer = value;
    buffer.push_back(value);
    value.reset();
    REQUIRE_FALSE(observer.expired());

    buffer.clear();
    REQUIRE(observer.expired());
    REQUIRE(buffer.empty());
    REQUIRE(buffer.begin() == buffer.end());
    const auto& view = buffer;
    REQUIRE(view.cbegin() == view.cend());
    REQUIRE(view.begin() == view.end());
    REQUIRE(buffer.capacity() == 2);
    buffer.clear();

    buffer.push_back(std::make_shared<std::string>(100, 'y'));
    REQUIRE(*buffer.front() == std::string(100, 'y'));
    buffer.clear();
}

TEST_CASE("sparse_array owns pages exclusively and keeps byte indices distinct", "[util][regression]") {
    using fixed_array = util::sparse_array<unsigned char, 1024, 1>;
    using dynamic_array = util::sparse_array<unsigned char, 0>;
    STATIC_REQUIRE_FALSE(std::is_copy_constructible<fixed_array>::value);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable<fixed_array>::value);
    STATIC_REQUIRE_FALSE(std::is_copy_constructible<dynamic_array>::value);
    STATIC_REQUIRE_FALSE(std::is_copy_assignable<dynamic_array>::value);

    fixed_array fixed;
    dynamic_array dynamic(1024, 1);
    REQUIRE_FALSE(fixed.is_allocated(512));
    REQUIRE_FALSE(dynamic.is_allocated(512));
    fixed[0] = 7;
    dynamic[0] = 7;
    fixed[512] = 42;
    dynamic[512] = 42;
    REQUIRE(fixed[0] == 7);
    REQUIRE(dynamic[0] == 7);
    REQUIRE(fixed[512] == 42);
    REQUIRE(dynamic[512] == 42);
    REQUIRE(fixed.is_allocated(512));
    REQUIRE(dynamic.is_allocated(512));
    REQUIRE(fixed(256)[0] == 42);
    REQUIRE(dynamic(256)[0] == 42);
    REQUIRE(fixed[513] == 0);
    REQUIRE(dynamic[513] == 0);
}

TEST_CASE("thread_pool binds values and explicit references to queued tasks", "[util][regression]") {
    util::thread_pool pool;
    auto sum = pool.enqueue([](int a, int b) { return a + b; }, 19, 23);
    int value = 0;
    auto update = pool.enqueue([](int& target, int v) { target = v; }, std::ref(value), 7);
    auto nullary = pool.enqueue([]() { return 11; });
    pool.start(2);
    REQUIRE(sum.get() == 42);
    update.get();
    REQUIRE(value == 7);
    REQUIRE(nullary.get() == 11);
}
