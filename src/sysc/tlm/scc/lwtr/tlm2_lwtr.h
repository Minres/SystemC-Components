/*
 * Copyright 2022-2023 MINRES Technologies GmbH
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
 */

#pragma once

#include "lwtr4tlm2.h"
#include <array>
#include <cci_configuration>
#include <regex>
#include <scc/peq.h>
#include <sstream>
#include <string>
#include <sysc/kernel/sc_dynamic_processes.h>
#include <tlm/scc/lwtr/lwtr4tlm2_extension_registry.h>
#include <tlm/scc/tlm_gp_shared.h>
#include <tlm/scc/tlm_mm.h>
#include <unordered_map>
#include <util/attributes.h>
#include <utility>

/**
 * LWTR components for TLM2
 *
 * @ingroup lwtr_components
 */
namespace tlm {
namespace scc {
namespace lwtr {

using tx_db = ::lwtr::tx_db;
using tx_fiber = ::lwtr::tx_fiber;
template <typename BEGIN = ::lwtr::no_data, typename END = ::lwtr::no_data> using tx_generator = ::lwtr::tx_generator<BEGIN, END>;
using tx_handle = ::lwtr::tx_handle;
using mm = tlm::scc::tlm_mm<>;

extern bool registered;
/**
 * The relationship between transactions
 *
 * This enum represents the relationship between transactions in the LWTR
 * transaction stream.
 *
 * - PARENT_CHILD: indicates parent-child relationship.
 * - PREDECESSOR_SUCCESSOR: indicates predecessor successor relationship.
 */
enum tx_rel {
    PARENT_CHILD = 0,     /*!< indicates parent child relationship */
    PREDECESSOR_SUCCESSOR /*!< indicates predecessor successor relationship */
};
/**
 * The transaction extension for recording link relationships
 *
 * This extension records the relationship between transactions in the LWTR
 * transaction stream.
 *
 * - txHandle: the handle of the recorded transaction
 * - creator: the creator of the recorded transaction
 */
struct link_pred_ext : public tlm::tlm_extension<link_pred_ext> {
    /**
     * \brief Clone the extension
     *
     * This method creates a copy of the current extension.
     *
     * \return a pointer to the cloned extension
     */
    SCC_NODISCARD tlm_extension_base* clone() const override {
        auto* t = new link_pred_ext(this->txHandle, this->creator);
        return t;
    }
    /**
     * \brief Copy data from another extension
     */
    void copy_from(tlm_extension_base const& from) override {
        txHandle = static_cast<link_pred_ext const&>(from).txHandle;
        creator = static_cast<link_pred_ext const&>(from).creator;
    }
    /**
     * \brief Constructor
     */
    link_pred_ext(tx_handle const& handle, void const* creator)
    : txHandle(handle)
    , creator(creator) {}
    tx_handle txHandle;
    void const* creator;
};
/**
 * The transaction extension for recording non-blocking transaction information
 *
 */
struct nb_rec_entry {
    tlm::scc::tlm_gp_shared_ptr tr;
    tlm::tlm_phase const ph;
    uintptr_t const id;
    tx_handle parent;
};

/*! \brief The TLM2 transaction recorder
 *
 * This module records all TLM transaction to a LWTR transaction stream for
 * further viewing and analysis.
 * The handle of the created transaction is stored in an tlm_extension so that
 * another instance of the tlm2_lwtr
 * e.g. further down the path can link to it.
 */
template <typename TYPES = tlm::tlm_base_protocol_types>
class tlm2_lwtr : public virtual tlm::tlm_fw_transport_if<TYPES>, public virtual tlm::tlm_bw_transport_if<TYPES> {
public:
    //! \brief the attribute to selectively enable/disable recording of blocking protocol tx
    cci::cci_param<bool> enableBlTracing;

    //! \brief the attribute to selectively enable/disable recording of non-blocking protocol tx
    cci::cci_param<bool> enableNbTracing;

