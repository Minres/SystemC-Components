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

#ifndef SCC_PCI_PCI_H
#define SCC_PCI_PCI_H

#include "pci_ids.h"
#include "pci_message.h"
#include <cci_configuration>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <sysc/utils/sc_vector.h>
#include <tlm>
#include <util/attributes.h>
#include <util/ities.h>
#include <utility>
#include <vector>

namespace pci {

enum pci_address_space : unsigned {
    PCI_AS_CFG = 0,
    PCI_AS_MMIO,
    PCI_AS_IO,
    PCI_AS_BAR0,
    PCI_AS_BAR1,
    PCI_AS_BAR2,
    PCI_AS_BAR3,
    PCI_AS_BAR4,
    PCI_AS_BAR5,
};

enum pci_command {
    PCI_READ,
    PCI_WRITE,
};

enum pci_response {
    PCI_RESP_INCOMPLETE = 0,
    PCI_RESP_SUCCESS = 1,
    PCI_RESP_ADDRESS_ERROR = -1,
    PCI_RESP_COMMAND_ERROR = -2,
};

enum pci_irq {
    PCI_IRQ_NONE = 0,
    PCI_IRQ_A = 1,
    PCI_IRQ_B = 2,
    PCI_IRQ_C = 3,
    PCI_IRQ_D = 4,
};

const char* pci_address_space_str(pci_address_space as);
const char* pci_command_str(pci_command cmd);
const char* pci_response_str(pci_response resp);
const char* pci_irq_str(pci_irq irq);

constexpr bool success(pci_response resp) { return resp > 0; }
constexpr bool failed(pci_response resp) { return resp < 0; }

tlm::tlm_command pci_translate_command(pci_command cmd);
pci_command pci_translate_command(tlm::tlm_command cmd);

tlm::tlm_response_status pci_translate_response(pci_response resp);
pci_response pci_translate_response(tlm::tlm_response_status resp);

struct pci_payload {
    pci_command command;
    pci_response response;
    pci_address_space space;

    std::uint64_t addr;
    std::uint64_t data;
    std::uint32_t size;

    bool debug;
    bool dmihint;

    SCC_NODISCARD bool is_read() const { return command == PCI_READ; }
    SCC_NODISCARD bool is_write() const { return command == PCI_WRITE; }
    SCC_NODISCARD bool is_cfg() const { return space == PCI_AS_CFG; }

    SCC_NODISCARD bool is_ok() const { return success(response); }
    SCC_NODISCARD bool is_error() const { return failed(response); }

    SCC_NODISCARD bool is_address_error() const { return response == PCI_RESP_ADDRESS_ERROR; }

    SCC_NODISCARD bool is_command_error() const { return response == PCI_RESP_COMMAND_ERROR; }
};

std::ostream& operator<<(std::ostream& os, const pci_payload& tx);

inline bool success(const pci_payload& tx) { return success(tx.response); }

inline bool failed(const pci_payload& tx) { return failed(tx.response); }

enum pci_access {
    PCI_ACCESS_NONE = 0x0,
    PCI_ACCESS_READ = 0x1,
    PCI_ACCESS_WRITE = 0x2,
    PCI_ACCESS_READ_WRITE = PCI_ACCESS_READ | PCI_ACCESS_WRITE
};

enum pci_bar_status : std::uint32_t {
    PCI_BAR_MMIO = 0,
    PCI_BAR_IO = bit_set(0),
    PCI_BAR_64 = bit_set(2),
    PCI_BAR_PREFETCH = bit_set(3),
    PCI_BAR_UNMAPPED = ~0u,
    PCI_NUM_BARS = 6,
};

struct pci_bar {
    int barno;
    bool is_io;
    bool is_64bit;
    bool is_prefetch;
    bool is_implemented;
    std::uint64_t addr;
    std::uint64_t size;
    std::uint8_t* host;

    SCC_NODISCARD std::uint32_t addr_lo() const { return static_cast<std::uint32_t>(addr); }
    void set_addr(std::uint32_t lo, std::uint32_t hi) { addr = std::uint64_t{lo} | (std::uint64_t{hi} << 32); }

