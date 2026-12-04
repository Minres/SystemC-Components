#ifndef SCC_ROUTER_TEST_HELPERS_H
#define SCC_ROUTER_TEST_HELPERS_H

#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#endif
#include <systemc>
#include <tlm/scc/initiator_mixin.h>
#include <tlm/scc/memory_map_collector.h>
#include <tlm/scc/target_mixin.h>

#include <array>
#include <cstdint>
#include <utility>
#include <vector>

namespace router_test_helpers {

inline sc_core::sc_time ns(double value) { return sc_core::sc_time(value, sc_core::SC_NS); }

struct marker_extension : tlm::tlm_extension<marker_extension> {
    tlm::tlm_extension_base* clone() const override { return new marker_extension(*this); }
    void copy_from(tlm::tlm_extension_base const&) override {}
};

// Stack-owned payload and storage, with an owning reference throughout AT traffic.
// Router queues may acquire additional references; free() records their release.
struct transaction : tlm::tlm_mm_interface {
    std::array<unsigned char, 16> data{};
    marker_extension marker;
    tlm::tlm_generic_payload gp{this};
    unsigned frees{0};

    transaction(uint64_t address, tlm::tlm_command command = tlm::TLM_WRITE_COMMAND, unsigned length = 4) {
        gp.acquire();
        gp.set_address(address);
        gp.set_command(command);
        gp.set_data_ptr(data.data());
        gp.set_data_length(length);
        gp.set_streaming_width(length);
        gp.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        gp.set_extension(&marker);
        for(unsigned i = 0; i < data.size(); ++i)
            data[i] = static_cast<unsigned char>(0x40 + i);
    }
    ~transaction() override {
        gp.clear_extension<marker_extension>();
        gp.release();
    }
    void free(tlm::tlm_generic_payload*) override { ++frees; }
    transaction(transaction const&) = delete;
    transaction& operator=(transaction const&) = delete;
};

struct observation {
    tlm::tlm_generic_payload* payload;
    uint64_t address;
    tlm::tlm_command command;
    unsigned length;
    unsigned streaming_width;
    unsigned char* byte_enables;
    unsigned byte_enable_length;
    marker_extension* marker;
    sc_core::sc_time delay;
};

template <unsigned WIDTH> struct recording_target : sc_core::sc_module {
    tlm::scc::target_mixin<tlm::tlm_target_socket<WIDTH>> socket{"socket"};
    std::array<unsigned char, 256> memory{};
    std::vector<observation> blocking, debug, dmi, requests;
    uint64_t memory_base{0};
    bool grant_dmi{true};
    tlm::tlm_dmi::dmi_access_e permissions{tlm::tlm_dmi::DMI_ACCESS_READ_WRITE};
    uint64_t dmi_start{0}, dmi_end{255};
    tlm::tlm_response_status response{tlm::TLM_OK_RESPONSE};
    unsigned debug_count{3};
    bool async_response{false};
    sc_core::sc_time blocking_wait{sc_core::SC_ZERO_TIME};
    unsigned active_blocking{0}, max_active_blocking{0};
    unsigned responses_sent{0};

    recording_target(sc_core::sc_module_name name)
    : sc_module(name) {
        socket.register_b_transport([this](auto& gp, auto& delay) {
            blocking.push_back(observe(gp, delay));
            ++active_blocking;
            if(active_blocking > max_active_blocking)
                max_active_blocking = active_blocking;
            if(blocking_wait != sc_core::SC_ZERO_TIME)
                sc_core::wait(blocking_wait);
            transfer(gp);
            --active_blocking;
            delay += ns(7);
        });
        socket.register_transport_dbg([this](auto& gp) {
            debug.push_back(observe(gp, sc_core::SC_ZERO_TIME));
            if(auto* ext = gp.template get_extension<tlm::scc::memory_map_extension>()) {
                ext->node.name = this->name();
                return 0u;
            }
            transfer(gp);
            return debug_count;
        });
        socket.register_get_direct_mem_ptr([this](auto& gp, auto& grant) {
            dmi.push_back(observe(gp, sc_core::SC_ZERO_TIME));
            grant.set_start_address(dmi_start);
            grant.set_end_address(dmi_end);
            grant.set_dmi_ptr(memory.data());
            grant.set_granted_access(permissions);
            grant.set_read_latency(ns(2));
            grant.set_write_latency(ns(3));
            return grant_dmi;
        });
        socket.register_nb_transport_fw([this](auto& gp, auto& phase, auto& delay) {
            if(phase != tlm::BEGIN_REQ)
                return tlm::TLM_COMPLETED;
            requests.push_back(observe(gp, delay));
            transfer(gp);
            if(!async_response) {
                delay += ns(7);
                return tlm::TLM_COMPLETED;
            }
            // Hold the payload until the downstream annotated response has completed.
            gp.acquire();
            sc_core::sc_spawn([this, &gp, response_delay = delay + ns(30)]() {
                sc_core::wait(response_delay);
                tlm::tlm_phase response_phase = tlm::BEGIN_RESP;
                auto delay = sc_core::SC_ZERO_TIME;
                socket->nb_transport_bw(gp, response_phase, delay);
                ++responses_sent;
                sc_core::wait(delay);
                gp.release();
            });
            phase = tlm::END_REQ;
            delay += ns(2);
            return tlm::TLM_UPDATED;
        });
    }

    static observation observe(tlm::tlm_generic_payload& gp, sc_core::sc_time delay) {
        return {&gp,
                gp.get_address(),
                gp.get_command(),
                gp.get_data_length(),
                gp.get_streaming_width(),
                gp.get_byte_enable_ptr(),
                gp.get_byte_enable_length(),
                gp.get_extension<marker_extension>(),
                delay};
    }

    void transfer(tlm::tlm_generic_payload& gp) {
        // A recording target accepts addresses outside its backing storage, too,
        // so that a fallback route can be observed independently of memory behavior.
        const auto offset = gp.get_address() - memory_base;
        const auto width = gp.get_streaming_width();
        if(offset < memory.size() && width) {
            for(unsigned i = 0; i < gp.get_data_length(); ++i) {
                if(gp.get_byte_enable_ptr() && gp.get_byte_enable_length() && !gp.get_byte_enable_ptr()[i % gp.get_byte_enable_length()])
                    continue;
                const auto index = offset + i % width;
                if(index >= memory.size())
                    break;
                if(gp.is_write())
                    memory[index] = gp.get_data_ptr()[i];
                else if(gp.is_read())
                    gp.get_data_ptr()[i] = memory[index];
            }
        }
        gp.set_response_status(response);
        gp.set_dmi_allowed(grant_dmi);
    }
};

template <unsigned WIDTH> struct recording_initiator : sc_core::sc_module {
    tlm::scc::initiator_mixin<tlm::tlm_initiator_socket<WIDTH>> socket{"socket"};
    std::vector<std::pair<uint64_t, uint64_t>> invalidations;
    std::vector<observation> responses;
    unsigned end_requests{0};
    bool explicit_end_response{false};

    recording_initiator(sc_core::sc_module_name name)
    : sc_module(name) {
        socket.register_invalidate_direct_mem_ptr([this](auto start, auto end) { invalidations.emplace_back(start, end); });
        socket.register_nb_transport_bw([this](auto& gp, auto& phase, auto& delay) {
            if(phase == tlm::END_REQ) {
                ++end_requests;
                return tlm::TLM_ACCEPTED;
            }
            if(phase == tlm::BEGIN_RESP) {
                responses.push_back(recording_target<WIDTH>::observe(gp, delay));
                return explicit_end_response ? tlm::TLM_ACCEPTED : tlm::TLM_COMPLETED;
            }
            return tlm::TLM_ACCEPTED;
        });
    }
};

} // namespace router_test_helpers
#endif