    //! \brief the attribute to selectively enable/disable timed recording
    cci::cci_param<bool> enableTimedTracing;

    //! \brief the attribute to selectively enable/disable DMI recording
    cci::cci_param<bool> enableDmiTracing;

    /**
     * @fn  tlm2_lwtr(bool=true, tr_db*=tr_db::get_default_db())
     * @brief The constructor of the component
     *
     * @param recording_enabled if true recording is enabled by default
     * @param tr_db is a pointer to a transaction recording database. If none is
     * provided the default one is retrieved.
     *        If this database is not initialized (e.g. by not calling
     * lwtr::set_default_db() ) recording is disabled.
     */
    tlm2_lwtr(bool recording_enabled = true, tx_db* tr_db = tx_db::get_default_db())
    : tlm2_lwtr(sc_core::sc_gen_unique_name("tlm_recorder"), recording_enabled, tr_db) {}
    /**
     * @fn  tlm_recorder(const char*, bool=true, tr_db*=tr_db::get_default_db())
     * @brief
     *
     * @param name is the SystemC module name of the recorder
     * @param recording_enabled if true recording is enabled by default
     * @param tr_db is a pointer to a transaction recording database. If none is
     * provided the default one is retrieved.
     *        If this database is not initialized (e.g. by not calling
     * lwtr::tr_db::set_default_db() ) recording is disabled.
     */
    tlm2_lwtr(const char* full_name, sc_core::sc_port_b<tlm::tlm_fw_transport_if<TYPES>>& fw,
              sc_core::sc_port_b<tlm::tlm_bw_transport_if<TYPES>>& bw, bool recording_enabled = true,
              tx_db* tr_db = tx_db::get_default_db())
    : enableBlTracing(std::string(full_name) + ".enableBlTracing", recording_enabled, "", cci::CCI_ABSOLUTE_NAME)
    , enableNbTracing(std::string(full_name) + ".enableNbTracing", recording_enabled, "", cci::CCI_ABSOLUTE_NAME)
    , enableTimedTracing(std::string(full_name) + ".enableTimedTracing", true, "", cci::CCI_ABSOLUTE_NAME)
    , enableDmiTracing(std::string(full_name) + ".enableDmiTracing", false, "", cci::CCI_ABSOLUTE_NAME)
    , full_name(full_name)
    , fw_port(fw)
    , bw_port(bw)
    , nb_timed_peq()
    , m_db(tr_db) {
        initialize_streams();
    }

    ~tlm2_lwtr() override {
        nbtx_req_handle_map.clear();
        nbtx_last_req_handle_map.clear();
        delete b_stream_handle;
        for(auto* p : b_tr_handle)
            delete p; // NOLINT
        delete b_stream_handle_timed;
        for(auto* p : b_tr_timed_handle)
            delete p; // NOLINT
        delete nb_stream_handle;
        for(auto* p : nb_tr_handle)
            delete p; // NOLINT
        delete nb_stream_handle_timed;
        for(auto* p : nb_tr_timed_handle)
            delete p; // NOLINT
        delete dmi_stream_handle;
        delete dmi_tr_get_handle;
        delete dmi_tr_invalidate_handle;
    }

    // TLM-2.0 interface methods for initiator and target sockets, surrounded with
    // Tx Recording
    /*! \brief The non-blocking forward transport function
     *
     * This type of transaction is forwarded and recorded to a transaction stream
     * named "nb_fw" with current timestamps.
     * \param trans is the generic payload of the transaction
     * \param phase is the current phase of the transaction
     * \param delay is the annotated delay
     * \return the sync state of the transaction
     */
    tlm::tlm_sync_enum nb_transport_fw(typename TYPES::tlm_payload_type& trans, typename TYPES::tlm_phase_type& phase,
                                       sc_core::sc_time& delay) override;

