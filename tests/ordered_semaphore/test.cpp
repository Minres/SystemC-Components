#ifndef SC_INCLUDE_DYNAMIC_PROCESSES
#define SC_INCLUDE_DYNAMIC_PROCESSES
#endif
#include <catch2/catch_all.hpp>
#include <factory.h>
#include <limits>
#include <scc/ordered_semaphore.h>
#include <scc/utilities.h>
#include <systemc>

using namespace sc_core;

struct top : public sc_core::sc_module {
    top()
    : top("top") {}
    top(sc_module_name const& nm)
    : sc_core::sc_module(nm) {}
    scc::ordered_semaphore sem{"sem", 2};
    scc::ordered_semaphore_t<2> sem_t{"sem_t"};
};

factory::add<top> tb;

TEST_CASE("simple ordered_semaphore test", "[SCC][ordered_semaphore]") {

    auto& dut = factory::get<top>();
    auto run1 = sc_spawn([&dut]() {
        dut.sem.wait();
        dut.sem_t.wait();
        dut.sem.set_capacity(4);
        dut.sem_t.set_capacity(4); // should fail
        dut.sem_t.post();
        dut.sem.post();
    });

    sc_start(1_ns);
    REQUIRE(run1.terminated());
    REQUIRE(sc_report_handler::get_count(SC_ERROR) == 0);
    REQUIRE(sc_report_handler::get_count(SC_WARNING) == 1);

    const auto capacity = dut.sem.get_capacity();
    const auto value = dut.sem.get_value();
    const auto previous = sc_report_handler::set_actions(SC_ID_INVALID_SEMAPHORE_VALUE_, SC_THROW);
    REQUIRE_THROWS_AS(dut.sem.set_capacity(std::numeric_limits<unsigned>::max()), sc_report);
    sc_report_handler::set_actions(SC_ID_INVALID_SEMAPHORE_VALUE_, previous);
    REQUIRE(dut.sem.get_capacity() == capacity);
    REQUIRE(dut.sem.get_value() == value);
}

TEST_CASE("cycle scaling preserves large tick counts", "[SCC][time][regression]") {
    const sc_time::value_type cycles = (sc_time::value_type{1} << 53) + 1;
    REQUIRE(scc::cycles_to_time(sc_time::from_value(1), cycles).value() == cycles);
    REQUIRE_THROWS_AS(scc::cycles_to_time(sc_time::from_value(2), std::numeric_limits<sc_time::value_type>::max()), std::overflow_error);
}
