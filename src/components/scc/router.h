/*******************************************************************************
 * Copyright 2016, 2018 MINRES Technologies GmbH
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

#ifndef _SYSC_ROUTER_H_
#define _SYSC_ROUTER_H_

#include "at_router/nb_router.h"
#include "router_types.h"
#include "scc/at_router/types.h"
#include "scc/signal_opt_ports.h"
#include <limits>
#include <memory>
#include <scc/report.h>
#include <scc/utilities.h>
#include <sysc/kernel/sc_spawn_options.h>
#include <sysc/utils/sc_vector.h>
#include <tlm/scc/initiator_mixin.h>
#include <tlm/scc/lwtr/tlm_rec_target_socket.h>
#include <tlm/scc/memory_map_collector.h>
#include <tlm/scc/scv/tlm_rec_target_socket.h>
#include <tlm/scc/target_mixin.h>
#include <tlm>
#include <unordered_map>

namespace scc {
/**
 * @class router
 * @brief a TLM2.0 router for loosly-timed (LT) models
 *
 * It may use the recording target sockets to autmaticall trace all incoming transactions
 *
 * @tparam BUSWIDTH the width of the bus
 */
template <unsigned BUSWIDTH = LT, typename TARGET_SOCKET_TYPE = tlm::tlm_target_socket<BUSWIDTH>> struct router : sc_core::sc_module {
    using intor_sckt = tlm::scc::initiator_mixin<tlm::tlm_initiator_socket<BUSWIDTH>>;
    using target_sckt = tlm::scc::target_mixin<TARGET_SOCKET_TYPE>;
    //! the optional clock input
    scc::sc_in_opt<sc_core::sc_time> clk_i{"clk_i"};
    //! \brief the array of target sockets
    sc_core::sc_vector<target_sckt> target;
    //! \brief  the array of initiator sockets
    sc_core::sc_vector<intor_sckt> initiator;
    /**
     * @fn  router(const sc_core::sc_module_name&, unsigned=1, unsigned=1)
     * @brief constructs a router
     *
     * @param nm the component name
     * @param slave_cnt number of slaves to be connected
     * @param master_cnt number of masters to be connected
     * @param check_overlap_on_add_target if true this enables validation of overlaps when adding or setting the target range.
     */
    router(const sc_core::sc_module_name& nm, size_t slave_cnt = 1, size_t master_cnt = 1, bool check_overlap_on_add_target = false);

    ~router() = default;
    /**
     * @fn void bind_target(TYPE&, size_t, uint64_t, uint64_t, bool=true)
     * @brief bind the initiator socket of the router to some target giving a base and size
     *
     * @tparam TYPE the socket type to bind
     * @param socket the target socket to bind
     * @param idx number of the target
     * @param base base address of the target
     * @param size size of the address range occupied by the target
     * @param remap if true address will be rewritten in accesses to be 0-based at the target
     */
    template <typename TYPE> void bind_target(TYPE& socket, size_t idx, uint64_t base, uint64_t size, bool remap = true) {
        set_target_range(idx, base, size, remap);
        initiator[idx].bind(socket);
    }
    /**
     * @fn void bind_target(TYPE&, size_t, std::string)
     * @brief bind the initiator socket of the router to some target and name it
     *
     * @tparam TYPE the socket type to bind
     * @param socket the target socket to bind
     * @param idx number of the target
     * @param name of the binding
     */
    template <typename TYPE> void bind_target(TYPE& socket, size_t idx, std::string name) {
        set_target_name(idx, name);
        initiator[idx].bind(socket);
    }
    /**
     * @fn void set_initiator_base(size_t, uint64_t)
     * @brief define a base address of a socket
     *
     * This will be added to the address of each access coming thru this socket
     *
     * @param idx
     * @param base
     */
    void set_initiator_base(size_t idx, uint64_t base) { ibases[idx] = base; }
    /**
     * @fn void set_default_target(size_t)
     * @brief define the default target socket
     *
     * If no target address range is hit the access is routed to this socket.
     * If this is not defined a address error response is generated
     *
     * @param idx the default target
     */
    void set_default_target(size_t idx) { default_idx = idx; }
    /**
     * @fn void set_target_name(size_t, std::string)
     * @brief establish a mapping between socket name and socket index
     *
     * @param idx the index of the socket
     * @param name the name of the connection
     */
    void set_target_name(size_t idx, std::string name) { target_name_lut.insert(std::make_pair(name, idx)); }
    /**
     * @fn void add_target_range(std::string, uint64_t, uint64_t, bool=true)
     * @brief establish a mapping between a named socket and a target address range
     *
     * @param name
     * @param base base address of the target
     * @param size size of the address range occupied by the target
     * @param remap if true address will be rewritten in accesses to be 0-based at the target
     */
    void add_target_range(std::string name, uint64_t base, uint64_t size, bool remap = true);
    /**
     * @fn void set_target_range(size_t, uint64_t, uint64_t, bool=true)
     * @brief establish a mapping between a socket and a target address range
     *
     * @param idx
     * @param base base address of the target
     * @param size size of the address range occupied by the target
     * @param remap if true address will be rewritten in accesses to be 0-based at the target
     */
    void set_target_range(size_t idx, uint64_t base, uint64_t size, bool remap = true);
    /**
     * @fn void set_warn_on_address_error(bool)
     * @brief enable warning message on address not found error
     *
     * @param enable if true enable warning message
     */
    void set_warn_on_address_error(bool enable) { warn_on_address_error = enable; }
    /**
     * @fn void b_transport(int, tlm::tlm_generic_payload&, sc_core::sc_time&)
     * @brief tagged blocking transport method
     *
     * @param i the tag
     * @param trans the incoming transaction
     * @param delay the annotated delay
     */
    void b_transport(int i, tlm::tlm_generic_payload& trans, sc_core::sc_time& delay);
    /**
     * @fn bool get_direct_mem_ptr(int, tlm::tlm_generic_payload&, tlm::tlm_dmi&)
     * @brief tagged forward DMI method
     *
     * @param i the tag
     * @param trans the incoming transaction
     * @param dmi_data
     * @return
     */
    bool get_direct_mem_ptr(int i, tlm::tlm_generic_payload& trans, tlm::tlm_dmi& dmi_data);
    /**
     * @fn unsigned transport_dbg(int, tlm::tlm_generic_payload&)
     * @brief tagged debug transaction method
     *
     * @param i the tag
     * @param trans the incoming transaction
     */
    unsigned transport_dbg(int i, tlm::tlm_generic_payload& trans);
    /**
     * @fn void invalidate_direct_mem_ptr(int, ::sc_dt::uint64, ::sc_dt::uint64)
     * @brief tagged backward DMI method
     *
     * @param id the tag
     * @param start_range address range start address
     * @param end_range address range end address
     */
    void invalidate_direct_mem_ptr(int id, ::sc_dt::uint64 start_range, ::sc_dt::uint64 end_range);

    /**
     * @fn void before_end_of_elaboration()
     * @brief tagged end of construction callback.
     */
    void before_end_of_elaboration() override;

    /**
     * @fn void end_of_elaboration()
     * @brief tagged end of elaboration callback.
     */
    void end_of_elaboration() override;

    util::range_lut<unsigned> const& get_address_decoder() { return addr_decoder; }

    void set_at_architecture(at_router::creator_fct<> creator) { this->creator = creator; }

protected:
    util::range_lut<unsigned> addr_decoder;
    std::vector<uint64_t> ibases;
    std::vector<range_entry> tranges;
    std::vector<sc_core::sc_mutex> mutexes;
    std::unordered_map<std::string, size_t> target_name_lut;
    size_t default_idx = std::numeric_limits<size_t>::max();
    bool check_overlap_on_add_target;
    bool warn_on_address_error{false};
    at_router::creator_fct<> creator;
    std::deque<std::unique_ptr<at_router::bw_if<tlm::tlm_base_protocol_types>>> t_port_bw_adapt;
    std::deque<std::unique_ptr<at_router::i_port_fw_adapter<tlm::tlm_base_protocol_types>>> i_port_bw_adapt;
    std::unique_ptr<at_router::nb_router<>> rt;
};

