// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH
#include "pci_message.h"

namespace pci {
bool pci_message::valid() const {
    return static_cast<unsigned>(route) <= static_cast<unsigned>(message_route::gather) && traffic_class < 8 && attributes < 8 &&
           ((format == message_format::msg && data.empty()) ||
            (format == message_format::msgd && !data.empty() && data.size() <= 4096 && data.size() % 4 == 0));
}
const char* message_status_str(message_status status) {
    switch(status) {
    case message_status::incomplete:
        return "incomplete";
    case message_status::success:
        return "success";
    case message_status::malformed:
        return "malformed";
    case message_status::unsupported:
        return "unsupported";
    case message_status::unroutable:
        return "unroutable";
    case message_status::disabled:
        return "disabled";
    }
    return "unknown";
}
std::ostream& operator<<(std::ostream& out, const pci_message& msg) {
    return out << (msg.format == message_format::msgd ? "MsgD" : "Msg") << " code=" << unsigned(msg.code)
               << " route=" << unsigned(msg.route) << " requester=" << msg.requester_id << " destination=" << msg.destination_id
               << " bytes=" << msg.data.size() << " status=" << message_status_str(msg.status);
}
bool pci_message_from_tlm(tlm::tlm_generic_payload& tx, pci_message& msg) {
    tx.set_dmi_allowed(false);
    auto* extension = tx.get_extension<pci_message_extension>();
    if(!extension || !tx.is_write()) {
        tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        if(extension)
            extension->message.status = message_status::malformed;
        return false;
    }
    msg = extension->message;
    msg.status = message_status::incomplete;
    const auto length = tx.get_data_length();
    if(length > 4096 || (length && !tx.get_data_ptr()) || tx.get_byte_enable_ptr() || tx.get_byte_enable_length() ||
       (length && tx.get_streaming_width() < length)) {
        msg.status = message_status::malformed;
        pci_message_complete(tx, msg);
        return false;
    }
    msg.data.clear();
    if(length)
        msg.data.assign(tx.get_data_ptr(), tx.get_data_ptr() + length);
    if(!msg.valid()) {
        msg.status = message_status::malformed;
        pci_message_complete(tx, msg);
        return false;
    }
    return true;
}
void pci_message_complete(tlm::tlm_generic_payload& tx, const pci_message& msg) {
    if(auto* extension = tx.get_extension<pci_message_extension>())
        extension->message = msg;
    tx.set_dmi_allowed(false);
    switch(msg.status) {
    case message_status::success:
        tx.set_response_status(tlm::TLM_OK_RESPONSE);
        break;
    case message_status::unroutable:
        tx.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
        break;
    case message_status::malformed:
        tx.set_response_status(tlm::TLM_GENERIC_ERROR_RESPONSE);
        break;
    default:
        tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        break;
    }
}
void pci_message_transport(tlm::tlm_fw_transport_if<>& target, pci_message& msg, sc_core::sc_time& delay) {
    if(!msg.valid()) {
        msg.status = message_status::malformed;
        return;
    }
    tlm::tlm_generic_payload tx;
    pci_message_extension extension;
    extension.message = msg;
    extension.message.status = message_status::incomplete;
    tx.set_extension(&extension);
    tx.set_write();
    tx.set_data_ptr(msg.data.empty() ? nullptr : msg.data.data());
    tx.set_data_length(static_cast<unsigned>(msg.data.size()));
    tx.set_streaming_width(static_cast<unsigned>(msg.data.size()));
    try {
        target.b_transport(tx, delay);
        msg = extension.message;
        if(msg.status == message_status::incomplete)
            msg.status = tx.is_response_ok() ? message_status::success : message_status::unsupported;
    } catch(...) {
        tx.clear_extension(&extension);
        throw;
    }
    tx.clear_extension(&extension);
}
} // namespace pci
