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

#ifndef _SYSC_TLM_TARGET_H_
#define _SYSC_TLM_TARGET_H_

#include "resource_access_if.h"
#include <scc/utilities.h>
#include <tlm/scc/memory_map_collector.h>
#include <tlm/scc/scv/tlm_rec_target_socket.h>
#include <tlm/scc/target_mixin.h>
#include <util/range_lut.h>

namespace scc {
/**
 * @struct addr_range
 * @brief struct representing address range
 *
 */
struct addr_range {
    uint64_t base, size;
};
/**
 * @class tlm_target
 * @brief a simple access-width based bus interface (no DMI support)
 *
 * @tparam BUSWIDTH The width of the target socket.
 * @tparam ADDR_UNIT_BITWIDTH The size of the minimum addressable unit in bits.
 */
template <unsigned int BUSWIDTH = LT, unsigned int ADDR_UNIT_BITWIDTH = 8> class tlm_target {
public:
    using this_type = tlm_target<BUSWIDTH, ADDR_UNIT_BITWIDTH>;
    /**
     * @fn  tlm_target(sc_core::sc_time&)
     * @brief the constructor
     *
     * @param clock the clock period of the component
     * @param socket_name optional name of the internal socket
     */
    tlm_target(sc_core::sc_time& clock, const char* socket_name = "socket");
    virtual ~tlm_target() = default;
    //! the target socket
    tlm::scc::target_mixin<tlm::scc::scv::tlm_rec_target_socket<BUSWIDTH>> socket;
    /**
     * @fn void b_tranport_cb(tlm::tlm_generic_payload&, sc_core::sc_time&)
     * @brief the blocking transport callback
     *
     * @param gp the generic payload
     * @param d the delay in the local time domain
     */
    virtual void b_tranport_cb(tlm::tlm_generic_payload& gp, sc_core::sc_time& d);
    /**
     * @fn unsigned int tranport_dbg_cb(tlm::tlm_generic_payload&)
     * @brief the debug transport callback
     *
     * @param gp the generic payload
     * @return number of transferred bytes
     */
    virtual unsigned int tranport_dbg_cb(tlm::tlm_generic_payload& gp);
    /**
     * @fn void addResource(resource_access_if&, uint64_t)
     * @brief add a resource to this target at a certain address within the socket address range
     *
     * @param rai the resource to add
     * @param base_addr the offset of the resource (from address 0)
     */
    void addResource(resource_access_if& rai, uint64_t base_addr) {
        socket_map.addEntry(std::make_pair(&rai, base_addr), base_addr, std::max<size_t>(1, rai.size() / (ADDR_UNIT_BITWIDTH / 8)));
    }
    /**
     * @fn void addResource(indexed_resource_access_if&, uint64_t)
     * @brief add an indexed resource to this target at a certain address within the socket address range
     * @param irai the resource to add
     * @param base_addr the offset of the resource (from address 0)
     */
    void addResource(indexed_resource_access_if& irai, uint64_t base_addr) {
        for(size_t idx = 0; idx < irai.size(); ++idx) {
            auto irai_size = std::max<size_t>(1, irai[idx].size() / (ADDR_UNIT_BITWIDTH / 8));
            socket_map.addEntry(std::make_pair(&irai[idx], base_addr), base_addr, irai_size);
            base_addr += irai_size;
        }
    }

    size_t get_size() {
        size_t res = 0;
        for(auto& e : socket_map) {
            res = std::max<size_t>(res, e.first + e.second.index.second);
        }
        return res;
    }

private:
    sc_core::sc_time& clk;
    tlm::tlm_generic_payload* current_payload{nullptr};

protected:
    using resource_access_t = std::pair<resource_access_if*, uint64_t>;
    util::range_lut<resource_access_t> socket_map;
    template <typename T> T* get_payload_extension() {
        if(current_payload)
            return current_payload->get_extension<T>();
        return nullptr;
    }
};
/**
 * helper structure to define a address range for a socket
 */
template <unsigned BUSWIDTH = LT> struct target_memory_map_entry {
    tlm::tlm_target_socket<BUSWIDTH>& target;
    ::sc_dt::uint64 start;
    ::sc_dt::uint64 size;
};
/**
 * helper structure to define a named address range
 */
template <unsigned BUSWIDTH = LT> struct target_name_map_entry {
    std::string name;
    ::sc_dt::uint64 start;
    ::sc_dt::uint64 size;
};
template <unsigned int BUSWIDTH = LT, unsigned int ADDR_UNIT_BITWIDTH = 8>
struct tlm_target_mod : sc_core::sc_module, public tlm_target<BUSWIDTH, ADDR_UNIT_BITWIDTH> {
    tlm_target_mod(sc_core::sc_module_name nm, sc_core::sc_time& clk_period)
    : sc_module(nm)
    , tlm_target<BUSWIDTH, ADDR_UNIT_BITWIDTH>(clk_period) {}
};

} /* namespace scc */

