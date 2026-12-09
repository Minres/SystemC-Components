<!--
SPDX-License-Identifier: Apache-2.0
Copyright 2026 MINRES Technologies GmbH
-->

# PCIe components

This directory contains the PCI/PCIe host and device models and the supporting
components needed by the `pcie_device.cpp` regression, extracted from VCML
2026.10.30, revision `9438bae76e93aabf7b524abc23fc07e391c847a7`.
The original copyright notices and Apache-2.0 license are retained in `LICENSE`.

The extraction changes `vcml` to `scc`, include paths to `scc/pcie/...`, and
`VCML_*` macros/constants to `SCC_PCIE_*`. The public PCI protocol headers are `pci/pci.h` and `pci/pci_ids.h`,
located in `src/interfaces/pci`. The protocol builds independently in
`scc::scc-interfaces`, using SystemC, CCI, and SCC reporting/utilities. The public models are
`scc::pci::host` and `scc::pci::device`. The `pcie` constructor option selects
PCI Express configuration addressing. Register, socket, clock/reset,
CCI configuration and logging support are included locally; unrelated protocol
implementations are excluded. Log messages use SCC's native reporting macros.

Component and TLM support lives in `details/`, in the
`scc::pcie::details` namespace. Registers use native `scc::sc_register<T>`
objects, usually with `scc::sc_register_w_storage<T>` providing their storage.
The extracted `reg<>`, `reg_base`, and `reg_bank` types have been removed.

Include the models with:

```cpp
#include <scc/pcie/device.h>
#include <scc/pcie/host.h>
```

BAR storage is supplied through standard TLM target sockets. Declare the BAR
size and flags, then bind its optional initiator socket:

```cpp
endpoint.pci_declare_bar(0, 0x1000, ::pci::PCI_BAR_MMIO);
endpoint.bar_out[0](memory_target);
```

`bar_out` contains six optional tagged initiator sockets, one for each BAR.
Transactions carry BAR-relative addresses; downstream response errors and
annotated delays propagate through the PCI access. Debug accesses use
`transport_dbg` without advancing time. Registers and MSI-X tables remain
handled internally before forwarding other accesses. A 64-bit BAR uses only
the socket for its lower slot. The former backing-pointer argument to
`pci_declare_bar` has been removed.

Prefetchable BARs forward DMI requests to the target and clip grants to the BAR
size. Downstream DMI invalidations reach the host using BAR-relative ranges.
DMI is disabled for BARs containing internal registers or MSI-X structures.

Component reset inputs use `tlm::scc::tlm_signal_bool_in`. Bind the reset
source's `rst` output directly to each component's `rst` input. The reset source
broadcasts `write(bool)` transitions and `pulse()` to all bound components.

Component `clk` inputs are `sc_core::sc_in<sc_core::sc_time>` ports. Bind them
to an `sc_core::sc_signal<sc_core::sc_time>` carrying the clock period, or to
the test clock helper's `clk` signal. For example, `device.clk(clock.clk)`.
`SC_ZERO_TIME` stops the clock. Signal updates take effect through SystemC's
update phase and wake clock/reset waiters. BAR DMI latencies come from the
downstream target. Clock periods can be traced using SystemC's standard signal
tracing.

The host's `irq_a` through `irq_d` outputs use
`tlm::scc::tlm_signal_bool_out`. Bind each to a compatible TLM signal target
socket; interrupt assertion/deassertion is sent with `write_now(bool)`.

Link against `scc::pcie`, or the existing `scc::components` target, which includes
it. C++17 is required. The build uses SystemC and SCC's reporting and utility
facilitiess.

The extracted GoogleTest regression is in `tests/pcie/pcie_device.cpp` in the SCC
repository. Its clock/reset helpers live in `tests/pcie/generic` and build only
with the test executable. It covers configuration registers, capability discovery, BAR mapping/unmapping, MSI,
MSI masking, MSI-X tables and pending bits, memory access, and DMI invalidation.
It is enabled with SCC's tests (`BUILD_SCC_LIB_ONLY=OFF`):

```sh
cmake -S . -B build -DBUILD_SCC_LIB_ONLY=OFF
cmake --build build --target scc-pcie-device-test
ctest --test-dir build/scc -R '^scc-pcie-device$' --output-on-failure
```

GoogleTest is found locally or fetched when the regression is enabled. Its
source checkout can be supplied with
`FETCHCONTENT_SOURCE_DIR_SCC_PCIE_GOOGLETEST`.

The commands above assume SCC is a subdirectory of the enclosing project.
For a standalone SCC build, use its build directory directly with CTest.

