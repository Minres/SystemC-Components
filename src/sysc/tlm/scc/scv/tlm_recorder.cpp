/*******************************************************************************
 * Copyright 2016-2022 MINRES Technologies GmbH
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

#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#include <tlm>
#endif
#include "tlm_extension_recording_registry.h"
#include "tlm_recorder.h"
#include <fmt/format.h>
#include <tlm/scc/tlm_id.h>

namespace tlm {
namespace scc {
namespace scv {
namespace {
constexpr std::array<const char*, 3> CMD2CHAR{{"READ", "WRITE", "IGNORE"}};
constexpr std::array<const char*, 7> RESP2CHAR{
    {"OK", "INCOMPLETE", "GENERIC_ERROR", "ADDRESS_ERROR", "COMMAND_ERROR", "BURST_ERROR", "BYTE_ENABLE_ERROR"}};
constexpr std::array<const char*, 3> GP_OPTION2CHAR{{"MIN_PAYLOAD", "FULL_PAYLOAD", "FULL_PAYLOAD_ACCEPTED"}};
constexpr std::array<const char*, 5> PHASE2CHAR{{"UNINITIALIZED_PHASE", "BEGIN_REQ", "END_REQ", "BEGIN_RESP", "END_RESP"}};
constexpr std::array<const char*, 4> DMI2CHAR{{"DMI_ACCESS_NONE", "DMI_ACCESS_READ", "DMI_ACCESS_WRITE", "DMI_ACCESS_READ_WRITE"}};
constexpr std::array<const char*, 3> SYNC2CHAR{{"ACCEPTED", "UPDATED", "COMPLETED"}};

} // namespace
void record(SCVNS scv_tr_handle& handle, tlm::tlm_generic_payload const& o) {
    handle.record_attribute("trans.ptr", reinterpret_cast<uintptr_t>(&o));
    handle.record_attribute("trans.address", o.get_address());
    handle.record_attribute("trans.cmd", std::string(CMD2CHAR.at(o.get_command())));
    handle.record_attribute("trans.data_ptr", o.get_data_ptr());
    handle.record_attribute("trans.data_length", o.get_data_length());
    handle.record_attribute("trans.response", std::string(RESP2CHAR.at(1 - o.get_response_status())));
    handle.record_attribute("trans.dmi_allowed", o.is_dmi_allowed());
    handle.record_attribute("trans.byte_enable", o.get_byte_enable_ptr());
    handle.record_attribute("trans.byte_enable_length", o.get_byte_enable_length());
    handle.record_attribute("trans.streaming_width", o.get_streaming_width());
    handle.record_attribute("trans.gp_option", std::string(GP_OPTION2CHAR.at(o.get_gp_option())));
    if(o.get_data_length() && o.get_data_length() < 9 && o.get_data_ptr()) {
        uint64_t buf = 0;
        memcpy(&buf, o.get_data_ptr(), o.get_data_length());
        handle.record_attribute("trans.data_value", buf);
    }
}
void record(SCVNS scv_tr_handle& handle, tlm::tlm_phase const& o) {
    unsigned id = o;
    if(id < PHASE2CHAR.size())
        handle.record_attribute("phase", std::string(PHASE2CHAR[id]));
    else
        handle.record_attribute("phase_id", id);
}
void record(SCVNS scv_tr_handle& handle, tlm::tlm_sync_enum o) { handle.record_attribute("tlm_sync", std::string(SYNC2CHAR.at(o))); }
void record(SCVNS scv_tr_handle& handle, tlm::tlm_dmi const& o) {
    handle.record_attribute("trans.dmi_ptr", o.get_dmi_ptr());
    handle.record_attribute("trans.start_address", o.get_start_address());
    handle.record_attribute("trans.end_address", o.get_end_address());
    handle.record_attribute("trans.granted_access", std::string(DMI2CHAR.at(o.get_granted_access())));
    handle.record_attribute("trans.read_latency", o.get_read_latency().to_string());
    handle.record_attribute("trans.write_latency", o.get_write_latency().to_string());
}

struct tlm_id_ext_record : public tlm_extension_record_if {

    tlm_id_ext_record() { recordBegin = &tlm_id_ext_record::recordBeginTx; }

    static void recordBeginTx(SCVNS scv_tr_handle& handle, tlm::tlm_extension_base* e, std::string const& prefix) {
        if(auto ext = dynamic_cast<tlm_id_extension*>(e)) {
            handle.record_attribute(fmt::format("{}uid", prefix).c_str(), ext->id);
        }
    }
};

struct tlm_id_ext_recording : public tlm_extensions_recording_if<tlm::tlm_base_protocol_types> {

    tlm_id_ext_recording() { recordBegin = &recordBeginTx; }

    static void recordBeginTx(SCVNS scv_tr_handle& handle, tlm::tlm_base_protocol_types::tlm_payload_type& trans) {
        tlm_extension_record_registry::get().recordBeginTx(tlm_id_extension::ID, handle, trans.get_extension<tlm_id_extension>(), "trans.");
    }
};

using namespace tlm::scc::scv;
#if defined(__GNUG__)
__attribute__((constructor))
#endif
bool register_extensions() {
    tlm::scc::tlm_id_extension ext(nullptr);
    if(!tlm_extension_recording_registry<tlm::tlm_base_protocol_types>::get().is_ext_registered(ext.ID)) // NOLINT
        tlm_extension_recording_registry<tlm::tlm_base_protocol_types>::get().register_ext_rec(
            ext.ID,
            util::make_unique<tlm_id_ext_recording>()); // NOLINT
    if(!tlm_extension_record_registry::get().is_ext_registered(ext.ID))
        tlm_extension_record_registry::get().register_ext_rec(ext.ID, util::make_unique<tlm_id_ext_record>()); // NOLINT
    return true;                                                                                               // NOLINT
}
// Registration must run before simulation to populate the extension recorders.
// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
bool registered = register_extensions();

} // namespace scv
} // namespace scc
} // namespace tlm