    SCC_NODISCARD std::uint64_t mask() const { return ~(size - 1); }
    SCC_NODISCARD bool is_mapped() const { return (addr_lo() ^ std::uint32_t{0xffffffffu}) & mask(); }
};

struct pci_config {
    bool pcie;
    std::uint16_t vendor_id;
    std::uint16_t device_id;
    std::uint16_t subvendor_id;
    std::uint16_t subsystem_id;
    std::uint32_t class_code;
    std::uint8_t latency_timer;
    std::uint8_t max_latency;
    std::uint8_t min_grant;
    pci_irq int_pin;
};

constexpr std::uint8_t pci_get_max_lat(const pci_config& cfg) { return cfg.pcie ? 0u : cfg.max_latency; }

constexpr std::uint8_t pci_get_min_grant(const pci_config& cfg) { return cfg.pcie ? 0u : cfg.min_grant; }

enum pci_cap_id : std::uint8_t {
    PCI_CAPABILITY_PM = 0x01,
    PCI_CAPABILITY_MSI = 0x05,
    PCI_CAPABILITY_VENDOR = 0x09,
    PCI_CAPABILITY_PCIE = 0x10,
    PCI_CAPABILITY_MSIX = 0x11,
};

enum pcicap_pm_caps : std::uint16_t {
    PCI_PM_CAP_VER_1_1 = 2 << 0,
    PCI_PM_CAP_VER_1_2 = 3 << 0,
    PCI_PM_CAP_PME_CLOCK = bit_set(3),
    PCI_PM_CAP_DSI = bit_set(5),
    PCI_PM_CAP_AUX_POWER = bit_mask(3, 6),
    PCI_PM_CAP_CAP_D1 = bit_set(9),
    PCI_PM_CAP_CAP_D2 = bit_set(10),
    PCI_PM_CAP_DME_D0 = bit_set(11),
    PCI_PM_CAP_DME_D1 = bit_set(12),
    PCI_PM_CAP_DME_D2 = bit_set(13),
    PCI_PM_CAP_DME_D3H = bit_set(14),
    PCI_PM_CAP_DME_D3C = bit_set(15),
};

enum pcicap_pm_control : std::uint32_t {
    PCI_PM_CTRL_PSTATE_D0 = 0,
    PCI_PM_CTRL_PSTATE_D1 = 1,
    PCI_PM_CTRL_PSTATE_D2 = 2,
    PCI_PM_CTRL_PSTATE_D3H = 3,
    PCI_PM_CTRL_PME_ENABLE = bit_set(8),
    PCI_PM_CTRL_DATA_SEL = bit_mask(4, 9),
    PCI_PM_CTRL_DATA_SCALE = bit_mask(2, 13),
    PCI_PM_CTRL_PME = bit_set(15),
};

enum pcicap_msi_control : std::uint16_t {
    PCI_MSI_ENABLE = bit_set(0),
    PCI_MSI_QMASK = bit_mask(3, 1),
    PCI_MSI_QMASK1 = 0 << 1,
    PCI_MSI_QMASK2 = 1 << 1,
    PCI_MSI_QMASK4 = 2 << 1,
    PCI_MSI_QMASK8 = 3 << 1,
    PCI_MSI_QMASK16 = 4 << 1,
    PCI_MSI_QMASK32 = 5 << 1,
    PCI_MSI_QSIZE = bit_mask(3, 4),
    PCI_MSI_64BIT = bit_set(7),
    PCI_MSI_VECTOR = bit_set(8),
};

enum pcicap_msix_control : std::uint16_t {
    PCI_MSIX_ENABLE = bit_set(15),
    PCI_MSIX_ALL_MASKED = bit_set(14),
    PCI_MSIX_TABLE_SIZE_MASK = bit_mask(11),
};

enum pcicap_msix_table : std::uint32_t {
    PCI_MSIX_MASKED = bit_set(0),
    PCI_MSIX_BIR_MASK = bit_mask(3),
};

enum pcicap_exp_flags : std::uint16_t {
    PCI_EXP_V2 = 1,
    PCI_EXP_V3 = 2,
    PCI_EXP_V4 = 3,
    PCI_EXP_V5 = 4,
    PCI_EXP_V6 = 5,
    PCI_EXP_TYPE_ENDPOINT = 0x0 << 4,
    PCI_EXP_TYPE_LEG_END = 0x1 << 4,
    PCI_EXP_TYPE_ROOT_PORT = 0x4 << 4,
    PCI_EXP_TYPE_UPSTREAM = 0x5 << 4,
    PCI_EXP_TYPE_DOWNSTREAM = 0x6 << 4,
    PCI_EXP_TYPE_PCI_BRIDGE = 0x7 << 4,
    PCI_EXP_TYPE_PCIE_BRIDGE = 0x8 << 4,
    PCI_EXP_TYPE_RC_END = 0x9 << 4,
    PCI_EXP_TYPE_RC_EC = 0xa << 4,
    PCI_EXP_EXT_SLOT = bit_set(8),
};

enum pcicap_exp_devcap : std::uint32_t {
    PCI_EXP_DEVCAP_MAX_PAYLOAD_128 = 0,
    PCI_EXP_DEVCAP_MAX_PAYLOAD_256 = 1,
    PCI_EXP_DEVCAP_MAX_PAYLOAD_512 = 2,
    PCI_EXP_DEVCAP_MAX_PAYLOAD_1024 = 3,
    PCI_EXP_DEVCAP_MAX_PAYLOAD_2048 = 4,
    PCI_EXP_DEVCAP_MAX_PAYLOAD_4096 = 5,
    PCI_EXP_DEVCAP_PHANTOM_BITS = 3 << 3,
    PCI_EXP_DEVCAP_EXT_TAG = bit_set(5),
    PCI_EXP_DEVCAP_L0S_64NS = 0 << 6,
    PCI_EXP_DEVCAP_L0S_128NS = 1 << 6,
    PCI_EXP_DEVCAP_L0S_256NS = 2 << 6,
    PCI_EXP_DEVCAP_L0S_512NS = 3 << 6,
    PCI_EXP_DEVCAP_L0S_1US = 4 << 6,
    PCI_EXP_DEVCAP_L0S_2US = 5 << 6,
    PCI_EXP_DEVCAP_L0S_4US = 6 << 6,
    PCI_EXP_DEVCAP_L0S_UNLIMITED = 7 << 6,
    PCI_EXP_DEVCAP_L1_1US = 0 << 9,
    PCI_EXP_DEVCAP_L1_2US = 1 << 9,
    PCI_EXP_DEVCAP_L1_4US = 2 << 9,
    PCI_EXP_DEVCAP_L1_8US = 3 << 9,
    PCI_EXP_DEVCAP_L1_16US = 4 << 9,
    PCI_EXP_DEVCAP_L1_32US = 5 << 9,
    PCI_EXP_DEVCAP_L1_64US = 6 << 9,
    PCI_EXP_DEVCAP_L1_UNLIMITED = 7 << 9,
    PCI_EXP_DEVCAP_RBE = bit_set(15),
};

enum pcicap_exp_devcap2 : std::uint32_t {
    PCI_EXP_DEVCAP2_CTR_A = bit_set(0),
    PCI_EXP_DEVCAP2_CTR_B = bit_set(1),
    PCI_EXP_DEVCAP2_CTR_C = bit_set(2),
    PCI_EXP_DEVCAP2_CTR_D = bit_set(3),
    PCI_EXP_DEVCAP2_CTDS = bit_set(4),
    PCI_EXP_DEVCAP2_ARI = bit_set(5),
    PCI_EXP_DEVCAP2_ATOMIC_ROUTE = bit_set(6),
    PCI_EXP_DEVCAP2_ATOMIC_OP32 = bit_set(7),
    PCI_EXP_DEVCAP2_ATOMIC_OP64 = bit_set(8),
    PCI_EXP_DEVCAP2_ATOMIC_CAS128 = bit_set(9),
    PCI_EXP_DEVCAP2_LTR = bit_set(11),
    PCI_EXP_DEVCAP2_TPH = 1 << 12,
    PCI_EXP_DEVCAP2_ETPH = 3 << 12,
    PCI_EXP_DEVCAP2_EXT_FMT = bit_set(20),
    PCI_EXP_DEVCAP2_TLP_PREFIX = bit_set(21),
};

enum pcicap_exp_devctl : std::uint16_t {
    PCI_EXP_DEVCTL_CERE = bit_set(0),
    PCI_EXP_DEVCTL_NFERE = bit_set(1),
    PCI_EXP_DEVCTL_FERE = bit_set(2),
    PCI_EXP_DEVCTL_URRE = bit_set(3),
    PCI_EXP_DEVCTL_RELAX = bit_set(4),
    PCI_EXP_DEVCTL_MAX_PAYLOAD_128 = 0 << 5,
    PCI_EXP_DEVCTL_MAX_PAYLOAD_256 = 1 << 5,
    PCI_EXP_DEVCTL_MAX_PAYLOAD_512 = 2 << 5,
    PCI_EXP_DEVCTL_MAX_PAYLOAD_1024 = 3 << 5,
    PCI_EXP_DEVCTL_MAX_PAYLOAD_2048 = 4 << 5,
    PCI_EXP_DEVCTL_MAX_PAYLOAD_4096 = 5 << 5,
    PCI_EXP_DEVCTL_EXT_TAG = bit_set(8),
    PCI_EXP_DEVCTL_PHANTOM = bit_set(9),
    PCI_EXP_DEVCTL_AUX_PME = bit_set(10),
    PCI_EXP_DEVCTL_NO_SNOOP = bit_set(11),
    PCI_EXP_DEVCTL_MAX_READ_128 = 0 << 12,
    PCI_EXP_DEVCTL_MAX_READ_256 = 1 << 12,
    PCI_EXP_DEVCTL_MAX_READ_512 = 2 << 12,
    PCI_EXP_DEVCTL_MAX_READ_1024 = 3 << 12,
    PCI_EXP_DEVCTL_MAX_READ_2048 = 4 << 12,
    PCI_EXP_DEVCTL_MAX_READ_4096 = 5 << 12,
};

enum pcicap_exp_devctl2 : std::uint16_t {
    PCI_EXP_DEVCTL2_CTD = bit_set(4),
    PCI_EXP_DEVCTL2_ARI = bit_set(5),
    PCI_EXP_DEVCTL2_ATOMIC_RE = bit_set(6),
    PCI_EXP_DEVCTL2_ATOMIC_EB = bit_set(7),
    PCI_EXP_DEVCTL2_IDO_RE = bit_set(8),
    PCI_EXP_DEVCTL2_IDO_CE = bit_set(9),
    PCI_EXP_DEVCTL2_LTR = bit_set(10),
    PCI_EXP_DEVCTL2_E2E_PFXBLK = bit_set(15),
};

enum pcicap_exp_devsts : std::uint16_t {
    PCI_EXP_DEVSTS_CED = bit_set(0),
    PCI_EXP_DEVSTS_NFED = bit_set(1),
    PCI_EXP_DEVSTS_FED = bit_set(2),
    PCI_EXP_DEVSTS_URD = bit_set(3),
    PCI_EXP_DEVSTS_RW1C = PCI_EXP_DEVSTS_CED | PCI_EXP_DEVSTS_NFED | PCI_EXP_DEVSTS_FED | PCI_EXP_DEVSTS_URD,
    PCI_EXP_DEVSTS_AUX_POWER = bit_set(4),
    PCI_EXP_DEVSTS_TX_PENDING = bit_set(5),
};

enum pcicap_exp_linkcap : std::uint32_t {
    PCI_EXP_LINKCAP_MLS_2_5G = 1 << 0,
    PCI_EXP_LINKCAP_MLS_5G = 2 << 0,
    PCI_EXP_LINKCAP_MLS_8G = 3 << 0,
    PCI_EXP_LINKCAP_MLS_16G = 4 << 0,
    PCI_EXP_LINKCAP_MLS_32G = 5 << 0,
    PCI_EXP_LINKCAP_MLS_64G = 6 << 0,
    PCI_EXP_LINKCAP_MLW_X1 = 1 << 4,
    PCI_EXP_LINKCAP_MLW_X2 = 2 << 4,
    PCI_EXP_LINKCAP_MLW_X4 = 4 << 4,
    PCI_EXP_LINKCAP_MLW_X8 = 8 << 4,
    PCI_EXP_LINKCAP_MLW_X16 = 16 << 4,
    PCI_EXP_LINKCAP_MLW_X32 = 32 << 4,
    PCI_EXP_LINKCAP_ASPM_NONE = 0 << 10,
    PCI_EXP_LINKCAP_ASPM_L0S = 1 << 10,
    PCI_EXP_LINKCAP_ASPM_L1 = 2 << 10,
    PCI_EXP_LINKCAP_ASPM_L0S_L1 = 3 << 10,
    PCI_EXP_LINKCAP_CLKPM = bit_set(18),
    PCI_EXP_LINKCAP_SDERC = bit_set(19),
    PCI_EXP_LINKCAP_DLLLARC = bit_set(20),
    PCI_EXP_LINKCAP_LBNC = bit_set(21),
    PCI_EXP_LINKCAP_ASPM_OC = bit_set(22),
    PCI_EXP_LINKCAP_PN_SHIFT = 24,
};

enum pcicap_exp_linkcap2 : std::uint32_t {
    PCI_EXP_LINKCAP2_SLS_2_5G = 1 << 1,
    PCI_EXP_LINKCAP2_SLS_5G = 2 << 1,
    PCI_EXP_LINKCAP2_SLS_8G = 3 << 1,
    PCI_EXP_LINKCAP2_SLS_16G = 4 << 1,
    PCI_EXP_LINKCAP2_SLS_32G = 5 << 1,
    PCI_EXP_LINKCAP2_SLS_64G = 6 << 1,
    PCI_EXP_LINKCAP2_CROSSLINK = bit_set(8),
};

enum pcicap_exp_linkctl : std::uint16_t {
    PCI_EXP_LINKCTL_ASPM_L0S = 1 << 0,
    PCI_EXP_LINKCTL_ASPM_L1 = 2 << 0,
    PCI_EXP_LINKCTL_RCB = bit_set(3),
    PCI_EXP_LINKCTL_LD = bit_set(4),
    PCI_EXP_LINKCTL_RL = bit_set(5),
    PCI_EXP_LINKCTL_CCC = bit_set(6),
    PCI_EXP_LINKCTL_ES = bit_set(7),
    PCI_EXP_LINKCTL_CLKREQ_EN = bit_set(8),
    PCI_EXP_LINKCTL_HAWD = bit_set(9),
    PCI_EXP_LINKCTL_LBMIE = bit_set(10),
    PCI_EXP_LINKCTL_LABIE = bit_set(11),
};

enum pcicap_exp_linkctl2 : std::uint16_t {
    PCI_EXP_LINKCTL2_TLS_2_5G = 1 << 0,
    PCI_EXP_LINKCTL2_TLS_5G = 2 << 0,
    PCI_EXP_LINKCTL2_TLS_8G = 3 << 0,
    PCI_EXP_LINKCTL2_TLS_16G = 4 << 0,
    PCI_EXP_LINKCTL2_TLS_32G = 5 << 0,
    PCI_EXP_LINKCTL2_TLS_64G = 6 << 0,
    PCI_EXP_LINKCTL2_ENTER_COMP = bit_set(4),
    PCI_EXP_LINKCTL2_HASD = bit_set(5),
    PCI_EXP_LINKCTL2_SD = bit_set(6),
    PCI_EXP_LINKCTL2_ENTER_MODCOMP = bit_set(10),
    PCI_EXP_LINKCTL2_COMP_SOS = bit_set(11),
};

enum pcicap_exp_linksts : std::uint16_t {
    PCI_EXP_LINKSTS_CLS_2_5G = 1 << 0,
    PCI_EXP_LINKSTS_CLS_5G = 2 << 0,
    PCI_EXP_LINKSTS_CLS_8G = 3 << 0,
    PCI_EXP_LINKSTS_CLS_16G = 4 << 0,
    PCI_EXP_LINKSTS_CLS_32G = 5 << 0,
    PCI_EXP_LINKSTS_CLS_64G = 6 << 0,
    PCI_EXP_LINKSTS_NLW_X1 = 1 << 4,
    PCI_EXP_LINKSTS_NLW_X2 = 2 << 4,
    PCI_EXP_LINKSTS_NLW_X4 = 4 << 4,
    PCI_EXP_LINKSTS_NLW_X8 = 8 << 4,
    PCI_EXP_LINKSTS_NLW_X16 = 16 << 4,
    PCI_EXP_LINKSTS_NLW_X32 = 32 << 4,
    PCI_EXP_LINKSTS_LT = bit_set(11),
    PCI_EXP_LINKSTS_SLC = bit_set(12),
    PCI_EXP_LINKSTS_DLLLA = bit_set(13),
    PCI_EXP_LINKSTS_LBMS = bit_set(14),
    PCI_EXP_LINKSTS_LABS = bit_set(15),
};

enum pcicap_exp_linksts2 : std::uint16_t {
    PCI_EXP_LINKSTS2_CDL = bit_set(0),
    PCI_EXP_LINKSTS2_EQC = bit_set(1),
    PCI_EXP_LINKSTS2_EP1S = bit_set(2),
    PCI_EXP_LINKSTS2_EP2S = bit_set(3),
    PCI_EXP_LINKSTS2_EP3S = bit_set(4),
    PCI_EXP_LINKSTS2_LER = bit_set(5),
};

class pci_initiator_socket;
class pci_target_socket;
class pci_initiator_stub;
class pci_target_stub;
class pci_initiator;
class pci_target;

class pci_fw_transport_if : public sc_core::sc_interface {
public:
    using protocol_types = pci_payload;

