#include "testing.h"
#include <scc/configurer.h>

static void report_handler(const sc_core::sc_report& report, const sc_core::sc_actions& actions) {
    if (actions == SC_DO_NOTHING)
        return;
    if (report.get_severity() != SC_INFO)
        ADD_FAILURE() << report.what();
    sc_report_handler::default_handler(report, actions);
}

int sc_main(int argc, char* argv[]) {
    ::testing::InitGoogleTest(&argc, argv);
    scc::init_cci("PCIe test broker");
    sc_report_handler::set_handler(report_handler);
    return RUN_ALL_TESTS();
}