    /*! \brief The non-blocking backward transport function
     *
     * This type of transaction is forwarded and recorded to a transaction stream
     * named "nb_bw" with current timestamps.
     * \param trans is the generic payload of the transaction
     * \param phase is the current phase of the transaction
     * \param delay is the annotated delay
     * \return the sync state of the transaction
     */
    tlm::tlm_sync_enum nb_transport_bw(typename TYPES::tlm_payload_type& trans, typename TYPES::tlm_phase_type& phase,
                                       sc_core::sc_time& delay) override;

    /*! \brief The blocking transport function
     *
     * This type of transaction is forwarded and recorded to a transaction stream
     * named "b_tx" with current timestamps. Additionally a "b_tx_timed"
     * is been created recording the transactions at their annotated delay
     * \param trans is the generic payload of the transaction
     * \param delay is the annotated delay
     */
    void b_transport(typename TYPES::tlm_payload_type& trans, sc_core::sc_time& delay) override;
    /*! \brief The direct memory interface forward function
     *
     * This type of transaction is just forwarded and not recorded.
     * \param trans is the generic payload of the transaction
     * \param dmi_data is the structure holding the dmi information
     * \return if the dmi structure is valid
     */
    bool get_direct_mem_ptr(typename TYPES::tlm_payload_type& trans, tlm::tlm_dmi& dmi_data) override;
    /*! \brief The direct memory interface backward function
     *
     * This type of transaction is just forwarded and not recorded.
     * \param start_addr is the start address of the memory area being invalid
     * \param end_addr is the end address of the memory area being invalid
     */
    void invalidate_direct_mem_ptr(sc_dt::uint64 start_addr, sc_dt::uint64 end_addr) override;
    /*! \brief The debug transportfunction
     *
     * This type of transaction is just forwarded and not recorded.
     * \param trans is the generic payload of the transaction
     * \return the sync state of the transaction
     */
    unsigned int transport_dbg(typename TYPES::tlm_payload_type& trans) override;
    /*! \brief get the current state of transaction recording
     *
     * \return if true transaction recording is enabled otherwise transaction
     * recording is bypassed
     */
    inline bool isRecordingBlockingTxEnabled() const { return m_db && enableBlTracing.get_value(); }
    /*! \brief get the current state of transaction recording
     *
     * \return if true transaction recording is enabled otherwise transaction
     * recording is bypassed
     */
    inline bool isRecordingNonBlockingTxEnabled() const { return m_db && enableNbTracing.get_value(); }

protected:
    //! \brief the port where fw accesses are forwarded to
    sc_core::sc_port_b<tlm::tlm_fw_transport_if<TYPES>>& fw_port;
    //! \brief the port where bw accesses are forwarded to
    sc_core::sc_port_b<tlm::tlm_bw_transport_if<TYPES>>& bw_port;

private:
    std::string const full_name;
    //! event queue to hold time points of non-blocking transactions
    ::scc::peq<nb_rec_entry> nb_timed_peq;
    void record_nb_tx(typename TYPES::tlm_payload_type& trans, const typename TYPES::tlm_phase_type& phase, sc_core::sc_time delay,
                      lwtr::tx_handle parent);

    //! transaction recording database
    tx_db* m_db{nullptr};
    //! the relationship name handles
    ::lwtr::tx_relation_handle pred_succ_hndl{0}, par_chld_hndl{0};
    //! blocking transaction recording stream handle
    tx_fiber* b_stream_handle{nullptr};
    //! transaction generator handle for blocking transactions
    std::array<tx_generator<sc_core::sc_time, sc_core::sc_time>*, 3> b_tr_handle{{nullptr, nullptr, nullptr}};
    //! timed blocking transaction recording stream handle
    tx_fiber* b_stream_handle_timed{nullptr};
    //! transaction generator handle for blocking transactions with annotated
    //! delays
    std::array<tx_generator<>*, 3> b_tr_timed_handle{{nullptr, nullptr, nullptr}};

