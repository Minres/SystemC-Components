/*******************************************************************************
 * Copyright 2016-2025 MINRES Technologies GmbH
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *******************************************************************************/

#ifndef TLM_NW_LWTR_TLM_RECORDER_H
#define TLM_NW_LWTR_TLM_RECORDER_H

#include <array>
#include <memory>
#include <sstream>
#include <tlm/nw/tlm_network_sockets.h>
#include <tlm/scc/lwtr/tlm2_lwtr.h>
#include <unordered_map>

namespace tlm {
namespace nw {
namespace lwtr {

/** Records network transports, their annotated timing, and links between recorders. */
template <typename TYPES>
class tlm_recorder : public virtual tlm::nw::tlm_network_fw_transport_if<TYPES>,
                     public virtual tlm::nw::tlm_network_bw_transport_if<TYPES> {
public:
    using payload_type = typename TYPES::tlm_payload_type;
    using phase_type = typename TYPES::tlm_phase_type;
    using tx_handle = ::lwtr::tx_handle;
    using link_extension = tlm::scc::lwtr::link_pred_ext;
    using extension_registry = tlm::scc::lwtr::lwtr4tlm2_extension_registry<TYPES>;

    cci::cci_param<bool> enableBlTracing;
    cci::cci_param<bool> enableNbTracing;
    cci::cci_param<bool> enableTimedTracing;

    sc_core::sc_port_b<tlm::nw::tlm_network_fw_transport_if<TYPES>>& fw_port;
    sc_core::sc_port_b<tlm::nw::tlm_network_bw_transport_if<TYPES>>& bw_port;

    tlm_recorder(sc_core::sc_port_b<tlm::nw::tlm_network_fw_transport_if<TYPES>>& fw,
                 sc_core::sc_port_b<tlm::nw::tlm_network_bw_transport_if<TYPES>>& bw, bool recording_enabled = true,
                 ::lwtr::tx_db* db = ::lwtr::tx_db::get_default_db())
    : tlm_recorder(sc_core::sc_gen_unique_name("tlm_recorder"), fw, bw, recording_enabled, db) {}

    tlm_recorder(char const* name, sc_core::sc_port_b<tlm::nw::tlm_network_fw_transport_if<TYPES>>& fw,
                 sc_core::sc_port_b<tlm::nw::tlm_network_bw_transport_if<TYPES>>& bw, bool recording_enabled = true,
                 ::lwtr::tx_db* db = ::lwtr::tx_db::get_default_db())
    : enableBlTracing(std::string(name) + ".enableBlTracing", recording_enabled, "", cci::CCI_ABSOLUTE_NAME)
    , enableNbTracing(std::string(name) + ".enableNbTracing", recording_enabled, "", cci::CCI_ABSOLUTE_NAME)
    , enableTimedTracing(std::string(name) + ".enableTimedTracing", true, "", cci::CCI_ABSOLUTE_NAME)
    , fw_port(fw)
    , bw_port(bw)
    , m_db(db)
    , basename(name) {}

    bool isRecordingBlockingTxEnabled() const { return m_db && enableBlTracing.get_value(); }
    bool isRecordingNonBlockingTxEnabled() const { return m_db && enableNbTracing.get_value(); }

    void initialize_streams() {
        if(isRecordingBlockingTxEnabled() && !b_fiber) {
            b_fiber = std::make_unique<::lwtr::tx_fiber>(basename + "_bl", "[TLM][network][b]", m_db);
            b_gen = std::make_unique<::lwtr::tx_generator<sc_core::sc_time, sc_core::sc_time>>("transport", *b_fiber, "start_delay",
                                                                                               "end_delay");
        }
        if(isRecordingBlockingTxEnabled() && enableTimedTracing.get_value() && !b_timed_fiber) {
            b_timed_fiber = std::make_unique<::lwtr::tx_fiber>(basename + "_bl_timed", "[TLM][network][b][timed]", m_db);
            b_timed_gen = std::make_unique<::lwtr::tx_generator<>>("transport", *b_timed_fiber);
        }
        if(isRecordingNonBlockingTxEnabled() && !nb_fiber) {
            nb_fiber = std::make_unique<::lwtr::tx_fiber>(basename + "_nb", "[TLM][network][nb]", m_db);
            nb_gen[FW] =
                std::make_unique<::lwtr::tx_generator<std::string, std::string>>("fw", *nb_fiber, "tlm_phase", "tlm_phase[return_path]");
            nb_gen[BW] =
                std::make_unique<::lwtr::tx_generator<std::string, std::string>>("bw", *nb_fiber, "tlm_phase", "tlm_phase[return_path]");
        }
        if(isRecordingNonBlockingTxEnabled() && enableTimedTracing.get_value() && !nb_timed_fiber) {
            nb_timed_fiber = std::make_unique<::lwtr::tx_fiber>(basename + "_nb_timed", "[TLM][network][nb][timed]", m_db);
            nb_timed_gen[FW] = std::make_unique<::lwtr::tx_generator<>>("request", *nb_timed_fiber);
            nb_timed_gen[BW] = std::make_unique<::lwtr::tx_generator<>>("response", *nb_timed_fiber);
        }
    }

    void b_transport(payload_type& trans, sc_core::sc_time& delay) override {
        if(!isRecordingBlockingTxEnabled()) {
            fw_port->b_transport(trans, delay);
            return;
        }
        initialize_streams();
        auto h = b_gen->begin_tx(delay);
        auto* ext = trans.template get_extension<link_extension>();
        auto previous = ext ? ext->txHandle : tx_handle{};
        link(trans, h);
        tx_handle timed;
        if(enableTimedTracing.get_value()) {
            timed = b_timed_gen->begin_tx_delayed(sc_core::sc_time_stamp() + delay);
            timed.add_relation("PARENT_CHILD", h);
        }
        record_extensions(h, trans, true);
        fw_port->b_transport(trans, delay);
        h.record_attribute("trans", trans);
        record_extensions(h, trans, false);
        b_gen->end_tx(h, delay);
        if(timed.is_valid()) {
            timed.record_attribute("trans", trans);
            timed.end_tx_delayed(sc_core::sc_time_stamp() + delay);
        }
        if(ext)
            ext->txHandle = previous;
        else
            unlink(trans);
    }

    tlm::tlm_sync_enum nb_transport_fw(payload_type& trans, phase_type& phase, sc_core::sc_time& delay) override {
        return nb_transport(FW, trans, phase, delay);
    }

    tlm::tlm_sync_enum nb_transport_bw(payload_type& trans, phase_type& phase, sc_core::sc_time& delay) override {
        return nb_transport(BW, trans, phase, delay);
    }

    unsigned int transport_dbg(payload_type& trans) override { return fw_port->transport_dbg(trans); }

private:
    enum direction { FW, BW };
    ::lwtr::tx_db* m_db;
    std::string const basename;
    // Generators and pending handles must be destroyed before their fibers.
    std::unique_ptr<::lwtr::tx_fiber> b_fiber, b_timed_fiber, nb_fiber, nb_timed_fiber;
    std::unique_ptr<::lwtr::tx_generator<sc_core::sc_time, sc_core::sc_time>> b_gen;
    std::unique_ptr<::lwtr::tx_generator<>> b_timed_gen;
    std::array<std::unique_ptr<::lwtr::tx_generator<std::string, std::string>>, 2> nb_gen;
    std::array<std::unique_ptr<::lwtr::tx_generator<>>, 2> nb_timed_gen;
    std::array<std::unordered_map<payload_type*, tx_handle>, 2> pending;

    static std::string phase_string(phase_type const& phase) {
        std::ostringstream os;
        os << phase;
        return os.str();
    }

    void link(payload_type& trans, tx_handle& h) {
        auto* ext = trans.template get_extension<link_extension>();
        if(ext) {
            h.add_relation("PREDECESSOR_SUCCESSOR", ext->txHandle);
            ext->txHandle = h;
        } else {
            auto owned = std::make_unique<link_extension>(h, this);
            trans.set_extension(owned.get());
            owned.release(); // The payload owns the extension until completion.
        }
    }

    void unlink(payload_type& trans) {
        auto* ext = trans.template get_extension<link_extension>();
        if(ext && ext->creator == this) {
            trans.template clear_extension<link_extension>();
            std::unique_ptr<link_extension> owned(ext);
        }
    }

    static void record_extensions(tx_handle& h, payload_type& trans, bool begin) {
        if(trans.get_extension_count())
            for(auto* ext : extension_registry::inst().get())
                if(ext) {
                    if(begin)
                        ext->recordBeginTx(h, trans);
                    else
                        ext->recordEndTx(h, trans);
                }
    }

    tlm::tlm_sync_enum nb_transport(direction dir, payload_type& trans, phase_type& phase, sc_core::sc_time& delay) {
        if(!isRecordingNonBlockingTxEnabled())
            return dir == FW ? fw_port->nb_transport_fw(trans, phase, delay) : bw_port->nb_transport_bw(trans, phase, delay);
        initialize_streams();
        auto h = nb_gen[dir]->begin_tx(phase_string(phase));
        link(trans, h);
        h.record_attribute("delay", delay);
        record_extensions(h, trans, true);
        bool const starts = phase == tlm::nw::REQUEST || phase == tlm::nw::INDICATION;
        auto const origin = starts ? dir : (dir == FW ? BW : FW);
        if(starts && enableTimedTracing.get_value()) {
            auto timed = nb_timed_gen[dir]->begin_tx_delayed(sc_core::sc_time_stamp() + delay);
            timed.record_attribute("trans", trans);
            timed.add_relation("PARENT_CHILD", h);
            pending[dir].emplace(&trans, timed);
        }
        auto status = dir == FW ? fw_port->nb_transport_fw(trans, phase, delay) : bw_port->nb_transport_bw(trans, phase, delay);
        h.record_attribute("tlm_sync", status);
        h.record_attribute("delay[return_path]", delay);
        h.record_attribute("trans", trans);
        record_extensions(h, trans, false);
        nb_gen[dir]->end_tx(h, phase_string(phase));
        if(status == tlm::TLM_COMPLETED || phase == tlm::nw::CONFIRM || phase == tlm::nw::RESPONSE) {
            auto it = pending[origin].find(&trans);
            if(it != pending[origin].end()) {
                it->second.record_attribute("trans", trans);
                it->second.end_tx_delayed(sc_core::sc_time_stamp() + delay);
                pending[origin].erase(it);
            }
            unlink(trans);
        }
        return status;
    }
};

} // namespace lwtr
} // namespace nw
} // namespace tlm

#endif /* TLM_NW_LWTR_TLM_RECORDER_H */