    virtual void pci_transport(pci_payload& tx) = 0;
    virtual void pci_message_transport(pci_message& msg, sc_core::sc_time&) { msg.status = message_status::unsupported; }
    virtual bool pci_get_dmi_ptr(const pci_payload& tx, tlm::tlm_dmi& dmi) = 0;
};

class pci_bw_transport_if : public sc_core::sc_interface {
public:
    using protocol_types = pci_payload;

    virtual void pci_message_transport(pci_message& msg, sc_core::sc_time&) { msg.status = message_status::unsupported; }
    virtual void pci_bar_map(const pci_bar& bar) = 0;
    virtual void pci_bar_unmap(int barno) = 0;
    virtual void* pci_dma_ptr(pci_access rw, std::uint64_t addr, std::uint64_t size) = 0;
    virtual bool pci_dma_read(std::uint64_t addr, std::uint64_t size, void* data) = 0;
    virtual bool pci_dma_write(std::uint64_t addr, std::uint64_t size, const void* data) = 0;
    virtual void pci_interrupt(pci_irq irq, bool state) = 0;
    virtual void pci_dmi_invalidate(int bar, std::uint64_t start, std::uint64_t end) = 0;
};

using pci_base_initiator_socket_b =
    tlm::tlm_base_initiator_socket<1, pci_fw_transport_if, pci_bw_transport_if, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;

using pci_base_target_socket_b = tlm::tlm_base_target_socket<1, pci_fw_transport_if, pci_bw_transport_if>;

class pci_base_initiator_socket : public pci_base_initiator_socket_b {
private:
    pci_target_stub* m_stub = nullptr;

public:
    pci_base_initiator_socket(const char* nm, unsigned int = 0);
    ~pci_base_initiator_socket() override;
    const char* kind() const override { return "scc::pci_base_initiator_socket"; }

#if SYSTEMC_VERSION >= 20171012 // SystemC 2.3.2
    auto get_protocol_types() const -> decltype(std::declval<const pci_base_initiator_socket_b&>().get_protocol_types()) override {
        return typeid(pci_payload);
    }
#endif
    bool is_bound() const {
        const auto& port = get_base_port();
        return const_cast<sc_core::sc_port_b<pci_fw_transport_if>&>(port).bind_count();
    }

