#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <scc/report.h>
#include <stdexcept>
#include <sysc/communication/sc_prim_channel.h>
#include <systemc>
#include <thread>
#include <vector>

namespace scc {
struct async_thread : sc_core::sc_prim_channel {

    async_thread()
    : async_thread(sc_core::sc_gen_unique_name("async_thread")) {}

    explicit async_thread(const char* nm)
    : sc_core::sc_prim_channel{nm}
    , dispatcher(get_dispatcher()) {}

    ~async_thread() override {
        // The callback must be able to finish without further kernel progress.
        if(t1.joinable())
            t1.join();
    }

    void start(std::function<sc_core::sc_time()> const& f) {
        if(completion->active)
            throw std::logic_error("async_thread already active");
        if(t1.joinable())
            t1.join();
        SCCTRACE(SCOBJ) << "Starting new thread";
        auto state = std::weak_ptr<completion_state>(completion);
        auto updates = dispatcher;
        t1 = std::thread([state, updates, f]() { updates->post(state, f().value()); });
        completion->active = true;
    }

    const sc_core::sc_event& thread_finish_event() const { return completion->event; }

private:
    struct completion_state {
        sc_core::sc_event event;
        bool active{false};
    };

    // Only this simulation-lifetime channel is queued in the kernel. Executors
    // can disappear while their weak completion references remain queued.
    struct completion_dispatcher : sc_core::sc_prim_channel {
        completion_dispatcher()
        : sc_core::sc_prim_channel(sc_core::sc_gen_unique_name("async_thread_completion")) {}

        void post(std::weak_ptr<completion_state> const& state, uint64_t finish_time) {
            std::lock_guard<std::mutex> lock(mutex);
            pending.push_back({state, finish_time});
            async_request_update();
        }

    private:
        struct pending_completion {
            std::weak_ptr<completion_state> state;
            uint64_t finish_time;
        };

        void update() override {
            std::vector<pending_completion> ready;
            {
                std::lock_guard<std::mutex> lock(mutex);
                ready.swap(pending);
            }
            for(auto const& entry : ready) {
                if(auto state = entry.state.lock()) {
                    state->active = false;
                    auto end_time = sc_core::sc_time::from_value(entry.finish_time);
                    state->event.notify(end_time > sc_core::sc_time_stamp() ? end_time - sc_core::sc_time_stamp() : sc_core::SC_ZERO_TIME);
                }
            }
        }

        std::mutex mutex;
        std::vector<pending_completion> pending;
    };

    static std::shared_ptr<completion_dispatcher> get_dispatcher() {
        static auto instance = std::make_shared<completion_dispatcher>();
        return instance;
    }

    std::shared_ptr<completion_dispatcher> dispatcher;
    std::shared_ptr<completion_state> completion{std::make_shared<completion_state>()};
    std::thread t1;
};
} // namespace scc