PCI socket array aliases (`pci_initiator_array`, `pci_target_array`, and their
base variants) are `sc_core::sc_vector` types. Set their size in the constructor
or with `init()` during elaboration; indexing no longer creates sockets. The
host creates 256 entries and treats unbound or stubbed entries as absent devices.
The indexed `pci_bind` and `pci_stub` helpers resolve vector elements directly.

Configuration settings use `cci::cci_param` and the application's CCI broker.
The host's `allow_dmi` parameter controls CPU DMI grants and cached DMA.
PCI target sockets retain their own `allow_dmi` parameter. The extracted
property and broker implementations are no longer used.

Register initial values are configured with `<register>.reset_value`. Each
array element is a separate native SCC register with its own scalar parameter.
For example, preset `pcie.other_device.CONFIG_ARRAY_1.reset_value` to `8` before
creating the model. The PCI BAR configuration registers use
`pci_bars_0.reset_value` through `pci_bars_5.reset_value`; the former list-valued
`pci_bars.reset_value` and `CONFIG_ARRAY.reset_value` parameters are removed.
Reset parameters are read and locked during construction and applied to storage
when the register is mapped. Reset restores those values without invoking
software read/write callbacks.

Derived devices declare native registers with the component as their reset
owner, then map them explicitly, for example:

```cpp
// Member declaration:
scc::sc_register_w_storage<std::uint32_t> control;

// Constructor initializer:
// , control("CONTROL", 0, *this)

// Constructor body:
add_register(control, 0x10, ::pci::PCI_AS_BAR0);
control.r.set_write_cb([](auto& reg, const auto& value) {
    reg = value; // Native callbacks explicitly commit writes.
    return true;
});
```

Internal model accesses use `control.v` (or `control.r.get()`/`put()`). The
optional arguments after the address space select read/write permissions and
synchronization before reads/writes. For a read-only register, pass
`::pci::PCI_ACCESS_READ`; masks alone do not reject prohibited accesses.

A non-owning `details::register_map` supplies address decoding, access
permissions, per-register byte ordering and partial-access staging. Debug
accesses bypass mapping permissions and use the register's native
`enableSideEffect` policy. BAR registers default to enabled side effects;
configuration registers disable them by default. Partial debug reads and writes
are supported even when side effects are disabled, and debug accesses do not
advance simulation time. Sideband information is passed explicitly to the
device's `receive`, `read` and `write` handlers. Unhandled accesses retain the
global-address-space fallback and then the device's MSI-X/BAR forwarding
behavior.

Generic CPU banking, strided arrays and the extracted register-policy API are
not provided by the new register map. Models needing banks select their own
native register storage and mappings; the PCIe regression demonstrates two
independent banks and restores both on reset.

The unused extracted TLM probe, memory wrapper, and legacy TLM base socket
classes have been removed. The regression uses SCC routers and standard
`tlm_utils` sockets, with standard SystemC signals for clock periods.

`scc::pcie::details::component` is a small `sc_core::sc_module` base providing
only `clk`, `rst`, clock-period monitoring, reset notification, clock/reset waits
and clock-cycle utilities. It contains no register banks, target sockets, DMI
caches, transaction context or annotated timing state.

`scc::pci::device` derives from that base and `scc::resetable`. It owns the native
register maps, endian setting and register reset domain. Its `receive` method
handles register dispatch before MSI-X and BAR forwarding. Register callbacks
use a transaction-local annotated delay; the device consumes that delay because
the PCI protocol has no delay return argument. Configuration-register accesses
likewise synchronize their explicit delay rather than shared process state.

`scc::pci::host` owns its CPU target callbacks, per-address-space serialization
and exclusive monitors, CPU DMI forwarding and the separate system-memory DMA
DMI cache. Annotated DMA time is tracked independently for each calling SystemC
process. Blocking accesses wait for a running clock and reset deassertion;
debug accesses do not wait. Reset invalidates upstream CPU DMI grants.

The generic native-register target used by the regression lives in
`tests/pcie/register_target.{h,cpp}` and is not installed with the library. It
supplies the test target's configurable read/write latency, CPU/debug callback
context (including nested debug calls), explicit memory DMI mappings and
clock-dependent DMI latency updates. The simulation harness still uses the
small clock/reset base.

Used parameter paths remain unchanged, including `device.endian`, native
register parameters, `host.allow_dmi` and PCI socket `allow_dmi`. Unused inherited
parameters have been removed from the production models: host `endian`, device
`allow_dmi`, and host/device `read_latency` and `write_latency`. The latter two
parameters now belong only to the generic regression target. The unused
component session hooks, generic transaction-accessor API, register-target DMI
mapping API and three-argument constructor have also been removed.