    enum dir { FW, BW, REQ = FW, RESP = BW };
    //! non-blocking transaction recording stream handle
    tx_fiber* nb_stream_handle{nullptr};
    //! non-blocking transaction recording stream handle with timing
    tx_fiber* nb_stream_handle_timed{nullptr};
    //! transaction generator handle for non-blocking transactions
    std::array<tx_generator<std::string, std::string>*, 2> nb_tr_handle{{nullptr, nullptr}};
    //! transaction generator handle for non-blocking transactions with annotated delays
    std::array<tx_generator<>*, 2> nb_tr_timed_handle{{nullptr, nullptr}};
    std::unordered_map<uint64_t, tx_handle> nbtx_req_handle_map;
    std::unordered_map<uint64_t, tx_handle> nbtx_last_req_handle_map;
    std::unordered_map<uint64_t, tx_handle> nbtx_resp_handle_map;
    std::unordered_map<uint64_t, tx_handle> nbtx_last_resp_handle_map;
    //! dmi transaction recording stream handle
    tx_fiber* dmi_stream_handle{nullptr};
    //! transaction generator handle for DMI transactions
    tx_generator<>* dmi_tr_get_handle{nullptr};
    tx_generator<sc_dt::uint64, sc_dt::uint64>* dmi_tr_invalidate_handle{nullptr};

protected:
    void initialize_streams() {
        if(m_db) {
            pred_succ_hndl = m_db->create_relation("PREDECESSOR_SUCCESSOR");
            par_chld_hndl = m_db->create_relation("PARENT_CHILD");
        }
        if(isRecordingBlockingTxEnabled() && !b_stream_handle) {
            b_stream_handle = new tx_fiber((full_name + "_bl").c_str(), "[TLM][base-protocol][b]", m_db);
            b_tr_handle[tlm::TLM_READ_COMMAND] =
                new tx_generator<sc_core::sc_time, sc_core::sc_time>("read", *b_stream_handle, "start_delay", "end_delay");
            b_tr_handle[tlm::TLM_WRITE_COMMAND] =
                new tx_generator<sc_core::sc_time, sc_core::sc_time>("write", *b_stream_handle, "start_delay", "end_delay");
            b_tr_handle[tlm::TLM_IGNORE_COMMAND] =
                new tx_generator<sc_core::sc_time, sc_core::sc_time>("ignore", *b_stream_handle, "start_delay", "end_delay");
            if(enableTimedTracing.get_value()) {
                b_stream_handle_timed = new tx_fiber((full_name + "_bl_timed").c_str(), "[TLM][base-protocol][b][timed]", m_db);
                b_tr_timed_handle[tlm::TLM_READ_COMMAND] = new tx_generator<>("read", *b_stream_handle_timed);
                b_tr_timed_handle[tlm::TLM_WRITE_COMMAND] = new tx_generator<>("write", *b_stream_handle_timed);
                b_tr_timed_handle[tlm::TLM_IGNORE_COMMAND] = new tx_generator<>("ignore", *b_stream_handle_timed);
            }
        }
        if(isRecordingNonBlockingTxEnabled() && !nb_stream_handle) {
            nb_stream_handle = new tx_fiber((full_name + "_nb").c_str(), "[TLM][base-protocol][nb]", m_db);
            nb_tr_handle[FW] = new tx_generator<std::string, std::string>("fw", *nb_stream_handle, "tlm_phase", "tlm_phase[return_path]");
            nb_tr_handle[BW] = new tx_generator<std::string, std::string>("bw", *nb_stream_handle, "tlm_phase", "tlm_phase[return_path]");
            if(enableTimedTracing.get_value()) {
                nb_stream_handle_timed = new tx_fiber((full_name + "_nb_timed").c_str(), "[TLM][base-protocol][nb][timed]", m_db);
                nb_tr_timed_handle[FW] = new tx_generator<>("request", *nb_stream_handle_timed);
                nb_tr_timed_handle[BW] = new tx_generator<>("response", *nb_stream_handle_timed);
            }
        }
        if(m_db && enableDmiTracing.get_value() && !dmi_stream_handle) {
            dmi_stream_handle = new tx_fiber((full_name + "_dmi").c_str(), "[TLM][base-protocol][dmi]", m_db);
            dmi_tr_get_handle = new tx_generator<>("get", *dmi_stream_handle);
            dmi_tr_invalidate_handle =
                new tx_generator<sc_dt::uint64, sc_dt::uint64>("invalidate", *dmi_stream_handle, "start_addr", "end_addr");
        }
    }

private:
    inline std::string phase2string(const tlm::tlm_phase& p) {
        std::stringstream ss;
        ss << p;
        return ss.str();
    }
};

namespace impl {
template <unsigned BUSWIDTH, typename TYPES, int N, sc_core::sc_port_policy POL> struct tlm2_lwtr_sockets {
    tlm::tlm_target_socket<BUSWIDTH, TYPES, N, POL> ts{"ts"};
    tlm::tlm_initiator_socket<BUSWIDTH, TYPES, N, POL> is{"is"};
};
} // namespace impl

template <unsigned BUSWIDTH = 32, typename TYPES = tlm::tlm_base_protocol_types, int N = 1,
          sc_core::sc_port_policy POL = sc_core::SC_ONE_OR_MORE_BOUND>
class tlm2_lwtr_recorder : public sc_core::sc_module, public impl::tlm2_lwtr_sockets<BUSWIDTH, TYPES, N, POL>, public tlm2_lwtr<TYPES> {
    using sockets_type = impl::tlm2_lwtr_sockets<BUSWIDTH, TYPES, N, POL>;

public:
    using sockets_type::is;
    using sockets_type::ts;