    bool is_stubbed() const { return m_stub != nullptr; }
    void stub();
};

class pci_base_target_socket : public pci_base_target_socket_b {
private:
    pci_initiator_stub* m_stub = nullptr;

public:
    pci_base_target_socket(const char* nm, unsigned int = 0);
    ~pci_base_target_socket() override;
    const char* kind() const override { return "scc::pci_base_target_socket"; }

#if SYSTEMC_VERSION >= 20171012 // SystemC 2.3.2
    auto get_protocol_types() const -> decltype(std::declval<const pci_base_target_socket_b&>().get_protocol_types()) override {
        return typeid(pci_payload);
    }
#endif
    bool is_bound() const {
        const auto& port = get_base_port();
        return const_cast<sc_core::sc_port_b<pci_bw_transport_if>&>(port).bind_count();
    }

    bool is_stubbed() const { return m_stub != nullptr; }
    void stub();
};

using pci_base_initiator_array = sc_core::sc_vector<pci_base_initiator_socket>;

using pci_base_target_array = sc_core::sc_vector<pci_base_target_socket>;

class pci_initiator_socket : public pci_base_initiator_socket {
private:
    pci_initiator* m_initiator;

    struct pci_bw_transport : pci_bw_transport_if {
        pci_initiator_socket* socket;
        pci_bw_transport(pci_initiator_socket* sock);

