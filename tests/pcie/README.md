# PCIe Catch2 regression

This suite ports all ten scenarios from gtest to native Catch2 assertions
and separate test cases. It uses SCC's shared `test_util` factory and runner.
The original GoogleTest suite is unchanged.

Each case schedules its checks in a SystemC thread, pulses reset, then pauses
simulation on completion. Fatal assertion exceptions return to the Catch2
runner. CCI presets are installed before the factory constructs the devices.
Local clock/reset helpers keep this directory independent of `pcie` sources.

From the enclosing project's root, with SCC tests enabled:

```sh
cmake --build build/Debug --target pcie
ctest --test-dir build/Debug/scc -R '^pcie:' --output-on-failure
```

The executable can also run all cases in one simulation session:

```sh
build/Debug/scc/tests/pcie/pcie '[pcie]'
```
