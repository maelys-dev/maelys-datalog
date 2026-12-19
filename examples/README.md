# Using the engine

This directory contains application examples using Maelys Datalog. For examples
that implement extensions, see [the extension SDK](../sdk/README.md).

From the repository root:

```sh
make examples
```

The command builds and runs `build/examples/maelys_datalog_examples_check`.
Its macOS `.dSYM` bundle is generated there too. `BUILD_DIR` may select another
output directory; no executable or debug bundle belongs in this source directory.

The [temporal quota consumer example](temporal_quota.c) checks the difference
between a proposed action, a decision and a performed event, and prints complete
queried storage plans. See the v0.21.0 temporal quotas guide, kept with the project's documentation,
for installed-SDK commands and the FIFO counterexample. CMake's
`temporal_quota_consumer_contract` runs it with assertions enabled.

The [session sizing example](session_sizing.c) uses the public resource plan to
size a reference session for one policy. SMALL allows 64 facts per relation
and LARGE allows 256. Each session can reserve fewer input or derived facts
than the profile permits in total. Its input buffer has a separate capacity.
The CTest target `session_sizing_example` runs in both profiles. The same
checks run in [JavaScript](../bindings/javascript/test/session-sizing-example.mjs)
and [Python](../tests/python/test_session_sizing_example.py).