        ~pci_bw_transport() override;
        void pci_message_transport(pci_message&, sc_core::sc_time&) override;
        void pci_bar_map(const pci_bar& bar) override;
        void pci_bar_unmap(int barno) override;
        void* pci_dma_ptr(pci_access rw, std::uint64_t addr, std::uint64_t sz) override;
        bool pci_dma_read(std::uint64_t addr, std::uint64_t sz, void* data) override;
        bool pci_dma_write(std::uint64_t addr, std::uint64_t sz, const void* p) override;
        void pci_interrupt(pci_irq irq, bool state) override;
        void pci_dmi_invalidate(int bar, std::uint64_t start, std::uint64_t end) override;
    } m_transport;

public:
    pci_initiator_socket(const char* nm, unsigned int as = 0);
    ~pci_initiator_socket() override;
    const char* kind() const override { return "scc::pci_initiator_socket"; }

    void transport(pci_payload& tx);
    void transport_message(pci_message&, sc_core::sc_time&);
};

class pci_target_socket : public pci_base_target_socket {
private:
    pci_target* m_target;

    struct pci_fw_transport : pci_fw_transport_if {
        pci_target_socket* socket;
        pci_fw_transport(pci_target_socket* s);
        ~pci_fw_transport() override;
        void pci_message_transport(pci_message&, sc_core::sc_time&) override;
        void pci_transport(pci_payload& tx) override;
        bool pci_get_dmi_ptr(const pci_payload& tx, tlm::tlm_dmi& dmi) override;
    } m_transport;

public:
    cci::cci_param<bool> allow_dmi;