template <unsigned BUSWIDTH = LT> using router_lwtr = scc::router<BUSWIDTH, tlm::scc::lwtr::tlm_rec_target_socket<BUSWIDTH>>;
template <unsigned BUSWIDTH = LT> using router_scv = scc::router<BUSWIDTH, tlm::scc::scv::tlm_rec_target_socket<BUSWIDTH>>;

template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE>
router<BUSWIDTH, TARGET_SOCKET_TYPE>::router(const sc_core::sc_module_name& nm, size_t slave_cnt, size_t master_cnt,
                                             bool check_overlap_on_add_target)
: sc_module(nm)
, target("target", master_cnt)
, initiator("intor", slave_cnt)
, ibases(master_cnt)
, tranges(slave_cnt)
, mutexes(slave_cnt)
, addr_decoder(std::numeric_limits<unsigned>::max())
, check_overlap_on_add_target(check_overlap_on_add_target) {
    for(size_t i = 0; i < target.size(); ++i) {
        target[i].register_b_transport(
            [this, i](tlm::tlm_generic_payload& trans, sc_core::sc_time& delay) -> void { this->b_transport(i, trans, delay); });
        target[i].register_get_direct_mem_ptr([this, i](tlm::tlm_generic_payload& trans, tlm::tlm_dmi& dmi_data) -> bool {
            return this->get_direct_mem_ptr(i, trans, dmi_data);
        });
        target[i].register_transport_dbg([this, i](tlm::tlm_generic_payload& trans) -> unsigned { return this->transport_dbg(i, trans); });
        ibases[i] = 0ULL;
    }
    for(size_t i = 0; i < initiator.size(); ++i) {
        initiator[i].register_invalidate_direct_mem_ptr([this, i](::sc_dt::uint64 start_range, ::sc_dt::uint64 end_range) -> void {
            this->invalidate_direct_mem_ptr(i, start_range, end_range);
        });
        tranges[i].base = 0ULL;
        tranges[i].size = 0ULL;
        tranges[i].remap = false;
    }
}

