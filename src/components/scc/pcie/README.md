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

Shared register, component, and TLM support lives in `details/`, in the
`scc::pcie::details` namespace.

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
update phase and refresh DMI latencies and clock/reset waiters. Clock periods
can be traced using SystemC's standard signal tracing.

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
Standard TLM sockets use their component's DMI settings.
The extracted property and broker implementations are no longer used.

Register initial values are configured with `<register>.reset_value`: a scalar
for a single register, or a CCI list for a register array. These parameters are
read and locked during construction. Runtime register storage remains writable,
and reset restores the configured initial values in every bank. For example,
preset `pcie.other_device.CONFIG_ARRAY.reset_value` to `[7, 8, 9]` before creating
the model to configure a three-element register array.

The unused extracted TLM probe, memory wrapper, and legacy TLM base socket
classes have been removed. The regression uses SCC routers and standard
`tlm_utils` sockets, with standard SystemC signals for clock periods.

`scc::pci::device` inherits directly from `scc::pcie::details::component`. Shared register
ownership, address-space dispatch, endian/latency settings, and register reset
handling are implemented by `component`; the former `peripheral` layer has been
removed.

`component` derives directly from `sc_core::sc_module`, with CCI configuration
and lifecycle hooks. The extracted command registry and
command handlers (`reset`, `mmap`, `clist`, `cinfo`, `abort`, and `version`) have
been removed; reset remains available through the reset signal and `reset()`.

The PCI host exposes `cfg_in` as `tlm_utils::simple_target_socket<host>` and
`mmio_in`/`io_in` as `sc_core::sc_vector` collections of those sockets. Each vector
has one port by default; the host constructor's `mmio_ports` and `io_ports`
arguments select their sizes. Bind each initialized port during elaboration.
These standard sockets use the component's DMI settings.

Components using standard target sockets register them with
`register_target_socket(socket, address_space)` during construction. Their
callbacks forward to `component::b_transport`, `component::transport_dbg`, and
`target_get_direct_mem_ptr`, passing the same address space. Component callbacks
handle transaction context, clock/reset waits, timing, exclusive accesses, and
DMI mapping/invalidation.

The obsolete custom TLM initiator/target sockets, their stubs, their width
adapter, and the separate TLM host base class are removed. `component` owns
process-local transaction context, timing, and the shared `allow_dmi` setting,
and manages the standard target sockets directly.
