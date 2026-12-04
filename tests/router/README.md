# scc::router unit tests

`scc::router<BUSWIDTH, TARGET_SOCKET_TYPE>` provides uniform-width TLM sockets.
It adds an optional upstream initiator base, decodes the transaction's starting
address, and subtracts the target base for remapped accesses. It forwards the
payload intact rather than splitting transfers at range boundaries. Unmapped
accesses either use the configured default target or return an address error.

Mappings can be configured by socket index or by names registered through
`bind_target()` or `set_target_name()`. Overlap validation can run on insertion
and always runs at the end of elaboration. A separate mutex for each target
serializes blocking calls to that target while allowing independent targets to
progress concurrently. AT behavior is selected with a router architecture factory.

The suite follows `tests/nu_router` and reuses the factory, SystemC/Catch2 entry
point, and `tests/common/router_test_helpers.h`. The fixture connects two upstream
initiators to four targets, including remapped, absolute, singleton, and
maximum-address ranges.

| Executable | Configuration |
| --- | --- |
| `router_unit_lt` | Default LT socket width (`scc::LT`, zero) |
| `router_unit_lt64` | 64-bit sockets, blocking/debug/DMI |
| `router_unit_crossbar` | 64-bit AT crossbar |
| `router_unit_xbar_lat` | 64-bit AT latency crossbar |
| `router_unit_hub` | 64-bit AT hub |

Coverage includes decoding boundaries and gaps; initiator bases and target
remapping; default and error routes; data, byte enables, streaming width,
extensions, status, and delay; debug byte counts; DMI grants and denial,
permissions, latency, upper clipping, pointer correspondence, invalidation,
and address limits; memory-map offsets, nested routers, and extension restoration;
named/numeric mapping, overlap checks, optional target sockets, and blocking
serialization. AT cases exercise readback, concurrent requests, response ownership,
immediate/asynchronous responses, explicit `END_RESP`, and payload reference counts.

```sh
cmake --build build/Debug --target router_unit_lt router_unit_lt64 router_unit_crossbar router_unit_xbar_lat router_unit_hub -j4
ctest --test-dir build/Debug/tests/router --output-on-failure
```

Use CTest so each test case gets a fresh SystemC process. A direct executable
invocation should select exactly one Catch2 test name. Tests use finite simulation
budgets, and CTest enforces a 20-second timeout per case. Regression tags identify
coverage and do not suppress failures.

Unknown target names and out-of-range indices are excluded: the current
implementation uses assertions or unchecked container access for those inputs.

Validation: all five executables build in the Debug configuration. All 76 CTest
cases pass: 26 for each LT width and eight for each of the three AT architectures.