    tlm2_lwtr_recorder(sc_core::sc_module_name nm, bool recording_enabled = true, tx_db* tr_db = tx_db::get_default_db())
    : sc_core::sc_module(nm)
    , sockets_type()
    , tlm2_lwtr<TYPES>(name(), is.get_base_port(), ts.get_base_port(), recording_enabled, tr_db) {
        is(*this);
        ts(*this);
    }
};

template <typename TYPES = tlm::tlm_base_protocol_types> class tlm2_lwtr_obj : public sc_core::sc_object, public tlm2_lwtr<TYPES> {
public:
    tlm2_lwtr_obj(const char* nm, sc_core::sc_port_b<tlm::tlm_fw_transport_if<TYPES>>& fw,
                  sc_core::sc_port_b<tlm::tlm_bw_transport_if<TYPES>>& bw, bool recording_enabled = true,
                  tx_db* tr_db = tx_db::get_default_db())
    : sc_core::sc_object(nm)
    , tlm2_lwtr<TYPES>(name(), fw, bw, recording_enabled, tr_db) {}
};

////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////
// implementations of functions
////////////////////////////////////////////////////////////////////////////////////////////////////////////////////////

template <typename TYPES> void tlm2_lwtr<TYPES>::b_transport(typename TYPES::tlm_payload_type& trans, sc_core::sc_time& delay) {
    if(!isRecordingBlockingTxEnabled()) {
        fw_port->b_transport(trans, delay);
        return;
    }
    // Get a handle for the new transaction
    tx_handle h = b_tr_handle[trans.get_command()]->begin_tx(delay);
    tx_handle htim;
    /*************************************************************************
     * do the timed notification
     *************************************************************************/
    if(b_stream_handle_timed)
        htim = b_tr_timed_handle[trans.get_command()]->begin_tx_delayed(sc_core::sc_time_stamp() + delay, par_chld_hndl, h);

    if(registered)
        for(auto& extension_recording : lwtr4tlm2_extension_registry<TYPES>::inst().get())
            if(extension_recording) {
                extension_recording->recordBeginTx(h, trans);
                if(htim.is_valid())
                    extension_recording->recordBeginTx(htim, trans);
            }
    link_pred_ext* pre_ext = nullptr;

    trans.get_extension(pre_ext);
    if(pre_ext == nullptr) { // we are the first recording this transaction
        pre_ext = new link_pred_ext(h, this);
        if(trans.has_mm())
            trans.set_auto_extension(pre_ext);
        else
            trans.set_extension(pre_ext);
    } else {
        h.add_relation(pred_succ_hndl, pre_ext->txHandle);
    }
    tx_handle pre_tx{pre_ext->txHandle};
    pre_ext->txHandle = h;
    fw_port->b_transport(trans, delay);
    trans.get_extension(pre_ext);
    if(pre_ext->creator == this) {
        // clean-up the extension if this is the original creator
        trans.set_extension(static_cast<link_pred_ext*>(nullptr));
        if(!trans.has_mm()) {
            delete pre_ext;
        }
    } else {
        pre_ext->txHandle = pre_tx;
    }
    h.record_attribute("trans", trans);
    if(registered)
        for(auto& extension_recording : lwtr4tlm2_extension_registry<TYPES>::inst().get())
            if(extension_recording) {
                extension_recording->recordEndTx(h, trans);
                if(htim.is_active())
                    extension_recording->recordEndTx(htim, trans);
            }
    // End the transaction
    h.end_tx(delay);
    // and now the stuff for the timed tx
    if(htim.is_valid()) {
        htim.record_attribute("trans", trans);
        htim.end_tx_delayed(sc_core::sc_time_stamp() + delay);
    }
}

template <typename TYPES>
tlm::tlm_sync_enum tlm2_lwtr<TYPES>::nb_transport_fw(typename TYPES::tlm_payload_type& trans, typename TYPES::tlm_phase_type& phase,
                                                     sc_core::sc_time& delay) {
    if(!isRecordingNonBlockingTxEnabled())
        return fw_port->nb_transport_fw(trans, phase, delay);
    /*************************************************************************
     * prepare recording
     *************************************************************************/
    // Get a handle for the new transaction
    tx_handle h = nb_tr_handle[FW]->begin_tx(phase2string(phase));
    link_pred_ext* pre_ext = nullptr;
    trans.get_extension(pre_ext);
    if(pre_ext == nullptr) { // we are the first recording this transaction
        pre_ext = new link_pred_ext(h, this);
        if(trans.has_mm())
            trans.set_auto_extension(pre_ext);
        else
            trans.set_extension(pre_ext);
    } else {
        // link handle if we have a predecessor
        h.add_relation(pred_succ_hndl, pre_ext->txHandle);
    }
    // update the extension
    pre_ext->txHandle = h;
    h.record_attribute("delay", delay);
    if(registered)
        for(auto& extension_recording : lwtr4tlm2_extension_registry<TYPES>::inst().get())
            if(extension_recording)
                extension_recording->recordBeginTx(h, trans);
    /*************************************************************************
     * do the timed notification
     *************************************************************************/
    if(nb_stream_handle_timed) {
        record_nb_tx(trans, phase, delay, h);
    }
    /*************************************************************************
     * do the access
     *************************************************************************/
    tlm::tlm_sync_enum status = fw_port->nb_transport_fw(trans, phase, delay);
    /*************************************************************************
     * handle recording
     *************************************************************************/
    h.record_attribute("tlm_sync", status);
    h.record_attribute("delay[return_path]", delay);
    h.record_attribute("trans", trans);
    if(registered)
        for(auto& extension_recording : lwtr4tlm2_extension_registry<TYPES>::inst().get())
            if(extension_recording)
                extension_recording->recordEndTx(h, trans);
    // get the extension and free the memory if it was mine
    if(status == tlm::TLM_COMPLETED || (status == tlm::TLM_ACCEPTED && phase == tlm::END_RESP)) {
        trans.get_extension(pre_ext);
        if(pre_ext && pre_ext->creator == this) {
            trans.set_extension(static_cast<link_pred_ext*>(nullptr));
            if(!trans.has_mm()) {
                delete pre_ext;
            }
        }
        /*************************************************************************
         * do the timed notification if req. finished here
         *************************************************************************/
        if(nb_stream_handle_timed) {
            record_nb_tx(trans, phase, delay, h);
        }
    } else if(nb_stream_handle_timed && status == tlm::TLM_UPDATED) {
        record_nb_tx(trans, phase, delay, h);
    }
    // End the transaction
    nb_tr_handle[FW]->end_tx(h, phase2string(phase));
    return status;
}

template <typename TYPES>
tlm::tlm_sync_enum tlm2_lwtr<TYPES>::nb_transport_bw(typename TYPES::tlm_payload_type& trans, typename TYPES::tlm_phase_type& phase,
                                                     sc_core::sc_time& delay) {
    if(!isRecordingNonBlockingTxEnabled())
        return bw_port->nb_transport_bw(trans, phase, delay);
    /*************************************************************************
     * prepare recording
     *************************************************************************/
    link_pred_ext* pre_ext = nullptr;
    trans.get_extension(pre_ext);
    // Get a handle for the new transaction
    tx_handle h = nb_tr_handle[BW]->begin_tx(phase2string(phase));
    // link handle if we have a predecessor and that's not ourself
    if(pre_ext) {
        h.add_relation(pred_succ_hndl, pre_ext->txHandle);
        // and set the extension handle to this transaction
        pre_ext->txHandle = h;
    }
    // and set the extension handle to this transaction
    h.record_attribute("delay", delay);
    for(auto& extension_recording : lwtr4tlm2_extension_registry<TYPES>::inst().get())
        if(extension_recording)
            extension_recording->recordBeginTx(h, trans);
    /*************************************************************************
     * do the timed notification
     *************************************************************************/
    if(nb_stream_handle_timed) {
        record_nb_tx(trans, phase, delay, h);
    }
    /*************************************************************************
     * do the access
     *************************************************************************/
    tlm::tlm_sync_enum status = bw_port->nb_transport_bw(trans, phase, delay);
    /*************************************************************************
     * handle recording
     *************************************************************************/
    h.record_attribute("tlm_sync", status);
    h.record_attribute("delay[return_path]", delay);
    h.record_attribute("trans", trans);
    if(registered)
        for(auto& extension_recording : lwtr4tlm2_extension_registry<TYPES>::inst().get())
            if(extension_recording)
                extension_recording->recordEndTx(h, trans);
    // get the extension and free the memory if it was mine
    if(status == tlm::TLM_COMPLETED || (status == tlm::TLM_UPDATED && phase == tlm::END_RESP)) {
        // the transaction is finished
        if(pre_ext && pre_ext->creator == this) {
            // clean-up the extension if this is the original creator
            trans.set_extension(static_cast<link_pred_ext*>(nullptr));
            if(!trans.has_mm()) {
                delete pre_ext;
            }
        }
        /*************************************************************************
         * do the timed notification if req. finished here
         *************************************************************************/
        if(nb_stream_handle_timed) {
            record_nb_tx(trans, phase, delay, h);
        }
    } else if(nb_stream_handle_timed && status == tlm::TLM_UPDATED) {
        record_nb_tx(trans, phase, delay, h);
    }
    // End the transaction
    nb_tr_handle[BW]->end_tx(h, phase2string(phase));
    return status;
}
template <typename TYPES>
void tlm2_lwtr<TYPES>::record_nb_tx(typename TYPES::tlm_payload_type& trans, const typename TYPES::tlm_phase_type& phase,
                                    sc_core::sc_time delay, lwtr::tx_handle parent) {
    lwtr::tx_handle h;
    // Now process outstanding recordings
    auto t = sc_core::sc_time_stamp() + delay;
    auto id = reinterpret_cast<uintptr_t>(&trans);
    if(phase == tlm::BEGIN_REQ) {
        h = nb_tr_timed_handle[REQ]->begin_tx_delayed(t, par_chld_hndl, parent);
        h.record_attribute("trans", trans);
        nbtx_req_handle_map[id] = h;
    } else if(phase == tlm::END_REQ) {
        auto it = nbtx_req_handle_map.find(id);
        if(it != nbtx_req_handle_map.end()) {
            h = it->second;
            nbtx_req_handle_map.erase(it);
            h.record_attribute("trans", trans);
            h.end_tx_delayed(t);
            nbtx_last_req_handle_map[id] = h;
        }
    } else if(phase == tlm::BEGIN_RESP) {
        auto it = nbtx_req_handle_map.find(id);
        if(it != nbtx_req_handle_map.end()) {
            h = it->second;
            nbtx_req_handle_map.erase(it);
            h.end_tx_delayed(t);
            nbtx_last_req_handle_map[id] = h;
        }
        h = nb_tr_timed_handle[RESP]->begin_tx_delayed(t, par_chld_hndl, parent);
        h.record_attribute("trans", trans);
        nbtx_resp_handle_map[id] = h;
        it = nbtx_last_req_handle_map.find(id);
        if(it != nbtx_last_req_handle_map.end()) {
            auto& pred = it->second;
            h.add_relation(pred_succ_hndl, pred);
            nbtx_last_req_handle_map.erase(it);
        } else {
            it = nbtx_last_resp_handle_map.find(id);
            if(it != nbtx_last_resp_handle_map.end()) {
                auto& pred = it->second;
                h.add_relation(pred_succ_hndl, pred);
                nbtx_last_resp_handle_map.erase(it);
            }
        }
    } else if(phase == tlm::END_RESP) {
        auto it = nbtx_resp_handle_map.find(id);
        if(it != nbtx_resp_handle_map.end()) {
            h = it->second;
            nbtx_resp_handle_map.erase(it);
            h.end_tx_delayed(t);
        }
    } else
        sc_assert(!"phase not supported!");
    return;
}

template <typename TYPES> bool tlm2_lwtr<TYPES>::get_direct_mem_ptr(typename TYPES::tlm_payload_type& trans, tlm::tlm_dmi& dmi_data) {
    if(!(m_db && enableDmiTracing.get_value()))
        return fw_port->get_direct_mem_ptr(trans, dmi_data);
    tx_handle h = dmi_tr_get_handle->begin_tx();
    bool status = fw_port->get_direct_mem_ptr(trans, dmi_data);
    h.record_attribute("trans", trans);
    h.record_attribute("dmi_data", dmi_data);
    h.end_tx();
    return status;
}
/*! \brief The direct memory interface backward function
 *
 * This type of transaction is just forwarded and not recorded.
 * \param start_addr is the start address of the memory area being invalid
 * \param end_addr is the end address of the memory area being invalid
 */
template <typename TYPES> void tlm2_lwtr<TYPES>::invalidate_direct_mem_ptr(sc_dt::uint64 start_addr, sc_dt::uint64 end_addr) {
    if(!(m_db && enableDmiTracing.get_value())) {
        bw_port->invalidate_direct_mem_ptr(start_addr, end_addr);
        return;
    }
    tx_handle h = dmi_tr_invalidate_handle->begin_tx(start_addr);
    bw_port->invalidate_direct_mem_ptr(start_addr, end_addr);
    dmi_tr_invalidate_handle->end_tx(h, end_addr);
    return;
}
/*! \brief The debug transportfunction
 *
 * This type of transaction is just forwarded and not recorded.
 * \param trans is the generic payload of the transaction
 * \return the sync state of the transaction
 */
template <typename TYPES> unsigned int tlm2_lwtr<TYPES>::transport_dbg(typename TYPES::tlm_payload_type& trans) {
    return fw_port->transport_dbg(trans);
}
} // namespace lwtr
} // namespace scc
} // namespace tlm
