# Protocol v1 transport harness

The frozen contract is [protocol.md](../../planning/gui/protocol.md); control
shape is [schema.json](schema.json). This optional standalone directory does not
change the CLI target or require Qt. The C library is intended for the isolated
engine adapter in phase 05. The native mock and Python client are test fixtures;
neither runs Evolver commands nor supplies production GUI lifecycle code.

Native Windows uses the existing TDM-GCC 10.3.0 engine compiler. At repository root:

```powershell
cmake -S gui/protocol -B build-protocol -G 'MinGW Makefiles' '-DCMAKE_BUILD_TYPE=Release'
cmake --build build-protocol --parallel 2
ctest --test-dir build-protocol --output-on-failure
python gui/protocol/test_protocol.py build-protocol/bin/protocol-mock-engine.exe
```

Supported Unix/WSL, also at repository root:

```sh
cmake -S gui/protocol -B build-wsl-protocol -DCMAKE_BUILD_TYPE=Release
cmake --build build-wsl-protocol --parallel 2
ctest --test-dir build-wsl-protocol --output-on-failure
python3 gui/protocol/test_protocol.py build-wsl-protocol/bin/protocol-mock-engine
```

CMake >=3.21, C99 compiler and Python >=3.9 standard library are required for
development tests. No Python runtime is required for the shipped application.
cJSON is vendored and compiled with nesting limit 16; Winsock2 is linked only
on Windows. Network downloads are not needed to build or test.

The harness binds an ephemeral loopback listener, launches the native C fixture
with port/session/scenario arguments, and drains stdout/stderr on separate
threads. Scenarios `echo`, `hold`, `prompt`, `transcript` are launch-selected.
The C fixture fragments its encoded responses. Python supplies both normal and
malicious client messages; its mock-engine-output fixture supplies binary
snapshot frames and malformed control to the incremental client decoder.
Every socket/process wait is bounded, with a 60-second CTest deadline.

`evg_feed` accepts arbitrarily split/coalesced bytes. Its callback must copy any
retained bytes before returning, must not block indefinitely, and must validate
direction/session/sequence/state before handing input to the owner. Return zero
for terminal failure. Call `evg_tick` before/after reads and on monotonic timer
ticks, `evg_eof` at disconnect, and `evg_decoder_free` during cleanup. `evg_parse`
validates strict UTF-8/JSON, envelope, known families and required field types;
state-dependent checks belong to the adapter. Always delete the returned cJSON.
`evg_message`/`evg_add_uint` build envelopes; bound encoded output before writing.
Allocation/encoding failure is terminal and must never publish a partial frame.

[Coverage](coverage.csv) maps the gate to executable tests. A mock pass proves
transport behavior; it cannot prove real cancellation safe points, C recovery,
numerical state, Unicode file loading, graphgen output or production Qt routing.
Those gates stay with phases 05–09. Do not substitute these fixtures for them.