    pci_target_socket(const char* nm, unsigned int as = 0);
    ~pci_target_socket() override;
    const char* kind() const override { return "scc::pci_target_socket"; }
};

constexpr std::size_t pci_devno(std::size_t dev, std::size_t fn = 0) { return (dev & 31u) << 3 | (fn & 7u); }

using pci_initiator_array = sc_core::sc_vector<pci_initiator_socket>;

using pci_target_array = sc_core::sc_vector<pci_target_socket>;

class pci_initiator_stub : private pci_bw_transport_if {
private:
    void pci_bar_map(const pci_bar& bar) override;
    void pci_bar_unmap(int barno) override;
    void* pci_dma_ptr(pci_access rw, std::uint64_t addr, std::uint64_t size) override;
    bool pci_dma_read(std::uint64_t addr, std::uint64_t size, void* data) override;
    bool pci_dma_write(std::uint64_t addr, std::uint64_t size, const void* data) override;
    void pci_interrupt(pci_irq irq, bool state) override;
    void pci_dmi_invalidate(int bar, std::uint64_t start, std::uint64_t end) override;

public:
    pci_base_initiator_socket pci_out;
    pci_initiator_stub(const char* name);
    ~pci_initiator_stub() override = default;
};

class pci_target_stub : private pci_fw_transport_if {
private:
    void pci_transport(pci_payload& tx) override;
    bool pci_get_dmi_ptr(const pci_payload& tx, tlm::tlm_dmi& dmi) override;

public:
    pci_base_target_socket pci_in;
    pci_target_stub(const char* name);
    ~pci_target_stub() override = default;
};

class pci_initiator {
public:
    friend class pci_initiator_socket;

