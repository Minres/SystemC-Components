#include "scc/utilities.h"
#include <sysc/kernel/sc_module_name.h>
#include <sysc/kernel/sc_time.h>
#include <systemc>
#include <tlm/scc/signal_initiator_mixin.h>

namespace scc {
using tlm_signal_bool_multi_out =
    tlm::scc::signal_initiator_mixin<tlm::scc::tlm_signal_initiator_socket<bool, tlm::scc::tlm_signal_baseprotocol_types<bool>, 0>>;

struct clk_rst_gen : public sc_core::sc_module {
    sc_core::sc_out<sc_core::sc_time> clk{"clk"};
#ifndef USE_TLM_SIGNAL
    sc_core::sc_out<bool> rst{"rst"};
#else
    tlm_signal_bool_multi_out rst{"rst"};
#endif
    cci::cci_param<sc_core::sc_time> clock_period{"clock_period", 0_ns};
    cci::cci_param<sc_core::sc_time> por_reset_delay{"por_reset_delay", 0_ns};
    cci::cci_param<bool> reset_active_level{"reset_active_level", true};
    cci::cci_param<unsigned> reset_length{"reset_length", 10};

    clk_rst_gen(sc_core::sc_module_name const& nm);

    clk_rst_gen(sc_core::sc_module_name const& nm, sc_core::sc_time const& clock_period);

    void trigger_reset(sc_core::sc_time const& delay = sc_core::SC_ZERO_TIME) { reset_trigger.notify(delay); }

private:
    sc_core::sc_event reset_trigger;
    void reset_thread() {
#ifndef USE_TLM_SIGNAL
        rst.write(!reset_active_level.get_value());
        wait(por_reset_delay.get_value());
        while(true) {
            rst.write(reset_active_level.get_value());
            wait(clock_period.get_value() * reset_length.get_value());
            rst.write(!reset_active_level.get_value());
            wait(reset_trigger);
        }
#else
        rst.write_now(!reset_active_level.get_value());
        wait(por_reset_delay.get_value());
        while(true) {
            rst.write_now(reset_active_level.get_value());
            wait(clock_period.get_value() * reset_length.get_value());
            rst.write_now(!reset_active_level.get_value());
            wait(reset_trigger);
        }
#endif
    }
};
} // namespace scc