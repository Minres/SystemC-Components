// SPDX-License-Identifier: Apache-2.0
// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 * This work is licensed under the terms described in the LICENSE file found  *
 * alongside this extraction in scc/pcie/LICENSE.                                 *
 *                                                                            *
 ******************************************************************************/

#include "pci.h"
#include <algorithm>
#include <cstdlib>
#include <fmt/printf.h>
#include <iomanip>
#include <scc/report.h>
#include <scc/utilities.h>
#include <sstream>
#include <util/ities.h>

namespace pci {

using namespace tlm;
using namespace scc;
using sc_core::sc_object;
using std::ostream;
using std::size_t;
using std::string;

namespace {

template <typename... ARGS> [[noreturn]] void pci_error(const char* format, const ARGS&... args) {
    SCCFATAL("PCI") << fmt::sprintf(format, args...);
    std::abort();
}

template <typename... ARGS> void pci_error_on(bool condition, const char* format, const ARGS&... args) {
    if(condition)
        pci_error(format, args...);
}

} // namespace

const char* pci_address_space_str(pci_address_space as) {
    switch(as) {
    case PCI_AS_CFG:
        return "PCI_AS_CFG";
    case PCI_AS_MMIO:
        return "PCI_AS_MMIO";
    case PCI_AS_IO:
        return "PCI_AS_IO";
    case PCI_AS_BAR0:
        return "PCI_AS_BAR0";
    case PCI_AS_BAR1:
        return "PCI_AS_BAR1";
    case PCI_AS_BAR2:
        return "PCI_AS_BAR2";
    case PCI_AS_BAR3:
        return "PCI_AS_BAR3";
    case PCI_AS_BAR4:
        return "PCI_AS_BAR4";
    case PCI_AS_BAR5:
        return "PCI_AS_BAR5";
    default:
        return "PCI_UNKNOWN_AS";
    }
}

const char* pci_command_str(pci_command cmd) {
    switch(cmd) {
    case PCI_READ:
        return "PCI_READ";
    case PCI_WRITE:
        return "PCI_WRITE";
    default:
        return "PCI_UNKNOWN_CMD";
    }
}

const char* pci_response_str(pci_response resp) {
    switch(resp) {
    case PCI_RESP_INCOMPLETE:
        return "PCI_RESP_INCOMPLETE";
    case PCI_RESP_SUCCESS:
        return "PCI_RESP_SUCCESS";
    case PCI_RESP_ADDRESS_ERROR:
        return "PCI_RESP_ADDRESS_ERROR";
    case PCI_RESP_COMMAND_ERROR:
        return "PCI_RESP_COMMAND_ERROR";
    default:
        return "PCI_UNKNOWN_RESP";
    }
}

const char* pci_irq_str(pci_irq irq) {
    switch(irq) {
    case PCI_IRQ_A:
        return "PCI_IRQ_A";
    case PCI_IRQ_B:
        return "PCI_IRQ_B";
    case PCI_IRQ_C:
        return "PCI_IRQ_C";
    case PCI_IRQ_D:
        return "PCI_IRQ_D";
    default:
        return "PCI_UNKNOWN_IRQ";
    }
}

tlm_command pci_translate_command(pci_command cmd) {
    switch(cmd) {
    case PCI_READ:
        return TLM_READ_COMMAND;
    case PCI_WRITE:
        return TLM_WRITE_COMMAND;
    default:
        pci_error("invalid pci command: %d", (int)cmd);
    }
}

pci_command pci_translate_command(tlm_command cmd) {
    switch(cmd) {
    case TLM_READ_COMMAND:
        return PCI_READ;
    case TLM_WRITE_COMMAND:
        return PCI_WRITE;
    default:
        pci_error("invalid tlm command: %d", (int)cmd);
    }
}

tlm_response_status pci_translate_response(pci_response resp) {
    switch(resp) {
    case PCI_RESP_INCOMPLETE:
        return TLM_INCOMPLETE_RESPONSE;
    case PCI_RESP_SUCCESS:
        return TLM_OK_RESPONSE;
    case PCI_RESP_ADDRESS_ERROR:
        return TLM_ADDRESS_ERROR_RESPONSE;
    case PCI_RESP_COMMAND_ERROR:
        return TLM_COMMAND_ERROR_RESPONSE;
    default:
        pci_error("invalid pci response %d", (int)resp);
    }
}

pci_response pci_translate_response(tlm_response_status resp) {
    switch(resp) {
    case TLM_OK_RESPONSE:
        return PCI_RESP_SUCCESS;
    case TLM_INCOMPLETE_RESPONSE:
        return PCI_RESP_INCOMPLETE;
    case TLM_ADDRESS_ERROR_RESPONSE:
        return PCI_RESP_ADDRESS_ERROR;

    case TLM_GENERIC_ERROR_RESPONSE:
    case TLM_COMMAND_ERROR_RESPONSE:
    case TLM_BURST_ERROR_RESPONSE:
    case TLM_BYTE_ENABLE_ERROR_RESPONSE:
        return PCI_RESP_COMMAND_ERROR;

    default:
        pci_error("invalid tlm response: %d", (int)resp);
    }
}

ostream& operator<<(ostream& os, const pci_payload& tx) {
    util::stream_flags_guard guard(os);
    os << pci_command_str(tx.command) << " " << pci_address_space_str(tx.space) << " ";

    // address
    os << "0x" << std::hex << std::setw(tx.addr > ~0u ? 16 : 8) << std::setfill('0') << tx.addr;

    // data
    os << " [";

    if(tx.size == 0)
        os << "<no data>";
    else {
        uint32_t i, size = std::min<uint32_t>(tx.size, sizeof(tx.data));
        for(i = 0; i < size - 1; i++) {
            os << std::setw(2) << std::setfill('0') << ((tx.data >> (i * 8)) & 0xff) << " ";
        }

        os << std::setw(2) << std::setfill('0') << ((tx.data >> (i * 8)) & 0xff);
    }

    os << "]";

    // response
    os << " (" << pci_response_str(tx.response) << ")";
    return os;
}

void pci_target::pci_bar_map(const pci_bar& bar) {
    for(auto& socket : m_sockets)
        (*socket)->pci_bar_map(bar);
}

void pci_target::pci_bar_unmap(int barno) {
    for(auto& socket : m_sockets)
        (*socket)->pci_bar_unmap(barno);
}

void* pci_target::pci_dma_ptr(pci_access rw, uint64_t addr, uint64_t size) {
    for(auto& socket : m_sockets) {
        void* ptr = (*socket)->pci_dma_ptr(rw, addr, size);
        if(ptr != nullptr)
            return ptr;
    }
    return nullptr;
}

bool pci_target::pci_dma_read(uint64_t addr, uint64_t size, void* data) {
    for(auto& socket : m_sockets)
        if((*socket)->pci_dma_read(addr, size, data))
            return true;
    return false;
}

bool pci_target::pci_dma_write(uint64_t addr, uint64_t size, const void* data) {
    bool result = false;
    for(auto& socket : m_sockets)
        result |= (*socket)->pci_dma_write(addr, size, data);
    return result;
}

void pci_target::pci_interrupt(pci_irq irq, bool state) {
    for(auto& socket : m_sockets)
        (*socket)->pci_interrupt(irq, state);
}

pci_base_initiator_socket::pci_base_initiator_socket(const char* nm, unsigned int as)
: pci_base_initiator_socket_b(nm) {}

pci_base_initiator_socket::~pci_base_initiator_socket() {
    if(m_stub)
        delete m_stub;
}

void pci_base_initiator_socket::stub() {
    pci_error_on(m_stub, "socket '%s' already stubbed", name());
    auto guard = scc::get_hierarchy_scope(this);
    m_stub = new pci_target_stub(basename());
    bind(m_stub->pci_in);
}

pci_base_target_socket::pci_base_target_socket(const char* n, unsigned int a)
: pci_base_target_socket_b(n) {}

pci_base_target_socket::~pci_base_target_socket() {
    if(m_stub)
        delete m_stub;
}

void pci_base_target_socket::stub() {
    pci_error_on(m_stub, "socket '%s' already stubbed", name());
    auto guard = scc::get_hierarchy_scope(this);
    m_stub = new pci_initiator_stub(basename());
    m_stub->pci_out.bind(*this);
}

pci_initiator_socket::pci_bw_transport::pci_bw_transport(pci_initiator_socket* sock)
: socket(sock) {}

pci_initiator_socket::pci_bw_transport::~pci_bw_transport() = default;

void pci_initiator_socket::pci_bw_transport::pci_bar_map(const pci_bar& bar) { socket->m_initiator->pci_bar_map(*socket, bar); }

void pci_initiator_socket::pci_bw_transport::pci_bar_unmap(int barno) { socket->m_initiator->pci_bar_unmap(*socket, barno); }

void* pci_initiator_socket::pci_bw_transport::pci_dma_ptr(pci_access rw, uint64_t addr, uint64_t sz) {
    return socket->m_initiator->pci_dma_ptr(*socket, rw, addr, sz);
}

bool pci_initiator_socket::pci_bw_transport::pci_dma_read(uint64_t addr, uint64_t sz, void* data) {
    return socket->m_initiator->pci_dma_read(*socket, addr, sz, data);
}

bool pci_initiator_socket::pci_bw_transport::pci_dma_write(uint64_t addr, uint64_t sz, const void* p) {
    return socket->m_initiator->pci_dma_write(*socket, addr, sz, p);
}

void pci_initiator_socket::pci_bw_transport::pci_interrupt(pci_irq irq, bool state) {
    socket->m_initiator->pci_interrupt(*socket, irq, state);
}

void pci_initiator_socket::pci_bw_transport::pci_dmi_invalidate(int bar, uint64_t start, uint64_t end) {
    socket->m_initiator->pci_dmi_invalidate(*socket, bar, start, end);
}

pci_initiator_socket::pci_initiator_socket(const char* nm, unsigned int as)
: pci_base_initiator_socket(nm, as)
, m_initiator(scc::get_parent<pci_initiator>(*this))
, m_transport(this) {
    pci_error_on(!m_initiator, "%s outside pci_initiator", name());
    m_initiator->m_sockets.push_back(this);
    bind(m_transport);
}

pci_initiator_socket::~pci_initiator_socket() {
    if(m_initiator) {
        auto& sockets = m_initiator->m_sockets;
        sockets.erase(std::remove(sockets.begin(), sockets.end(), this), sockets.end());
    }
}

void pci_initiator_socket::transport(pci_payload& tx) { get_interface(0)->pci_transport(tx); }

pci_target_socket::pci_fw_transport::pci_fw_transport(pci_target_socket* s)
: socket(s) {}

pci_target_socket::pci_fw_transport::~pci_fw_transport() = default;

void pci_target_socket::pci_fw_transport::pci_transport(pci_payload& tx) { socket->m_target->pci_transport(*socket, tx); }

bool pci_target_socket::pci_fw_transport::pci_get_dmi_ptr(const pci_payload& tx, tlm_dmi& dmi) {
    if(!socket->allow_dmi.get_value())
        return false;
    return socket->m_target->pci_get_dmi_ptr(*socket, tx, dmi);
}

pci_target_socket::pci_target_socket(const char* nm, unsigned int space)
: pci_base_target_socket(nm, space)
, m_target(scc::get_parent<pci_target>(*this))
, m_transport(this)
, allow_dmi(std::string(name()) + ".allow_dmi", true, "Allow direct memory access through this PCI socket", cci::CCI_ABSOLUTE_NAME) {
    pci_error_on(!m_target, "%s outside pci_target", name());
    bind(m_transport);
    if(m_target)
        m_target->m_sockets.push_back(this);
}

pci_target_socket::~pci_target_socket() {
    if(m_target) {
        auto& sockets = m_target->m_sockets;
        sockets.erase(std::remove(sockets.begin(), sockets.end(), this), sockets.end());
    }
}

void pci_initiator_stub::pci_bar_map(const pci_bar& bar) {
    // nothing to do
}

void pci_initiator_stub::pci_bar_unmap(int barno) {
    // nothing to do
}

void pci_initiator_stub::pci_interrupt(pci_irq irq, bool state) {
    // nothing to do
}

void pci_initiator_stub::pci_dmi_invalidate(int bar, uint64_t start, uint64_t end) {
    // nothing to do
}

void* pci_initiator_stub::pci_dma_ptr(pci_access rw, uint64_t addr, uint64_t size) {
    return nullptr; // nothing to do
}

bool pci_initiator_stub::pci_dma_read(uint64_t addr, uint64_t size, void* data) {
    return false; // nothing to do
}

bool pci_initiator_stub::pci_dma_write(uint64_t addr, uint64_t size, const void* data) {
    return false; // nothing to do
}

pci_initiator_stub::pci_initiator_stub(const char* nm)
: pci_bw_transport_if()
, pci_out(fmt::sprintf("%s_stub", nm).c_str()) {
    pci_out.bind(*this);
}

void pci_target_stub::pci_transport(pci_payload& tx) {
    // nothing to do
}

bool pci_target_stub::pci_get_dmi_ptr(const pci_payload& tx, tlm_dmi& dmi) {
    return false; // nothing to do
}

pci_target_stub::pci_target_stub(const char* nm)
: pci_fw_transport_if()
, pci_in(fmt::sprintf("%s_stub", nm).c_str()) {
    pci_in.bind(*this);
}

namespace {

sc_object& pci_socket(const sc_object& obj, const string& port) {
    auto* socket = sc_core::sc_find_object((std::string(obj.name()) + "." + port).c_str());
    pci_error_on(!socket, "PCI socket '%s.%s' not found", obj.name(), port.c_str());
    return *socket;
}

sc_object& pci_socket(const sc_object& obj, const string& port, size_t idx) {
    auto* sockets = dynamic_cast<sc_core::sc_vector_base*>(&pci_socket(obj, port));
    pci_error_on(!sockets, "'%s.%s' is not a PCI socket vector", obj.name(), port.c_str());
    const auto& elements = sockets->get_elements();
    pci_error_on(idx >= elements.size(), "PCI socket index %zu out of bounds", idx);
    return *elements[idx];
}

void stub_pci_socket(sc_object& socket) {
    if(auto* initiator = dynamic_cast<pci_base_initiator_socket*>(&socket))
        initiator->stub();
    else if(auto* target = dynamic_cast<pci_base_target_socket*>(&socket))
        target->stub();
    else
        pci_error("'%s' is not a PCI socket", socket.name());
}

void bind_pci_sockets(sc_object& first, sc_object& second) {
    auto* initiator1 = dynamic_cast<pci_base_initiator_socket*>(&first);
    auto* target1 = dynamic_cast<pci_base_target_socket*>(&first);
    auto* initiator2 = dynamic_cast<pci_base_initiator_socket*>(&second);
    auto* target2 = dynamic_cast<pci_base_target_socket*>(&second);
    if(initiator1 && target2)
        initiator1->bind(*target2);
    else if(target1 && initiator2)
        initiator2->bind(*target1);
    else if(initiator1 && initiator2)
        initiator1->bind(*initiator2);
    else if(target1 && target2)
        target1->bind(*target2);
    else
        pci_error("cannot bind PCI sockets '%s' and '%s'", first.name(), second.name());
}

} // namespace

void pci_stub(const sc_object& obj, const string& port) { stub_pci_socket(pci_socket(obj, port)); }

void pci_stub(const sc_object& obj, const string& port, size_t idx) { stub_pci_socket(pci_socket(obj, port, idx)); }

void pci_bind(const sc_object& obj1, const string& port1, const sc_object& obj2, const string& port2) {
    bind_pci_sockets(pci_socket(obj1, port1), pci_socket(obj2, port2));
}

void pci_bind(const sc_object& obj1, const string& port1, const sc_object& obj2, const string& port2, size_t idx2) {
    bind_pci_sockets(pci_socket(obj1, port1), pci_socket(obj2, port2, idx2));
}

void pci_bind(const sc_object& obj1, const string& port1, size_t idx1, const sc_object& obj2, const string& port2) {
    bind_pci_sockets(pci_socket(obj1, port1, idx1), pci_socket(obj2, port2));
}

void pci_bind(const sc_object& obj1, const string& port1, size_t idx1, const sc_object& obj2, const string& port2, size_t idx2) {
    bind_pci_sockets(pci_socket(obj1, port1, idx1), pci_socket(obj2, port2, idx2));
}

void pci_initiator_socket::pci_bw_transport::pci_message_transport(pci_message& msg, sc_core::sc_time& delay) {
    socket->m_initiator->pci_receive_message(*socket, msg, delay);
}
void pci_target_socket::pci_fw_transport::pci_message_transport(pci_message& msg, sc_core::sc_time& delay) {
    socket->m_target->pci_receive_message(*socket, msg, delay);
}
void pci_initiator_socket::transport_message(pci_message& msg, sc_core::sc_time& delay) {
    msg.status = message_status::incomplete;
    if(!msg.valid()) {
        msg.status = message_status::malformed;
        return;
    }
    if(!is_bound() || is_stubbed()) {
        msg.status = message_status::unroutable;
        return;
    }
    get_interface(0)->pci_message_transport(msg, delay);
}
void pci_target::pci_send_message(const pci_target_socket& socket, pci_message& msg, sc_core::sc_time& delay) {
    msg.status = message_status::incomplete;
    if(!msg.valid()) {
        msg.status = message_status::malformed;
        return;
    }
    if(std::find(m_sockets.begin(), m_sockets.end(), &socket) == m_sockets.end() || !socket.is_bound() || socket.is_stubbed()) {
        msg.status = message_status::unroutable;
        return;
    }
    const_cast<pci_target_socket&>(socket)->pci_message_transport(msg, delay);
}
} // namespace pci