    using pci_initiator_sockets = std::vector<pci_initiator_socket*>;

    SCC_NODISCARD const pci_initiator_sockets& get_pci_initiator_sockets() const { return m_sockets; }

    pci_initiator() = default;
    virtual ~pci_initiator() = default;
    pci_initiator(pci_initiator&&) = delete;
    pci_initiator(const pci_initiator&) = delete;

    virtual void pci_receive_message(const pci_initiator_socket&, pci_message& msg, sc_core::sc_time&) {
        msg.status = message_status::unsupported;
    }
    virtual void pci_bar_map(const pci_initiator_socket& socket, const pci_bar& bar) = 0;

    virtual void pci_bar_unmap(const pci_initiator_socket& socket, int barno) = 0;

    virtual void* pci_dma_ptr(const pci_initiator_socket& socket, pci_access rw, std::uint64_t addr, std::uint64_t size) = 0;

    virtual bool pci_dma_read(const pci_initiator_socket& socket, std::uint64_t addr, std::uint64_t size, void* data) = 0;

    virtual bool pci_dma_write(const pci_initiator_socket& socket, std::uint64_t addr, std::uint64_t size, const void* data) = 0;

    virtual void pci_interrupt(const pci_initiator_socket& socket, pci_irq irq, bool state) = 0;