The PCI host exposes `cfg_in` as `tlm_utils::simple_target_socket<host>` and
`mmio_in`/`io_in` as `sc_core::sc_vector` collections of those sockets. Each vector
has one port by default; the host constructor's `mmio_ports` and `io_ports`
arguments select their sizes. Bind each initialized port during elaboration.
These standard sockets use the host's `allow_dmi` setting.

The host registers callbacks directly on its standard target sockets. Generic
register-target transport is confined to test support. The extracted command
registry, custom TLM sockets, separate TLM host base and `peripheral` layer remain
removed.

## PCIe messages

`pci/pci_message.h` defines an owning transaction-level `pci::pci_message` for
Msg and MsgD. The existing configuration/BAR payload and MSI/MSI-X DMA-write
paths are unchanged. Message status is local simulation delivery feedback, not
a PCIe Completion TLP.

### Transport

Both `scc::pci::host` and `scc::pci::device` provide optional standard TLM sockets:

- `message_in`: the application submits a message using blocking transport.
- `message_out`: received messages are delivered to the application.

Use `pci::pci_message_extension` for metadata and the generic payload's data
buffer for message bytes. The generic payload command is WRITE, including a
zero-byte Msg. Byte enables and streaming transfers are unsupported. Message
receivers can use `pci_message_from_tlm()` and `pci_message_complete()`.
`pci_message_transport()` creates a scoped generic payload/extension for a
blocking call and returns delivery status and updated metadata. Retain a copy
of `pci_message` when processing it after the callback returns; do not retain
the generic payload or its pointers.

Alternatively, call `host.send_message(message, delay)` or
`device.send_message(pci_socket, message, delay)`. The device overload without a
socket requires exactly one registered PCI target socket; multiple links require
an explicit selection. Upstream messages are never broadcast implicitly.

All delivery is synchronous and preserves the explicit delay annotation. Call
from an SC_THREAD when a recipient may wait. No queue, replay, implicit latency,
DMA quantum accounting, or blocking/nonblocking conversion is introduced.
`message_in` explicitly rejects nonblocking and debug requests, and denies DMI.
No pending messages exist to flush on reset; delivery during active reset or
with PCIe mode disabled returns `disabled`.

### Routing

The host models directly connected functions on bus zero. IDs are the existing
8-bit `(device << 3) | function` PCI socket indices, carried in a 16-bit field.

| Origin | Route | Behavior |
| --- | --- | --- |
| Host | ID | Deliver to the bound destination function |
| Host | Local | Deliver to the directly selected function (`destination_id`) |
| Host | Broadcast | Deliver one owning copy to every present function |
| Endpoint | Root / Local | Deliver to the host application |
| Endpoint | ID | Host routes to another directly connected function |

The host stamps upstream requester IDs from the actual source socket. Absent,
unbound, stubbed, or nonzero-bus destinations return `unroutable`. Unbound
application receive ports return `unsupported`. Address/gather routing,
endpoint-originated broadcast, and root-routed downstream sends are unsupported.
Broadcast returns the first failing recipient's status while continuing delivery;
already delivered messages cannot be rolled back. Broadcast latency annotations
accumulate in recipient order.

Descriptors preserve code, vendor ID/header, opaque message-specific header
words, requester/destination IDs, tag, traffic class, attributes, poison flag,
and data. Msg requires no data; MsgD requires 1–1024 DWORDs. Malformed format,
routing encoding, traffic class, attributes, or length returns `malformed`.

This is generic transport, not a byte-accurate TLP encoder or a switch/link model.
Message-code legality, per-code direction rules, capability-specific behavior
(PME/AER/ATS/etc.), and negotiated Max Payload Size policy belong to the message
handler. Unknown codes are preserved for that handler. No automatic translation
of legacy IRQ callbacks or MSI/MSI-X into Msg traffic is performed.

### Compatibility and tests

New PCI forward/backward callbacks have default unsupported implementations so
existing model subclasses continue to compile. Rebuild consumers: the virtual
interface extension changes ABI. Protocol definitions remain in `scc-interfaces`
and have no dependency on component headers. New headers are installed by the
existing PCI header installation rule.

The PCIe Catch2 target includes `messages_test.cpp`; filter with `[message]` for
message-specific tests. Existing BAR, DMA, configuration, and interrupt cases
remain in the same target.