template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE>
void router<BUSWIDTH, TARGET_SOCKET_TYPE>::set_target_range(size_t idx, uint64_t base, uint64_t size, bool remap) {
    tranges[idx].base = base;
    tranges[idx].size = size;
    tranges[idx].remap = remap;
    addr_decoder.addEntry(idx, base, size);
    if(check_overlap_on_add_target)
        addr_decoder.validate();
}

template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE>
void router<BUSWIDTH, TARGET_SOCKET_TYPE>::add_target_range(std::string name, uint64_t base, uint64_t size, bool remap) {
    auto it = target_name_lut.find(name);
#ifndef NDEBUG
#if (SYSTEMC_VERSION >= 20171012)
    if(it == target_name_lut.end()) {
        std::stringstream ss;
        ss << "No target index entry for '" << name << "' found ";
        ::sc_core::sc_assertion_failed(ss.str().c_str(), __FILE__, __LINE__);
    }
#else
    sc_assert(it != target_name_lut.end());
#endif
#endif
    auto idx = it->second;
    tranges[idx].base = base;
    tranges[idx].size = size;
    tranges[idx].remap = remap;
    addr_decoder.addEntry(idx, base, size);
    if(check_overlap_on_add_target)
        addr_decoder.validate();
}

template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE>
void router<BUSWIDTH, TARGET_SOCKET_TYPE>::b_transport(int i, tlm::tlm_generic_payload& trans, sc_core::sc_time& delay) {
    ::sc_dt::uint64 address = trans.get_address();
    if(ibases[i]) {
        address += ibases[i];
        trans.set_address(address);
    }
    size_t idx = addr_decoder.getEntry(address);
    if(idx == addr_decoder.null_entry) {
        if(default_idx == std::numeric_limits<size_t>::max()) {
            if(warn_on_address_error) {
                SCCWARN(SCMOD) << "target address=0x" << std::hex << address << " not found for "
                               << (trans.get_command() == tlm::TLM_READ_COMMAND ? "read" : "write") << " transaction.";
            }
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return;
        }
        idx = default_idx;
    } else {
        // Modify address within transaction
        trans.set_address(address - (tranges[idx].remap ? tranges[idx].base : 0));
    }
    // Forward transaction to appropriate target
    mutexes[idx].lock();
    initiator[idx]->b_transport(trans, delay);
    mutexes[idx].unlock();
}
template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE>
bool router<BUSWIDTH, TARGET_SOCKET_TYPE>::get_direct_mem_ptr(int i, tlm::tlm_generic_payload& trans, tlm::tlm_dmi& dmi_data) {
    ::sc_dt::uint64 address = trans.get_address();
    if(ibases[i]) {
        address += ibases[i];
        trans.set_address(address);
    }
    size_t idx = addr_decoder.getEntry(address);
    const bool mapped = idx != addr_decoder.null_entry;
    if(!mapped) {
        if(default_idx == std::numeric_limits<size_t>::max()) {
            if(warn_on_address_error) {
                SCCWARN(SCMOD) << "target address=0x" << std::hex << address << " not found for "
                               << (trans.get_command() == tlm::TLM_READ_COMMAND ? "read" : "write") << " transaction.";
            }
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return false;
        }
        idx = default_idx;
    }
    // Modify address within transaction
    const auto offset = mapped && tranges[idx].remap ? tranges[idx].base : uint64_t{0};
    trans.set_address(address - offset);
    bool status = initiator[idx]->get_direct_mem_ptr(trans, dmi_data);
    // Only decoded accesses are constrained by the target's mapped window.
    if(mapped) {
        auto const remap_base = tranges[idx].remap ? 0 : tranges[idx].base;
        auto const remap_size = tranges[idx].size;
        auto const remap_end = remap_base + remap_size;
        auto const remap_end_overflow = remap_end < remap_base;
        if(remap_size && !remap_end_overflow && dmi_data.get_end_address() >= remap_end)
            dmi_data.set_end_address(remap_end - 1);
    }
    // Calculate DMI address of target in system address space
    dmi_data.set_start_address(dmi_data.get_start_address() - ibases[i] + offset);
    dmi_data.set_end_address(dmi_data.get_end_address() - ibases[i] + offset);
    return status;
}
template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE>
unsigned router<BUSWIDTH, TARGET_SOCKET_TYPE>::transport_dbg(int i, tlm::tlm_generic_payload& trans) {
    if(trans.get_command() == tlm::TLM_IGNORE_COMMAND) {
        if(auto ext = trans.get_extension<tlm::scc::memory_map_extension>()) {
            ext->node.name = name();
            auto start_addr = ext->node.start;
            for(auto e : addr_decoder) {
                auto addr = ext->offset + e.first;
                auto entry = e.second;
                switch(entry.type) {
                case util::range_lut<unsigned>::BEGIN_RANGE:
                    start_addr = addr;
                    break;
                case util::range_lut<unsigned>::SINGLE_BYTE_RANGE:
                    start_addr = addr;
                case util::range_lut<unsigned>::END_RANGE: {
                    ext->node.elemets.emplace_back(start_addr, addr);
                    auto new_ext = tlm::scc::memory_map_extension(ext->node.elemets.back());
                    new_ext.offset = start_addr;
                    trans.set_extension(&new_ext);
                    initiator[entry.index]->transport_dbg(trans);
                    trans.set_extension(ext);
                    break;
                }
                }
            }
            return 0;
        }
    }
    ::sc_dt::uint64 address = trans.get_address();
    if(ibases[i]) {
        address += ibases[i];
        trans.set_address(address);
    }
    size_t idx = addr_decoder.getEntry(address);
    if(idx == addr_decoder.null_entry) {
        if(default_idx == std::numeric_limits<size_t>::max()) {
            if(warn_on_address_error) {
                SCCWARN(SCMOD) << "target address=0x" << std::hex << address << " not found for "
                               << (trans.get_command() == tlm::TLM_READ_COMMAND ? "read" : "write") << " transaction.";
            }
            trans.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return 0;
        }
        idx = default_idx;
    } else {
        // Modify address within transaction
        trans.set_address(address - (tranges[idx].remap ? tranges[idx].base : 0));
    }
    // Forward debug transaction to appropriate target
    return initiator[idx]->transport_dbg(trans);
}
template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE>
void router<BUSWIDTH, TARGET_SOCKET_TYPE>::invalidate_direct_mem_ptr(int id, ::sc_dt::uint64 start_range, ::sc_dt::uint64 end_range) {
    // Reconstruct address range in system memory map
    ::sc_dt::uint64 bw_start_range = start_range;
    if(tranges[id].remap)
        bw_start_range += tranges[id].base;
    ::sc_dt::uint64 bw_end_range = end_range;
    if(tranges[id].remap)
        bw_end_range += tranges[id].base;
    for(size_t i = 0; i < target.size(); ++i) {
        target[i]->invalidate_direct_mem_ptr(bw_start_range - ibases[i], bw_end_range - ibases[i]);
    }
}

