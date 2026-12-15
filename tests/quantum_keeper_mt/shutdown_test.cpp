#include <tlm/scc/qk/global_time_keeper.h>

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <memory>
#include <thread>
#include <tlm_utils/tlm_quantumkeeper.h>

namespace {
struct local_time_keeper : tlm::scc::qk::global_time_keeper {
    using global_time_keeper::get_channel_index;
    using global_time_keeper::start;

    void fill_pending_tasks() {
        for(size_t i = 0; i < pending_tasks.capacity(); ++i)
            pending_tasks.emplace(0, 0, tlm::scc::qk::callback_task());
    }

    size_t queued_updates(size_t client) { return client_coms_channels[client].client2time_keeper.size(); }
};
} // namespace

TEST_CASE("global time keeper joins an idle worker during destruction", "[quantum_keeper][regression]") {
    for(unsigned iteration = 0; iteration < 16; ++iteration) {
        std::unique_ptr<local_time_keeper> keeper(new local_time_keeper);
        const auto client = keeper->get_channel_index();
        keeper->update_client_time_ticks(client, 1);
        keeper->start();
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while(keeper->queued_updates(client) && std::chrono::steady_clock::now() < deadline)
            std::this_thread::yield();
        REQUIRE(keeper->queued_updates(client) == 0);
        keeper.reset();
    }
}

TEST_CASE("global time keeper shuts down when its output queue is full", "[quantum_keeper][regression]") {
    std::unique_ptr<local_time_keeper> keeper(new local_time_keeper);
    const auto client = keeper->get_channel_index();
    keeper->fill_pending_tasks();
    keeper->update_client_time_ticks(client, 1);
    keeper->schedule_task(client, tlm::scc::qk::callback_task([]() { return sc_core::SC_ZERO_TIME; }), 2);
    keeper->start();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    // The first update is consumed before forwarding the next task blocks.
    while(keeper->queued_updates(client) > 1 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::yield();
    REQUIRE(keeper->queued_updates(client) == 1);
    keeper.reset();
}

int sc_main(int argc, char* argv[]) {
    tlm_utils::tlm_quantumkeeper::set_global_quantum(sc_core::sc_time(1, sc_core::SC_US));
    return Catch::Session().run(argc, argv);
}
