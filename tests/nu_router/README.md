# nu_router unit tests

The LT fixture connects two upstream initiators (64 and 256 bits) to four downstream
targets (32, 64, 128, and 64 bits), covering remapped and absolute ranges, a singleton,
and a range ending at `UINT64_MAX`. The same fixture supports separate crossbar,
latency-crossbar, and hub executables. AT cases exercise immediate and asynchronous
target responses, explicit `END_RESP`, concurrent requests, and payload reference
counts after completion. Simulation runs have finite budgets and CTest cases have
wall-clock timeouts.

Build using an existing configured project build:

```sh
cmake --build build/Debug --target nu_router_unit_lt nu_router_unit_crossbar nu_router_unit_xbar_lat nu_router_unit_hub -j4
ctest --test-dir build/Debug/tests/nu_router --output-on-failure
```

Run through CTest so each Catch2 case gets its own process and SystemC simulation
context. To run one executable directly, pass exactly one test name. Running all
cases in one executable invocation shares factory objects and simulation state.

The `[regression]` tag identifies targeted regression coverage; it does not suppress
failures. The tests specify intended behavior and currently expose these defects:

- DMI for a decoded target also designated as the default omits the remapping base
  from returned bounds, despite remapping the request.
- Fallback DMI grants are clipped to the default target's unrelated mapped window,
  which can also cause unsigned underflow when subtracting an initiator base.
- Memory-map end addresses include the extension offset twice. Both a nonzero
  offset and an actual parent/child router hierarchy demonstrate this.

The suite also covers blocking/debug translation, payload metadata and extensions,
byte enables and streaming width, error/default routes, DMI grant denial, permissions,
latencies, upper clipping and pointer correspondence, invalidation, socket lifecycle,
tracing selection, and immediate/deferred overlap validation. Production sources
are left unchanged by the test implementation.

At implementation time, the Debug build completes and CTest reports 34 of 38
cases passing. Four cases fail on the three defects listed above (two cases cover
the memory-map offset). All 18 AT cases pass. The existing crossbar and latency
crossbar suites also pass; the existing hub `m-x-n` case reports 140 cycles against
its expected 240.
