// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH
#include "device.h"
#include "host.h"

namespace scc::pci {
namespace {
using status = ::pci::message_status;
using route = ::pci::message_route;
/** Unsupported protocol paths have no side effects and never call b_transport. */
void reject(tlm::tlm_generic_payload& tx) {
    if(auto* extension = tx.get_extension<::pci::pci_message_extension>())
        extension->message.status = status::unsupported;
    tx.set_dmi_allowed(false);
    tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
}
template <class Socket> void deliver_to_application(Socket& output, ::pci::pci_message& msg, sc_core::sc_time& delay) {
    if(!output.size()) {
        msg.status = status::unsupported;
        return;
    }
    ::pci::pci_message_transport(*output.operator->(), msg, delay);
}
} // namespace

void host::send_message(::pci::pci_message& msg, sc_core::sc_time& delay) {
    msg.status = status::incomplete;
    if(!msg.valid()) {
        msg.status = status::malformed;
        return;
    }
    if(!pcie || clock_reset_active()) {
        msg.status = status::disabled;
        return;
    }
    if(msg.route == route::id || msg.route == route::local) {
        if(msg.destination_id > 255 || !has_device(msg.destination_id)) {
            msg.status = status::unroutable;
            return;
        }
        pci_out[msg.destination_id].transport_message(msg, delay);
    } else if(msg.route == route::broadcast) {
        // Each recipient gets its own owning descriptor. Aggregate status records
        // the first failure; recipients already called cannot be rolled back.
        auto result = status::unroutable;
        bool any = false;
        for(std::size_t i = 0; i < pci_out.size(); ++i) {
            if(!has_device(i))
                continue;
            auto copy = msg;
            pci_out[i].transport_message(copy, delay);
            if(!any || result == status::success)
                result = copy.status;
            any = true;
        }
        msg.status = result;
    } else
        msg.status = status::unsupported;
}
void host::pci_receive_message(const ::pci::pci_initiator_socket& socket, ::pci::pci_message& msg, sc_core::sc_time& delay) {
    msg.status = status::incomplete;
    if(!msg.valid()) {
        msg.status = status::malformed;
        return;
    }
    if(!pcie || clock_reset_active()) {
        msg.status = status::disabled;
        return;
    }
    // The modeled topology has bus zero and eight-bit device/function indices.
    msg.requester_id = static_cast<std::uint16_t>(pci_devno(socket));
    if(msg.route == route::root || msg.route == route::local)
        deliver_to_application(message_out, msg, delay);
    else if(msg.route == route::id)
        send_message(msg, delay);
    else
        msg.status = status::unsupported;
}
void device::send_message(const ::pci::pci_target_socket& socket, ::pci::pci_message& msg, sc_core::sc_time& delay) {
    msg.status = status::incomplete;
    if(!msg.valid()) {
        msg.status = status::malformed;
        return;
    }
    if(!pcie || clock_reset_active()) {
        msg.status = status::disabled;
        return;
    }
    if(msg.route != route::root && msg.route != route::id && msg.route != route::local) {
        msg.status = status::unsupported;
        return;
    }
    // The host stamps the actual requester ID from the selected upstream link.
    pci_send_message(socket, msg, delay);
}
void device::send_message(::pci::pci_message& msg, sc_core::sc_time& delay) {
    const auto& sockets = get_pci_target_sockets();
    if(sockets.size() != 1) {
        msg.status = status::unroutable;
        return;
    }
    send_message(*sockets.front(), msg, delay);
}
void device::pci_receive_message(const ::pci::pci_target_socket&, ::pci::pci_message& msg, sc_core::sc_time& delay) {
    msg.status = status::incomplete;
    if(!msg.valid()) {
        msg.status = status::malformed;
        return;
    }
    if(!pcie || clock_reset_active()) {
        msg.status = status::disabled;
        return;
    }
    if(msg.route != route::id && msg.route != route::broadcast && msg.route != route::local) {
        msg.status = status::unsupported;
        return;
    }
    deliver_to_application(message_out, msg, delay);
}

// Register these explicitly: simple sockets must not synthesize B/NB conversion.
#define SCC_PCIE_MESSAGE_TARGET(CLASS)                                                                                                     \
    void CLASS::message_b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) {                                               \
        ::pci::pci_message msg;                                                                                                            \
        if(!::pci::pci_message_from_tlm(tx, msg))                                                                                          \
            return;                                                                                                                        \
        send_message(msg, delay);                                                                                                          \
        ::pci::pci_message_complete(tx, msg);                                                                                              \
    }                                                                                                                                      \
    tlm::tlm_sync_enum CLASS::message_nb_transport(tlm::tlm_generic_payload& tx, tlm::tlm_phase&, sc_core::sc_time&) {                     \
        reject(tx);                                                                                                                        \
        return tlm::TLM_COMPLETED;                                                                                                         \
    }                                                                                                                                      \
    unsigned CLASS::message_debug(tlm::tlm_generic_payload& tx) {                                                                          \
        reject(tx);                                                                                                                        \
        return 0;                                                                                                                          \
    }                                                                                                                                      \
    bool CLASS::message_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi&) {                                                                 \
        tx.set_dmi_allowed(false);                                                                                                         \
        return false;                                                                                                                      \
    }
SCC_PCIE_MESSAGE_TARGET(host)
SCC_PCIE_MESSAGE_TARGET(device)
#undef SCC_PCIE_MESSAGE_TARGET
} // namespace scc::pci
