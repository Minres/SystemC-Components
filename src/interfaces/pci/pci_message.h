// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH
#pragma once

#include <array>
#include <cstdint>
#include <ostream>
#include <tlm>
#include <util/attributes.h>
#include <vector>

namespace pci {

/** PCIe routing encodings. Address and gather routing are reserved for future topology support. */
enum class message_route : std::uint8_t { root = 0, address = 1, id = 2, broadcast = 3, local = 4, gather = 5 };
enum class message_format : std::uint8_t { msg, msgd };
/** Simulation delivery status, not a PCIe Completion TLP. */
enum class message_status { incomplete, success, malformed, unsupported, unroutable, disabled };
constexpr std::uint8_t MESSAGE_VENDOR_0 = 0x7e;
constexpr std::uint8_t MESSAGE_VENDOR_1 = 0x7f;

/** Owning transaction-level Msg/MsgD descriptor; no BAR or DMA address interpretation. */
struct pci_message {
    message_format format = message_format::msg;
    message_route route = message_route::root;
    std::uint8_t code = 0;
    std::uint16_t requester_id = 0;
    std::uint16_t destination_id = 0;
    std::uint16_t vendor_id = 0;
    std::uint32_t vendor_header = 0;
    std::array<std::uint32_t, 2> header{}; ///< Opaque message-specific header words.
    std::uint8_t tag = 0, traffic_class = 0, attributes = 0;
    bool poisoned = false;
    std::vector<std::uint8_t> data;
    message_status status = message_status::incomplete;

    SCC_NODISCARD bool valid() const;
    SCC_NODISCARD bool is_ok() const { return status == message_status::success; }
};

const char* message_status_str(message_status status);
std::ostream& operator<<(std::ostream&, const pci_message&);

/** Metadata for standard TLM message sockets. GP bytes carry the message data. */
struct pci_message_extension : tlm::tlm_extension<pci_message_extension> {
    pci_message message;
    SCC_NODISCARD tlm::tlm_extension_base* clone() const override { return new pci_message_extension(*this); }
    void copy_from(const tlm::tlm_extension_base& other) override { message = static_cast<const pci_message_extension&>(other).message; }
};

bool pci_message_from_tlm(tlm::tlm_generic_payload&, pci_message&);
void pci_message_complete(tlm::tlm_generic_payload&, const pci_message&);
/** Blocking only; the payload and extension live until the call returns. No DMI or debug path. */
void pci_message_transport(tlm::tlm_fw_transport_if<>&, pci_message&, sc_core::sc_time&);

} // namespace pci
