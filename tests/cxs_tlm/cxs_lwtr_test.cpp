#include <cxs/lwtr/tlm_recorder_module.h>
#include <factory.h>
#include <tlm/nw/initiator_mixin.h>
#include <tlm/nw/target_mixin.h>
#undef CHECK
#include <catch2/catch_all.hpp>

namespace {
using payload = cxs::cxs_flit_payload;
using phase_type = tlm::tlm_phase;

struct recorder_path : sc_core::sc_module {
    tlm::nw::initiator_mixin<cxs::cxs_flit_initiator_socket<>, cxs::cxs_flit_types> source{"source"};
    cxs::lwtr::csx_recorder_module<256> first;
    cxs::lwtr::csx_recorder_module<256> second;
    tlm::nw::target_mixin<cxs::cxs_flit_target_socket<>, false, cxs::cxs_flit_types> sink{"sink"};
    tlm::tlm_sync_enum result{tlm::TLM_UPDATED};
    unsigned fw_calls{0}, bw_calls{0}, debug_calls{0};

    recorder_path(sc_core::sc_module_name name, ::lwtr::tx_db* db, bool enabled = true)
    : sc_module(name)
    , first("first", enabled, db)
    , second("second", enabled, db) {
        source(first.ts);
        first.is(second.ts);
        second.is(sink);
        source.register_nb_transport_bw([this](payload&, phase_type& phase, sc_core::sc_time& delay) {
            ++bw_calls;
            delay += sc_core::sc_time(3, sc_core::SC_NS);
            if(result == tlm::TLM_UPDATED)
                phase = tlm::nw::CONFIRM;
            return result;
        });
        sink.register_nb_transport_fw([this](payload&, phase_type& phase, sc_core::sc_time& delay) {
            ++fw_calls;
            delay += sc_core::sc_time(3, sc_core::SC_NS);
            if(result == tlm::TLM_UPDATED)
                phase = tlm::nw::CONFIRM;
            return result;
        });
        sink.register_b_transport([this](payload&, sc_core::sc_time& delay) {
            ++fw_calls;
            delay += sc_core::sc_time(3, sc_core::SC_NS);
        });
        sink.register_transport_dbg([this](payload&) {
            ++debug_calls;
            return 7u;
        });
    }
};

struct recorder_bench : sc_core::sc_module {
    ::lwtr::tx_db db{"cxs_lwtr_test"};
    recorder_path enabled{"enabled", &db};
    recorder_path disabled{"disabled", &db, false};
    recorder_path no_db{"no_db", nullptr};

    recorder_bench()
    : recorder_bench(sc_core::sc_gen_unique_name("lwtr_bench")) {}

    explicit recorder_bench(sc_core::sc_module_name name)
    : sc_module(name) {}
};
factory::add<recorder_bench> bench;

struct capture {
    std::vector<::lwtr::tx_handle> ended;
    std::vector<std::string> phases;
    std::vector<::lwtr::object> payload_fields;
    unsigned begins{0}, parents{0}, predecessors{0}, payloads{0};
    uint64_t handles, relations, attributes;

