// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

#include "clk_rst_gen.h"

namespace scc {
#if IEEE_1666_SYSTEMC < 202301L
SC_HAS_PROCESS(clk_rst_gen);
#endif
clk_rst_gen::clk_rst_gen(sc_core::sc_module_name const& nm)
: clk_rst_gen(nm, sc_core::SC_ZERO_TIME) {}

clk_rst_gen::clk_rst_gen(sc_core::sc_module_name const& nm, sc_core::sc_time const& period)
: sc_core::sc_module(nm)
, clock_period("clock_period", period) {
    clk.initialize(clock_period.get_value());
    SC_THREAD(reset_thread);
}

} // namespace scc
