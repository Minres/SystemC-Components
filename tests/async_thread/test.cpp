#include <scc/async_thread.h>
#include <scc/configurer.h>

#include <atomic>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <future>
#include <memory>
#include <thread>

struct completion_monitor : sc_core::sc_module {
    SC_HAS_PROCESS(completion_monitor);

    completion_monitor(sc_core::sc_module_name name)
    : sc_core::sc_module(name) {
        SC_THREAD(run);
    }

    void run() {
        for(unsigned i = 0; i < 2; ++i) {
            executor.start([]() { return sc_core::sc_time(10, sc_core::SC_NS); });
            wait(executor.thread_finish_event());
        }
        finished = true;
        completion_time = sc_core::sc_time_stamp();
    }

    scc::async_thread executor;
    bool finished{false};
    sc_core::sc_time completion_time;
};

TEST_CASE("async_thread destruction discards an already queued completion", "[async_thread][regression]") {
    std::unique_ptr<scc::async_thread> dying(new scc::async_thread("queued"));
    dying->start([]() { return sc_core::SC_ZERO_TIME; });
    auto* registry = sc_core::sc_get_curr_simcontext()->get_prim_channel_registry();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while(!registry->pending_async_updates() && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    REQUIRE(registry->pending_async_updates());
    dying.reset();

    completion_monitor monitor("monitor");
    const auto finish_deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while(!monitor.finished && std::chrono::steady_clock::now() < finish_deadline) {
        sc_core::sc_start(sc_core::sc_time(1, sc_core::SC_NS));
        std::this_thread::yield();
    }
    REQUIRE(monitor.finished);
}

TEST_CASE("async_thread destruction joins its worker and completion still notifies", "[async_thread][regression]") {
    std::promise<void> release;
    auto gate = release.get_future();
    std::promise<void> started;
    auto ready = started.get_future();
    std::atomic<bool> finished{false};
    std::unique_ptr<scc::async_thread> dying = scc::make_unique<scc::async_thread>("dying");
    dying->start([&]() {
        started.set_value();
        gate.wait();
        finished.store(true);
        return sc_core::SC_ZERO_TIME;
    });
    ready.wait();
    std::thread releaser([&]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        release.set_value();
    });
    dying.reset();
    const bool joined = finished.load();
    releaser.join();
    REQUIRE(joined);

    completion_monitor monitor("monitor");
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    while(!monitor.finished && std::chrono::steady_clock::now() < deadline) {
        sc_core::sc_start(sc_core::sc_time(1, sc_core::SC_NS));
        std::this_thread::yield();
    }
    REQUIRE(monitor.finished);
    REQUIRE(monitor.completion_time >= sc_core::sc_time(10, sc_core::SC_NS));
}

int sc_main(int argc, char* argv[]) {
    scc::init_logging(scc::LogConfig().logLevel(scc::log::FATAL).logAsync(false));
    scc::configurer config("");
    return Catch::Session().run(argc, argv);
}
