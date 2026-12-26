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

#include "tlm2_lwtr.h"
#include <tlm/scc/lwtr/lwtr4tlm2_extension_registry.h>
#include <tlm/scc/tlm_id.h>

namespace lwtr {
template <class ARCHIVE> void record(ARCHIVE& ar, tlm::scc::tlm_id_extension const& e) { ar& field("uid", e.id); }
} // namespace lwtr

namespace tlm {
namespace scc {
namespace lwtr {
namespace {
// Preserve the existing, currently unused protocol-name tables.
// NOLINTBEGIN(clang-diagnostic-unused-const-variable)
constexpr std::array<const char*, 3> CMD2CHAR{{"READ", "WRITE", "IGNORE"}};
constexpr std::array<const char*, 7> RESP2CHAR{
    {"OK", "INCOMPLETE", "GENERIC_ERROR", "ADDRESS_ERROR", "COMMAND_ERROR", "BURST_ERROR", "BYTE_ENABLE_ERROR"}};
constexpr std::array<const char*, 3> GP_OPTION2CHAR{{"MIN_PAYLOAD", "FULL_PAYLOAD", "FULL_PAYLOAD_ACCEPTED"}};
constexpr std::array<const char*, 5> PHASE2CHAR{{"UNINITIALIZED_PHASE", "BEGIN_REQ", "END_REQ", "BEGIN_RESP", "END_RESP"}};
constexpr std::array<const char*, 4> DMI2CHAR{{"DMI_ACCESS_NONE", "DMI_ACCESS_READ", "DMI_ACCESS_WRITE", "DMI_ACCESS_READ_WRITE"}};
constexpr std::array<const char*, 3> SYNC2CHAR{{"ACCEPTED", "UPDATED", "COMPLETED"}};
// NOLINTEND(clang-diagnostic-unused-const-variable)

} // namespace

class tlm_id_ext_recording : public tlm::scc::lwtr::lwtr4tlm2_extension_registry_if<tlm::tlm_base_protocol_types> {
    void recordBeginTx(::lwtr::tx_handle& handle, tlm::tlm_base_protocol_types::tlm_payload_type& trans) override {
        if(auto* ext = trans.get_extension<tlm::scc::tlm_id_extension>())
            handle.record_attribute("trans", *ext);
    }
    void recordEndTx(::lwtr::tx_handle& handle, tlm::tlm_base_protocol_types::tlm_payload_type& trans) override {}
};

// using namespace tlm::scc::scv;
#if defined(__GNUG__)
__attribute__((constructor))
#endif
bool register_extensions() {
    tlm::scc::tlm_id_extension ext(nullptr);                                                                                 // NOLINT
    lwtr4tlm2_extension_registry<tlm::tlm_base_protocol_types>::inst().register_ext_rec(ext.ID, new tlm_id_ext_recording()); // NOLINT
    return true;                                                                                                             // NOLINT
}
// Registration must run before simulation to populate the extension recorders.
// NOLINTNEXTLINE(bugprone-throwing-static-initialization)
bool registered = register_extensions();

} // namespace lwtr
} // namespace scc
} // namespace tlm