    virtual void pci_dmi_invalidate(const pci_initiator_socket& socket, int bar, std::uint64_t start, std::uint64_t end) = 0;

private:
    pci_initiator_sockets m_sockets;
};

class pci_target {
public:
    friend class pci_target_socket;

    using pci_target_sockets = std::vector<pci_target_socket*>;

    pci_target_sockets& get_pci_target_sockets() { return m_sockets; }
    SCC_NODISCARD const pci_target_sockets& get_pci_target_sockets() const { return m_sockets; }

    pci_target() = default;
    virtual ~pci_target() = default;
    pci_target(pci_target&&) = delete;
    pci_target(const pci_target&) = delete;

    virtual void pci_receive_message(const pci_target_socket&, pci_message& msg, sc_core::sc_time&) {
        msg.status = message_status::unsupported;
    }
    /** Send through one explicitly selected upstream link; never broadcast implicitly. */
    void pci_send_message(const pci_target_socket&, pci_message&, sc_core::sc_time&);
    virtual void pci_transport(const pci_target_socket&, pci_payload&) = 0;
    virtual bool pci_get_dmi_ptr(const pci_target_socket&, const pci_payload&, tlm::tlm_dmi&) = 0;

protected:
    virtual void pci_bar_map(const pci_bar& bar);
    virtual void pci_bar_unmap(int barno);
    virtual void* pci_dma_ptr(pci_access rw, std::uint64_t addr, std::uint64_t size);
    virtual bool pci_dma_read(std::uint64_t addr, std::uint64_t size, void* data);
    virtual bool pci_dma_write(std::uint64_t addr, std::uint64_t size, const void* data);
    virtual void pci_interrupt(pci_irq irq, bool state);

private:
    pci_target_sockets m_sockets;
};

void pci_stub(const sc_core::sc_object& obj, const std::string& port);
void pci_stub(const sc_core::sc_object& obj, const std::string& port, std::size_t idx);

void pci_bind(const sc_core::sc_object& obj1, const std::string& port1, const sc_core::sc_object& obj2, const std::string& port2);
void pci_bind(const sc_core::sc_object& obj1, const std::string& port1, const sc_core::sc_object& obj2, const std::string& port2,
              std::size_t idx2);
void pci_bind(const sc_core::sc_object& obj1, const std::string& port1, std::size_t idx1, const sc_core::sc_object& obj2,
              const std::string& port2);
void pci_bind(const sc_core::sc_object& obj1, const std::string& port1, std::size_t idx1, const sc_core::sc_object& obj2,
              const std::string& port2, std::size_t idx2);

} // namespace pci

#endif // SCC_PCI_PCI_H