    capture() {
        handles = ::lwtr::tx_handle::register_class_cb(
            [this](::lwtr::tx_handle const& h, ::lwtr::callback_reason reason, ::lwtr::value const& value) {
                if(reason == ::lwtr::BEGIN) {
                    ++begins;
                    if(auto* phase = nonstd::get_if<std::string>(&value))
                        phases.push_back(*phase);
                } else if(reason == ::lwtr::END)
                    ended.push_back(h);
            });
        relations = ::lwtr::tx_handle::register_relation_cb(
            [this](::lwtr::tx_handle const& h, ::lwtr::tx_handle const&, ::lwtr::tx_relation_handle relation) {
                auto const& name = h.get_tx_fiber().get_tx_db()->get_relation_name(relation);
                parents += name == "PARENT_CHILD";
                predecessors += name == "PREDECESSOR_SUCCESSOR";
            });
        attributes =
            ::lwtr::tx_handle::register_record_attribute_cb([this](::lwtr::tx_handle const&, char const* name, ::lwtr::value const& value) {
                if(name && std::string(name) == "trans") {
                    auto const& fields = nonstd::get<::lwtr::object>(value);
                    REQUIRE(fields.size() == 6);
                    REQUIRE(fields[1].first == "type");
                    payload_fields.push_back(fields);
                    ++payloads;
                }
            });
    }
    ~capture() {
        ::lwtr::tx_handle::unregister_class_cb(handles);
        ::lwtr::tx_handle::unregister_relation_cb(relations);
        ::lwtr::tx_handle::unregister_record_attribute_cb(attributes);
    }
};

TEST_CASE("cxs LWTR records blocking and bidirectional nonblocking transports", "[CXS][LWTR]") {
    auto& path = factory::get<recorder_bench>().enabled;
    using link = tlm::scc::lwtr::link_pred_ext;
    for(auto cmd : {cxs::CXS_CMD::FLIT, cxs::CXS_CMD::CREDIT, cxs::CXS_CMD::CRDRTN}) {
        for(bool backward : {false, true}) {
            for(auto result : {tlm::TLM_UPDATED, tlm::TLM_COMPLETED, tlm::TLM_ACCEPTED}) {
                capture recorded;
                payload trans;
                trans.set_command(cmd);
                trans.start = 1;
                trans.end = 2;
                trans.end_error = 4;
                trans.last = true;
                path.result = result;
                phase_type phase = tlm::nw::REQUEST;
                sc_core::sc_time delay(2, sc_core::SC_NS);
                auto status =
                    backward ? path.sink->nb_transport_bw(trans, phase, delay) : path.source->nb_transport_fw(trans, phase, delay);
                REQUIRE(status == result);
                REQUIRE(delay == sc_core::sc_time(5, sc_core::SC_NS));
                if(result == tlm::TLM_ACCEPTED) {
                    REQUIRE(trans.get_extension<link>() != nullptr);
                    phase = tlm::nw::CONFIRM;
                    delay = sc_core::sc_time(7, sc_core::SC_NS);
                    // A terminal phase completes the transfer even when its receiver returns ACCEPTED.
                    if(backward)
                        path.source->nb_transport_fw(trans, phase, delay);
                    else
                        path.sink->nb_transport_bw(trans, phase, delay);
                }
                REQUIRE(trans.get_extension<link>() == nullptr);
                REQUIRE(recorded.begins == recorded.ended.size());
                REQUIRE(recorded.ended.size() == (result == tlm::TLM_ACCEPTED ? 6 : 4));
                REQUIRE(recorded.parents == 2);
                REQUIRE(recorded.predecessors >= 1);
                REQUIRE(recorded.payloads >= 4);
                auto const& fields = recorded.payload_fields.front();
                std::array<std::string, 3> commands{{"FLIT", "CREDIT", "CRDRTN"}};
                REQUIRE(nonstd::get<std::string>(fields[1].second) == commands[static_cast<unsigned>(cmd)]);
                REQUIRE(nonstd::get<uint64_t>(fields[2].second) == 1);
                REQUIRE(nonstd::get<uint64_t>(fields[3].second) == 2);
                REQUIRE(nonstd::get<uint64_t>(fields[4].second) == 4);
                REQUIRE(nonstd::get<bool>(fields[5].second));
                REQUIRE(recorded.phases.front() == "REQUEST");
                for(auto const& h : recorded.ended) {
                    if(h.get_tx_fiber().get_name().find("_timed") != std::string::npos) {
                        REQUIRE(h.get_begin_sc_time() == sc_core::sc_time_stamp() + sc_core::sc_time(2, sc_core::SC_NS));
                        REQUIRE(h.get_end_sc_time() ==
                                sc_core::sc_time_stamp() + sc_core::sc_time(result == tlm::TLM_ACCEPTED ? 10 : 5, sc_core::SC_NS));
                    }
                }
            }
        }
        capture recorded;
        payload trans;
        trans.set_command(cmd);
        sc_core::sc_time delay(2, sc_core::SC_NS);
        path.source->b_transport(trans, delay);
        REQUIRE(trans.get_extension<link>() == nullptr);
        REQUIRE(recorded.begins == 4);
        REQUIRE(recorded.ended.size() == 4);
        REQUIRE(recorded.parents == 2);
        REQUIRE(recorded.predecessors == 1);
    }
}

TEST_CASE("cxs LWTR bypasses disabled recording and debug transports", "[CXS][LWTR]") {
    auto& dut = factory::get<recorder_bench>();
    for(auto* path : {&dut.disabled, &dut.no_db}) {
        capture recorded;
        payload trans;
        trans.set_command(cxs::CXS_CMD::CRDRTN);
        sc_core::sc_time delay;
        phase_type phase = tlm::nw::REQUEST;
        path->source->b_transport(trans, delay);
        REQUIRE(path->source->nb_transport_fw(trans, phase, delay) == tlm::TLM_UPDATED);
        phase = tlm::nw::REQUEST;
        REQUIRE(path->sink->nb_transport_bw(trans, phase, delay) == tlm::TLM_UPDATED);
        REQUIRE(recorded.begins == 0);
        REQUIRE(path->fw_calls == 2);
        REQUIRE(path->bw_calls == 1);
    }
    capture recorded;
    payload trans;
    REQUIRE(dut.enabled.source->transport_dbg(trans) == 7);
    REQUIRE(recorded.begins == 0);
    REQUIRE(dut.enabled.debug_calls == 1);
}
TEST_CASE("cxs LWTR supports managed payload reuse and optional timing", "[CXS][LWTR]") {
    auto& path = factory::get<recorder_bench>().enabled;
    path.result = tlm::TLM_COMPLETED;
    for(bool timed : {false, true}) {
        path.first.recorder.enableTimedTracing.set_value(timed);
        path.second.recorder.enableTimedTracing.set_value(timed);
        for(unsigned i = 0; i < 8; ++i) {
            capture recorded;
            cxs::cxs_flit_shared_ptr trans = cxs::cxs_flit_mm::get().allocate();
            trans->set_command(cxs::CXS_CMD::FLIT);
            phase_type phase = tlm::nw::INDICATION;
            sc_core::sc_time delay;
            REQUIRE(path.source->nb_transport_fw(*trans, phase, delay) == tlm::TLM_COMPLETED);
            REQUIRE(trans->get_extension<tlm::scc::lwtr::link_pred_ext>() == nullptr);
            path.source->b_transport(*trans, delay);
            REQUIRE(trans->get_extension<tlm::scc::lwtr::link_pred_ext>() == nullptr);
            REQUIRE(recorded.begins == (timed ? 8 : 4));
            REQUIRE(recorded.ended.size() == recorded.begins);
            REQUIRE(recorded.parents == (timed ? 4 : 0));
        }
    }
}
} // namespace
