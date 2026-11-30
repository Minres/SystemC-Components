# CXS channel example

`cxs_channel` is a single-process loopback of the CXS packet and flit sockets in `src/interfaces/cxs/cxs_tlm.h`. It is built with the other examples when `USE_CWR_SYSTEMC` is off, `BUILD_SCC_LIB_ONLY` is off, and the compiler is not Clang and `CMAKE_CXX_CLANG_TIDY` is unset.

```text
isck -> cxs_transmitter -> cxs_channel -> cxs_receiver -> tsck
```

The testbench implements both the packet initiator (`isck`) and the packet target (`tsck`). Include the protocol as `<cxs/cxs_tlm.h>`.

## Build and run

From a SystemC-Components configure that builds examples (the OSCI SystemC preset builds, a Virtualizer configure does not):

```sh
cmake --build build/Release --target cxs_channel
./build/Release/examples/cxs-channel/cxs_channel
```

The executable returns the SystemC error count plus the warning count. Logging is initialized at `scc::log::DEBUG`, and a tracer named `cxs_tlm` is constructed before `sc_start()`.

Packet sizes exercised by `tests/cxs_tlm` are the set called out at the top of `sc_main.cpp`: 12, 16, 20, 32, 48, and 64 bytes, at phit widths 256, 512, and 1024. This example sends one empty blocking packet and one 16-byte non-blocking packet at phit width 256.

## Wiring

All three modules are instantiated with the same `PHITWIDTH` (`256` in this example). The transmitter default is 256. The channel and receiver defaults are 64. Sockets of different widths do not bind.

Required ports:

| Module | Ports |
| --- | --- |
| `cxs_transmitter<PHITWIDTH>` | `clk_i`, `rst_i`, packet target `tsck`, flit initiator `isck` |
| `cxs_channel<PHITWIDTH>` | `tx_clk_i`, `rx_clk_i`, flit target `tsck`, flit initiator `isck` |
| `cxs_receiver<PHITWIDTH>` | `clk_i`, `rst_i`, flit target `tsck`, packet initiator `isck` |

`tx.rst_i` and both channel clocks have to be bound. The channel's `start_of_simulation()` copies the period of `tx_clk_i` into `tx_clock_period` and the period of `rx_clk_i` into `rx_clock_period` when those CCI parameters are still zero. The example drives both channel clocks from the same `sc_clock` (`1 ns`) and holds `rst` high for 11 rising edges.

CCI parameters set by the example:

- `cxs_chan.channel_delay` is `100 ns`. Blocking transport adds that delay before forwarding. Non-blocking transport schedules the flit through a payload event queue at that delay when the corresponding clock period is zero, and otherwise aligns the exit to the next clock edge after the delay.
- `rx.max_credit` is `15`. The CCI parameter name is `max_credits`. The C++ member is `max_credit`. Values below 1 are rejected.

`tx.burst_len` is left at its default of 1. The transmitter waits until `available_credits` is at least `burst_len` before it starts a burst, then consumes one of those credits per flit.

## What the sockets carry

Packet sockets (`cxs_pkt_initiator_socket`, `cxs_pkt_target_socket`) carry `cxs_packet_payload` with command `CXS_PKT::DATA`. Flit sockets carry `cxs_flit_payload` with `CXS_CMD::FLIT`, `CREDIT`, or `CRDRTN`.

A non-blocking packet send uses phase `tlm::nw::REQUEST`. The transmitter queues the packet and returns `TLM_UPDATED` with phase `tlm::nw::CONFIRM`. On each clock, while reset is low and a full burst of credits is available, it packs queued packets into one flit:

- `BUCKET_SIZE` is `PHITWIDTH / 8 / CXSMAXPKTPERFLIT`. Both the transmitter and the receiver default `CXSMAXPKTPERFLIT` to 2, so a 256-bit phit has 16-byte buckets.
- `start` / `start_ptr` mark the bucket where a packet begins. `end` / `end_ptr` mark a packet that finishes in this flit. `end_ptr` is stored in 4-byte units.
- A packet that does not fit the remaining buckets stays pending and continues on the next flit.
- Finished packets are attached to the flit with `cxs_packet_extension`.

A non-blocking forward flit whose data is longer than `PHITWIDTH / 8` bytes is reported with `SCCERR` and is still scheduled. Credit returns travel on the backward path (`CXS_CMD::CREDIT` in the transmitter). The receiver, while reset is low and it still has credits, sends one credit per clock on `nb_transport_bw` and expects `TLM_UPDATED`. While `rst_i` is high the receiver reloads `available_credits` from `max_credit` and the transmitter clears credits and pending packets.

On a flit with `end` set, the receiver walks `cxs_packet_extension::packets` and calls `nb_transport_fw` on its packet initiator. It asserts that the target returns `TLM_UPDATED`. The example target accepts `REQUEST`, notifies `target_received_evt`, and returns `CONFIRM`.

Blocking transport does not use credits. The transmitter wraps the packet in one flit extension and calls `b_transport` on the channel. The channel adds `channel_delay`. The receiver forwards the first packet in the extension.