template <unsigned int BUSWIDTH, unsigned int ADDR_UNIT_BITWIDTH>
inline scc::tlm_target<BUSWIDTH, ADDR_UNIT_BITWIDTH>::tlm_target(sc_core::sc_time& clock, const char* socket_name)
: socket(socket_name)
, clk(clock)
, socket_map(std::make_pair(nullptr, 0)) {
    socket.register_b_transport([this](tlm::tlm_generic_payload& gp, sc_core::sc_time& delay) -> void { this->b_tranport_cb(gp, delay); });
    socket.register_transport_dbg([this](tlm::tlm_generic_payload& gp) -> unsigned { return this->tranport_dbg_cb(gp); });
}

template <unsigned int BUSWIDTH, unsigned int ADDR_UNIT_BITWIDTH>
void scc::tlm_target<BUSWIDTH, ADDR_UNIT_BITWIDTH>::b_tranport_cb(tlm::tlm_generic_payload& gp, sc_core::sc_time& delay) {
    auto offset = 0;
    auto len = gp.get_data_length();
    auto contigous = true;
    if(gp.get_byte_enable_ptr()) {
        auto lower = std::numeric_limits<unsigned>::max();
        auto upper = std::numeric_limits<unsigned>::max();
        auto en = false;
        auto p = gp.get_byte_enable_ptr();
        auto i = 0u;
        for(; i < gp.get_byte_enable_length(); ++i, ++p) {
            if(*p && !en) {
                if(lower != std::numeric_limits<unsigned>::max()) {
                    contigous = false;
                    break;
                } else {
                    lower = i;
                    en = true;
                }
            }
            if(!*p && en) {
                if(upper != std::numeric_limits<unsigned>::max()) {
                    contigous = false;
                    break;
                } else {
                    upper = i;
                    en = false;
                }
            }
        }
        if(i == gp.get_byte_enable_length() && upper == std::numeric_limits<unsigned>::max())
            upper = i;
        if(contigous) {
            offset = lower;
            len = upper - lower;
        }
    }
    if(BUSWIDTH > 0 && gp.get_data_length() > BUSWIDTH / 8) {
        gp.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
    } else if(gp.get_data_length() != gp.get_streaming_width()) {
        gp.set_response_status(tlm::TLM_GENERIC_ERROR_RESPONSE);
    } else if(gp.get_byte_enable_ptr() != nullptr && !(contigous && gp.get_byte_enable_length() == gp.get_data_length())) {
        gp.set_response_status(tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
    } else {
        // gp.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
        current_payload = &gp;
        auto data_start = gp.get_data_ptr() + offset;
        resource_access_if* ra = nullptr;
        uint64_t base = 0;
        std::tie(ra, base) = socket_map.getEntry(gp.get_address());
        gp.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        if(ra && len <= ra->size()){ // access size is larger or equal our resource
            gp.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
            switch(gp.get_command()) {
                case tlm::TLM_READ_COMMAND:
                    if(ra->read(data_start, len, gp.get_address() + offset - base, delay))
                        gp.set_response_status(tlm::TLM_OK_RESPONSE);
                    break;
                case tlm::TLM_WRITE_COMMAND:
                    if(ra->write(data_start, len, gp.get_address() + offset - base, delay))
                        gp.set_response_status(tlm::TLM_OK_RESPONSE);
                    break;
                case tlm::TLM_IGNORE_COMMAND:
                    break;
            }
        } else { // unroll the access accross several registers
            bool hit=false;
            for(auto addr_offset = 0; addr_offset < len; ++addr_offset) {
                std::tie(ra, base) = socket_map.getEntry(gp.get_address() + addr_offset);
                if(ra) {
                    hit=true;
                    auto remaining_len = len - addr_offset;
                    auto acc_len = ra->size()>remaining_len?remaining_len:ra->size();
                    switch(gp.get_command()) {
                    case tlm::TLM_READ_COMMAND:
                        if(ra->read(data_start+addr_offset, acc_len, gp.get_address() + addr_offset + offset - base, delay))
                            gp.set_response_status(tlm::TLM_OK_RESPONSE);
                        break;
                    case tlm::TLM_WRITE_COMMAND:
                        if(ra->write(data_start+addr_offset, acc_len, gp.get_address()+ addr_offset + offset - base, delay))
                            gp.set_response_status(tlm::TLM_OK_RESPONSE);
                        break;
                    case tlm::TLM_IGNORE_COMMAND:
                        break;
                    }
                    addr_offset+=ra->size()-1;
                }
            }
            if(!hit)
                gp.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
        }   
        current_payload = nullptr;
    }
    delay += clk;
}

template <unsigned int BUSWIDTH, unsigned int ADDR_UNIT_BITWIDTH>
unsigned int scc::tlm_target<BUSWIDTH, ADDR_UNIT_BITWIDTH>::tranport_dbg_cb(tlm::tlm_generic_payload& gp) {
    if(gp.get_command() == tlm::TLM_IGNORE_COMMAND)
        if(auto ext = gp.get_extension<tlm::scc::memory_map_extension>()) {
            std::string name = socket.name();
            ext->node.name = name.substr(0, name.length() - strlen(socket.basename()) - 1);
            auto start_addr = ext->node.start;
            for(auto e : socket_map) {
                auto addr = ext->offset + e.first;
                auto entry = e.second;
                switch(entry.type) {
                case util::range_lut<resource_access_t>::BEGIN_RANGE:
                    start_addr = addr;
                    break;
                case util::range_lut<resource_access_t>::SINGLE_BYTE_RANGE:
                    start_addr = addr;
                case util::range_lut<resource_access_t>::END_RANGE: {
                    ext->node.elemets.emplace_back(start_addr, ext->offset + addr);
                    ext->node.elemets.back().name = entry.index.first->full_name();
                    break;
                }
                }
            }
            return 0;
        }
    assert( gp.get_byte_enable_ptr() == nullptr && gp.get_data_length() == gp.get_streaming_width());
    gp.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
    auto data_start = gp.get_data_ptr();
    auto len = gp.get_data_length();
    resource_access_if* ra = nullptr;
    uint64_t base = 0;
    std::tie(ra, base) = socket_map.getEntry(gp.get_address());
    if(ra && len <= ra->size()) // access size is larger or equal our resource
            switch(gp.get_command()) {
            case tlm::TLM_READ_COMMAND:
                if(ra->read_dbg(data_start, len, gp.get_address() - base))
                    gp.set_response_status(tlm::TLM_OK_RESPONSE);
                break;
            case tlm::TLM_WRITE_COMMAND:
                if(ra->write_dbg(data_start, len, gp.get_address() - base))
                    gp.set_response_status(tlm::TLM_OK_RESPONSE);
                break;
            case tlm::TLM_IGNORE_COMMAND:
                break;
            }
    else { // unroll the access accross several registers
        for(auto addr_offset = 0; addr_offset < len; ++addr_offset) {
            std::tie(ra, base) = socket_map.getEntry(gp.get_address() + addr_offset);
            if(ra) {
                auto remaining_len = len - addr_offset;
                auto acc_len = ra->size()>remaining_len?remaining_len:ra->size();
                switch(gp.get_command()) {
                case tlm::TLM_READ_COMMAND:
                    if(ra->read_dbg(data_start+addr_offset, acc_len, gp.get_address() - base))
                        gp.set_response_status(tlm::TLM_OK_RESPONSE);
                    break;
                case tlm::TLM_WRITE_COMMAND:
                    if(ra->write_dbg(data_start+addr_offset, acc_len, gp.get_address() - base))
                        gp.set_response_status(tlm::TLM_OK_RESPONSE);
                    break;
                case tlm::TLM_IGNORE_COMMAND:
                    break;
                }
                addr_offset+=ra->size()-1;
            }
        }
    }   
    return gp.get_data_length();
}

#endif /* _SYSC_TLM_TARGET_H_ */
