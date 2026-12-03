# range_lut tests

`range_lut<T>` stores inclusive address ranges using a sorted map of begin/end
markers (one marker for a single byte). `size()` counts logical ranges.
`getEntry()` returns the configured sentinel for unmapped addresses. Overlap
checking is deferred to `validate()`; `addEntry()` only rejects an occupied base
boundary and address wraparound. Removal deletes the first range with a matching
value in address order.

The tests cover lookups, gaps, adjacent ranges, address limits, insertion errors,
overlap validation, successful removal, repeated values, clearing and reuse,
boundary iteration, nonintegral values, and text/stream output.

Build and run with an existing configured project build:

```sh
cmake --build build/Debug --target range_lut
ctest --test-dir build/Debug/tests/range_lut --output-on-failure
```

Two regression tests use Catch2's `[!shouldfail]` tag for existing defects:

- A zero-length range at address zero is accepted because unsigned subtraction
  wraps its end address to `UINT64_MAX`.
- `toString()` omits single-byte mappings.

Their assertions describe the desired behavior. Catch2 treats their current
failures as expected; remove the tag when fixing the corresponding defect.

Analysis also found that `removeEntry()` dereferences its iterator before checking
it against `end()`. Removing a missing value, including from an empty table, has
undefined behavior. Those calls are deliberately excluded from this suite until
the iterator check is fixed; a normal assertion or expected-failure tag cannot
safely contain undefined behavior. No production code is changed by these tests.