template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE> void router<BUSWIDTH, TARGET_SOCKET_TYPE>::before_end_of_elaboration() {
    if(creator) {
        rt = creator(BUSWIDTH, target.size(), initiator.size(), addr_decoder, tranges);
        rt->set_default_target(default_idx);
        for(auto i = 0u; i < target.size(); ++i) {
            auto& igress = rt->igress[i];
            target[i].register_nb_transport_fw(
                [this, &igress, i](tlm::tlm_generic_payload& trans, tlm::tlm_phase& phase, sc_core::sc_time& t) -> tlm::tlm_sync_enum {
                    if(phase == tlm::BEGIN_REQ) {
                        ::sc_dt::uint64 address = trans.get_address();
                        if(ibases[i]) {
                            address += ibases[i];
                            trans.set_address(address);
                        }
                    }
                    return igress.fw->nb_transport_fw(trans, phase, t);
                });
            t_port_bw_adapt.emplace_back(std::make_unique<at_router::t_port_bw_adapter<TARGET_SOCKET_TYPE>>(target[i]));
            igress.bw(*t_port_bw_adapt.back());
        }
        for(auto i = 0u; i < initiator.size(); ++i) {
            auto& egress = rt->egress[i];
            initiator[i].register_nb_transport_bw(
                [&egress](tlm::tlm_generic_payload& trans, tlm::tlm_phase& phase, sc_core::sc_time& t) -> tlm::tlm_sync_enum {
                    return egress.bw->nb_transport_bw(trans, phase, t);
                });
            i_port_bw_adapt.emplace_back(
                std::make_unique<at_router::i_port_fw_adapter<tlm::tlm_base_protocol_types>>(initiator[i].get_base_port()));
            egress.fw(*i_port_bw_adapt.back());
        }
    }
}

template <unsigned BUSWIDTH, typename TARGET_SOCKET_TYPE> void router<BUSWIDTH, TARGET_SOCKET_TYPE>::end_of_elaboration() {
    addr_decoder.validate();
    if(rt) {
        if(!clk_i.get_interface()) {
            SCCFATAL(SCMOD) << "When using a AT router implementation, the clock input of the router needs to be connected!";
        }
        rt->set_clock_if(clk_i.get_interface(0));
        if(rt->update_width)
            rt->update_width(*rt);
    }
}

} // namespace scc

#endif /* SYSC_AVR_ROUTER_H_ */
