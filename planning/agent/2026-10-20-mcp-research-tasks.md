# Evolver MCP server and research coordination: task cards

Prepared 2026-10-20 for [the plan](2026-10-20-mcp-research-plan.md). Each
`### Task N:` block is one session for one small-context agent. Extract a
block with:

```powershell
scripts/sdd/task-brief.ps1 -Task N -Plan planning/agent/2026-10-20-mcp-research-tasks.md -Workspace .sdd/mcp-research
```

The script appends the Global Constraints below to every brief. The
controller, implementer and reviewer prompts are in
[mcp-research-prompts.md](archive/mcp-research-prompts.md).

## Global Constraints

**Scope and branch.**

- Work on branch `mcp-research` (created from `main` by the controller). One
  card per session. One commit per card, using the card's commit message.
  Never push, merge, publish, install or uninstall.
- Do only what the card says. Do not refactor, reformat or rename outside
  it. If the card is wrong about an interface, stop and report NEEDS_CONTEXT
  with the path, symbol and diagnostic. Do not redesign an accepted decision
  (D-nnn or MR-n).

**Reading limits (small context).**

- Read the card's listed files only. Read in batches of at most 600 lines.
  Never read these files whole: `gui/actions.cpp`, `gui/shell.cpp`,
  `gui/fluid/generator.cpp`, `gui/fluid/designpanels.cpp`,
  `gui/fluid/designworkspace.cpp`, `gui/main.cpp`, `gui/CMakeLists.txt`,
  `src/*.c`. Find the place with `rg -n '<anchor>' <file>` and read about 80
  lines around it.
- Line numbers in cards refer to `main` at `e7d14256` and may have moved.
  Search for the quoted anchor text instead of trusting a line number.
- Keep tool output small: send build logs to a file and show errors and the
  last 40 lines. Preserve exit codes before filtering.

**Rules from the repository (do not break).**

- The engine is the only numerical authority (D-003). Numbers come from the
  state route or element pages, never from snapshot floats.
- Every model command goes through `Shell::dispatch` in the GUI, or through
  `Workspace::submit` in MCP code. Every Design change goes through
  `Shell::applyDesignEdit` in the GUI, or `Workspace::replaceDesign`.
- Protocol v1 is frozen. Only optional, additive fields and capability keys,
  documented in `planning/gui/protocol.md` and `gui/protocol/schema.json`.
- No new third-party dependency in shipped code. Python (`mcp` SDK 1.27.1,
  PyMuPDF, NumPy) is for development tools and tests only.
- C++17, Qt 6.8.3 APIs that also exist in Qt 6.4. Match the style of the
  surrounding file. List every new `.cpp` in `gui/CMakeLists.txt` (no glob).
- Source lists (Task 3). `EVOLVER_MCP_SOURCES` holds new files this plan
  creates that all three targets need (`gui/mcp/*`, `gui/fluid/orbit.cpp`,
  `gui/fluid/criticalfill.cpp`, `gui/fluid/topology.cpp`,
  `gui/research/*`); it is compiled into `evolver-gui`, `evolver-gui-unit`
  and `evolver-mcp`. `EVOLVER_MCP_HEADLESS_SOURCES` holds existing GUI
  sources that only `evolver-mcp` lacks. New GUI-only files (docks, panels,
  dialogs, verify routes) go in `evolver-gui`'s list. Never put an existing
  source into `EVOLVER_MCP_SOURCES`: `evolver-gui` already compiles it, and
  the symbols would be duplicated. If `evolver-gui-unit` lacks an existing
  source a test needs, add it to the unit target's own list.
- New `FluidDesign` JSON keys are written only when they differ from their
  default. Generated datafile bytes for existing designs must not change
  unless the card says so.
- Physics changes need a real-engine known-solution gate with its tolerance
  fixed at the first run, and a fresh CLI replay at 1e-12 relative energy.
- Real-window routes run off the desktop
  (`-qwindowgeometry 1400x900+-4000+-4000`). Never use the offscreen or
  minimal Qt platform or the mock engine for a real-graphics or real-engine
  check.
- The thesis PDF and cropped thesis figures are never committed (MR-17).

**Builds (PowerShell, repository root).**

Engine and CLI (TDM-GCC 10.3 on PATH, separate cache):

```powershell
cmake -S . -B build-native -G 'MinGW Makefiles' '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DEVOLVER_HEADLESS=ON' '-DEVOLVER_BUILD_ENGINE=ON' '-DEVOLVER_BUILD_GUI=OFF'
cmake --build build-native --parallel 2 *> build-native/build.log; $LASTEXITCODE
```

GUI, unit tests and `evolver-mcp` (Qt kit, separate cache):

```powershell
$env:PATH = "C:/Qt/Tools/mingw1310_64/bin;C:/Qt/6.8.3/mingw_64/bin;$env:PATH"
cmake -S . -B build-mcp-gui -G "MinGW Makefiles" "-DCMAKE_POLICY_VERSION_MINIMUM=3.5" "-DEVOLVER_BUILD_CLI=OFF" "-DEVOLVER_BUILD_GUI=ON" "-DEVOLVER_BUILD_MCP=ON" "-DCMAKE_BUILD_TYPE=Release" "-DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/mingw_64" "-DCMAKE_C_COMPILER=C:/Qt/Tools/mingw1310_64/bin/gcc.exe" "-DCMAKE_CXX_COMPILER=C:/Qt/Tools/mingw1310_64/bin/g++.exe" "-DCMAKE_MAKE_PROGRAM=C:/Qt/Tools/mingw1310_64/bin/mingw32-make.exe"
cmake --build build-mcp-gui --parallel 4 *> build-mcp-gui/build.log; $LASTEXITCODE
```

`-DEVOLVER_BUILD_MCP=ON` exists after Task 3. Unit tests:
`build-mcp-gui/gui/bin/evolver-gui-unit.exe <suiteName>` runs one suite while
iterating; `ctest --test-dir build-mcp-gui -R gui-unit --output-on-failure`
runs all of them before the commit. Tests use `UNIT_SUITE(name)` and
`u.check(condition, "message")` from `gui/tests/unit.h`.

CLI smoke after any `src/` change: `cmake -P scripts/smoke.cmake` with
`$env:EVOLVERPATH = "$PWD/fe;$PWD/doc"`.

**Status words for the report.** DONE, DONE_WITH_CONCERNS, NEEDS_CONTEXT,
BLOCKED. Write the report to `.sdd/mcp-research/task-N-report.md`: files
changed, checks run with their results, anything not run and why. A check
that was not run is NOT RUN, never PASS.

**Evidence.** Compact text only, under
`planning/agent/validation/<card or phase>/checks.txt`. Raw logs, transcripts
and captures stay in the build tree.

## Phase P0: scaffold and rules

### Task 1: Research project scaffold for the Veal 2026 replication

Tier B. Size: about 6 files, no code.

Read: plan sections 2.3, 6 and 8 (`planning/agent/2026-10-20-mcp-research-plan.md`).

Create:

- `research/README.md`: what `research/` is (one folder per project, shared
  `lib/` and `tools/`), the folder layout from plan section 6.1, and the rule
  that PDFs and cropped figures are never committed.
- `research/.gitignore`: `*/source/`, `*/runs/*` with `!*/runs/ledger.csv`,
  `*/figures/*/published.png`, `*/figures/*/page-*.png`.
- `research/veal-2026/README.md`: the thesis citation, what each chapter
  needs (plan 2.1), how to place the PDF at `source/`, and the run order
  (Tasks 46-50).
- `research/veal-2026/research.json`: `kind`, `format_version` 1, `id`,
  `title`, `source` (file and `"sha256": null`), the budget defaults, the
  assumptions A-01 to A-03 (plan 6.3), the discrepancies D-01 to D-04 (plan
  2.3, `status` `open`), and one target per row of plan section 8 with `id`,
  `chapter`, `figures`, `tool` (`evolver` or `matlab`), `what`, `published`
  (as structured values: `{"kind": "value", "value": 0.69}`,
  `{"kind": "interval", "low": .., "high": ..}`, or
  `{"kind": "text", "text": ".."}`), `gate` (`kind` from the plan's Gate
  column, `tolerance` from the plan or `null`, `fixed_at: null`), `variants`
  (`["published", "hydrostatic"]` for Chapter 3 targets, else `[]`),
  `result` (`data/results/<id>.result.json`), `status: "not_started"`,
  `review: null`, `trace: null`.
- Empty folders with a `.gitkeep`: `designs/`, `data/inputs/`,
  `data/results/`, `data/tables/`, `matlab/`, `figures/`, `reports/`,
  `runs/ledger.csv` (header line only: `run_id,time,target,kind,design_sha256,params,engine_build,schedule,coefficient,energy,converged,status,replay`).

Check: `py -3 -I -c "import json;d=json.load(open('research/veal-2026/research.json',encoding='utf-8'));print(len(d['targets']))"`
prints the number of rows in plan section 8 (27). `git diff --check`.

Done when: the JSON parses, every plan row is a target, and `git status`
shows no ignored file staged.

Commit: `docs(research): scaffold the Veal 2026 replication project`

### Task 2: Upkeep rules and the upkeep skill

Tier B. Size: 5 files, docs only.

Read: plan sections 3 (MR-4, MR-15) and 12; root `AGENTS.md`;
`planning/gui/release-checklist.md` (find the last numbered step).

Create:

- `gui/mcp/AGENTS.md`: purpose of `gui/mcp/`; the efficiency rules MR-4
  (a)-(i) as a checklist for writing a tool; "How to add a curated tool"
  (row in `gui/mcp/tools.csv`, handler in a `tools_<set>.cpp`, input and
  output schema, unit test, UI location, guide text); the upkeep rules of plan
  section 12; catalog versioning (AG-15).
- `gui/mcp/CLAUDE.md`: one line, `@AGENTS.md`.
- `.claude/skills/evolver-mcp-upkeep/SKILL.md`: front matter
  (`name: evolver-mcp-upkeep`, `description:` one sentence saying when to
  use it: when changing actions, the fluid design format, results, the
  protocol state or generator energies) and a short checklist that points to
  `gui/mcp/AGENTS.md`.

Modify:

- Root `AGENTS.md`: one bullet under "Start here" pointing to
  `gui/mcp/AGENTS.md` for MCP and agent automation, and to
  `research/README.md` for research projects.
- `planning/gui/release-checklist.md`: one step, "Run
  `gui/mcp/python/test_mcp.py` and the MCP routes listed in
  `gui/mcp/AGENTS.md`."

Check: every path named in the new files exists or is marked "(after Task
N)". `git diff --check`.

Commit: `docs(mcp): add MCP upkeep rules and skill`

## Phase P1: MCP core, headless

### Task 3: Build targets for the MCP server

Tier B. Size: 5 files.

Read: root `CMakeLists.txt` (small); `gui/CMakeLists.txt` lines 1-60 and the
lines around `rg -n "add_test|target_sources\(evolver-gui-unit" gui/CMakeLists.txt`
(first 5 hits only).

Modify root `CMakeLists.txt`: add
`option(EVOLVER_BUILD_MCP "Build the evolver-mcp server (needs EVOLVER_BUILD_GUI)" OFF)`
next to the other options.

Modify `gui/CMakeLists.txt` (append near the end, do not touch the long
lists):

```cmake
# MCP server sources (plan MR-1): compiled into evolver-gui, the unit tests
# and evolver-mcp. Headless-only sources are added to evolver-mcp alone.
set(EVOLVER_MCP_SOURCES mcp/version.cpp)
set(EVOLVER_MCP_HEADLESS_SOURCES)
target_sources(evolver-gui PRIVATE ${EVOLVER_MCP_SOURCES})
target_sources(evolver-gui-unit PRIVATE ${EVOLVER_MCP_SOURCES} tests/test_mcpversion.cpp)
if (EVOLVER_BUILD_MCP)
  add_executable(evolver-mcp mcp/app/main.cpp ${EVOLVER_MCP_SOURCES} ${EVOLVER_MCP_HEADLESS_SOURCES})
  target_compile_features(evolver-mcp PRIVATE cxx_std_17)
  target_include_directories(evolver-mcp PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
  target_link_libraries(evolver-mcp PRIVATE Qt6::Core Qt6::Network)
  target_compile_definitions(evolver-mcp PRIVATE CJSON_NESTING_LIMIT=16)
  set_target_properties(evolver-mcp PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/gui/bin")
  target_compile_options(evolver-mcp PRIVATE $<$<CXX_COMPILER_ID:GNU>:-Wall;-Wextra;-Wpedantic>)
endif ()
```

Later cards append to `EVOLVER_MCP_SOURCES` or
`EVOLVER_MCP_HEADLESS_SOURCES` by editing these two `set` lines only.

Create:

- `gui/mcp/version.h`: `namespace Mcp { QString serverVersion(); QString catalogVersion(); constexpr const char *ServerName = "evolver"; }`
- `gui/mcp/version.cpp`: server version `"0.1.0"`, catalog version
  `"1.0.0"`.
- `gui/mcp/app/main.cpp`: `QCoreApplication`; `--version` prints
  `evolver-mcp <server> catalog <catalog>` and exits 0; any other run prints
  "not implemented yet" to stderr and exits 2.
- `gui/tests/test_mcpversion.cpp`: suite `mcpVersion` checks both strings are
  non-empty semantic versions.

Check: configure and build `build-mcp-gui`;
`build-mcp-gui/gui/bin/evolver-mcp.exe --version`; unit suite `mcpVersion`;
full `ctest -R gui-unit`. Also configure once without `-DEVOLVER_BUILD_MCP=ON`
in a scratch build directory and confirm `evolver-gui` still configures.

Commit: `build(mcp): add evolver-mcp target and MCP source lists`

### Task 4: JSON-RPC framing

Tier A/B. Size: 3 files, about 250 lines.

Read: `gui/mcp/version.h`; `gui/tests/unit.h`.

Create `gui/mcp/jsonrpc.h`/`.cpp` with exactly this interface:

```cpp
namespace Mcp {
namespace ErrorCode { constexpr int Parse = -32700, InvalidRequest = -32600, MethodNotFound = -32601, InvalidParams = -32602, Internal = -32603; }
struct RpcMessage {
    enum Kind { Request, Notification, Response, Error, Invalid } kind = Invalid;
    QJsonValue id;                 // string or integer; Undefined for notifications
    QString method;
    QJsonObject params;
    QJsonValue result;
    int errorCode = 0; QString errorMessage; QJsonValue errorData;
    QString invalidReason;         // for Invalid
};
RpcMessage parseMessage(const QByteArray &line);       // one message; a JSON array (batch) is Invalid
QByteArray encodeResult(const QJsonValue &id, const QJsonValue &result);
QByteArray encodeError(const QJsonValue &id, int code, const QString &message, const QJsonValue &data = {});
QByteArray encodeNotification(const QString &method, const QJsonObject &params);
QByteArray encodeRequest(const QJsonValue &id, const QString &method, const QJsonObject &params);
class LineReader {                 // splits on '\n'; strips '\r' and a leading UTF-8 BOM on the first line
public:
    static constexpr qsizetype MaxLine = 16 * 1024 * 1024;
    void append(const QByteArray &bytes);
    bool next(QByteArray *line, QString *error);         // error set when a line exceeds MaxLine; that line is dropped
private:
    QByteArray buffer; bool first = true; bool discarding = false;
};
}
```

Encoders write compact JSON (`QJsonDocument::Compact`) plus `'\n'`, with
`"jsonrpc":"2.0"`. `parseMessage` requires `"jsonrpc":"2.0"`; a request has
`method` and `id`; a notification has `method` and no `id`; a response has
`id` and exactly one of `result` or `error`; `params`, when present, must be
an object (MCP never uses positional params).

Create `gui/tests/test_mcpjsonrpc.cpp`, suite `mcpJsonRpc`: round trips of
all four encoders through `parseMessage`; batch refused; missing `jsonrpc`
refused; string and integer ids preserved; `LineReader` with split chunks,
CRLF, a BOM, an empty line (skipped), and an oversized line.

Add both `.cpp` files to `EVOLVER_MCP_SOURCES` / the unit list.

Commit: `feat(mcp): add JSON-RPC 2.0 framing`

### Task 5: Tool, resource and prompt registries and schema helpers

Tier B. Size: 5 files, about 400 lines.

Read: `gui/mcp/jsonrpc.h`; plan section 3 (MR-4) and section 5.

Create `gui/mcp/toolregistry.h`/`.cpp`:

```cpp
namespace Mcp {
struct ToolResult { QJsonObject structured; QString summary; QJsonArray extraContent; bool isError = false; };
struct ToolContext {
    QJsonValue requestId, progressToken;
    std::function<void(double progress, double total, const QString &message)> progress;   // no-op without a token
    std::function<bool()> cancelled;
};
using ToolReply = std::function<void(const ToolResult &)>;
using ToolHandler = std::function<void(const QJsonObject &args, ToolContext ctx, ToolReply reply)>;
struct ToolSpec {
    QString name, title, description, toolset;
    QJsonObject inputSchema, outputSchema;
    bool readOnly = false, destructive = false, idempotent = false, openWorld = false;
    ToolHandler handler;
};
class ToolRegistry {
public:
    void add(ToolSpec spec);                               // duplicate names are a programming error: Q_ASSERT and ignore
    void setEnabledToolsets(const QSet<QString> &sets);    // empty = defaults: core, design, jobs, research, physics
    const ToolSpec *find(const QString &name) const;       // only enabled tools
    QJsonArray listJson() const;                           // MCP tools/list entries with annotations
    QJsonObject callResultJson(const ToolResult &) const;  // content[text summary + extra], structuredContent, isError
};
struct ResourceSpec { QString uri, name, title, description, mimeType; std::function<std::optional<QByteArray>(const QString &uri)> read; bool isTemplate = false; };
class ResourceRegistry { public: void add(ResourceSpec); QJsonArray listJson() const; QJsonArray templatesJson() const; std::optional<QJsonObject> read(const QString &uri, QString *error) const; };
struct PromptSpec { QString name, title, description; QJsonArray arguments; std::function<QJsonArray(const QJsonObject &args)> messages; };
class PromptRegistry { public: void add(PromptSpec); QJsonArray listJson() const; std::optional<QJsonObject> get(const QString &name, const QJsonObject &args, QString *error) const; };
}
```

Annotations map to `readOnlyHint`, `destructiveHint`, `idempotentHint`,
`openWorldHint`. Template URIs use `{name}` placeholders; `read` gets the
concrete URI. Text resources are returned as `text`, others as base64 `blob`.

Create `gui/mcp/schema.h`/`.cpp`:

```cpp
namespace Mcp {
QJsonObject objectSchema(const QJsonObject &properties, const QStringList &required);
QJsonObject prop(const QString &type, const QString &description);          // "string", "number", "integer", "boolean", "object", "array"
QJsonObject enumProp(const QStringList &values, const QString &description);
bool validateArgs(const QJsonObject &schema, const QJsonObject &args, QString *error);   // required keys, top-level types, enum, no unknown keys when additionalProperties is false
QJsonValue compactNumber(const QString &engineDecimal, bool full);           // full: the string as is; else a double with 10 significant digits
QJsonObject table(const QStringList &columns, const QMap<QString, QString> &units, const QVector<QJsonArray> &rows);
}
```

Create `gui/tests/test_mcpregistry.cpp`, suite `mcpRegistry`: toolset
filtering, annotations in `listJson`, `callResultJson` shape, schema
validation (missing required, wrong type, bad enum, unknown key),
`compactNumber("1.2345678901234567", false)` is 1.23456789, resource
template matching, prompt argument errors.

Commit: `feat(mcp): add tool, resource and prompt registries`

### Task 6: MCP server lifecycle and dispatch

Tier B. Size: 3 files, about 350 lines.

Read: `gui/mcp/jsonrpc.h`, `gui/mcp/toolregistry.h`, `gui/mcp/version.h`.

Create `gui/mcp/mcpserver.h`/`.cpp`:

```cpp
namespace Mcp {
class Transport { public: virtual ~Transport() = default; virtual void send(const QByteArray &line) = 0; };
class McpServer : public QObject {
    Q_OBJECT
public:
    McpServer(ToolRegistry &, ResourceRegistry &, PromptRegistry &, Transport &, QObject *parent = nullptr);
    void receive(const QByteArray &line);
    void log(const QString &level, const QString &logger, const QJsonValue &data);   // honours logging/setLevel
    QString negotiatedVersion() const;
    QString clientName() const;
signals:
    void initialized(const QString &clientName, const QString &clientVersion);
    void callStarted(const QString &tool, const QJsonObject &args);
    void callFinished(const QString &tool, bool isError, qint64 milliseconds);
};
}
```

Behaviour (MCP 2025-11-25):

- `initialize`: supported versions `2025-11-25` and `2025-06-18`; answer
  with the client's version if supported, else `2025-11-25`. Capabilities
  `tools`, `resources`, `prompts` (all `listChanged: false`) and `logging`.
  `serverInfo` `{name: "evolver", title: "Surface Evolver", version}`.
  `instructions`: two sentences pointing to `evolver://guide/research`.
- Requests before `initialize` are served too (plan MR-3). `ping` returns
  `{}`. `notifications/initialized` is accepted silently.
- `tools/list`, `tools/call` (unknown tool: error -32602; argument validation
  failure: a tool result with `isError: true`; handler exceptions are caught
  and become `isError` results), `resources/list`,
  `resources/templates/list`, `resources/read`, `prompts/list`,
  `prompts/get`, `logging/setLevel`.
- `notifications/cancelled` marks the request; `ToolContext::cancelled`
  reports it; the reply for a cancelled request is dropped.
- Progress: when `params._meta.progressToken` is present,
  `ToolContext::progress` sends `notifications/progress`.
- Unknown method: -32601. Responses from the client (to our requests) are
  ignored until Task 40 adds elicitation.

Create `gui/tests/test_mcpserver.cpp`, suite `mcpServer`, with a fake
transport that records lines: initialize negotiation (supported, unsupported),
tools/list, a synchronous and a deferred tool reply, cancellation drops the
reply, progress notification shape, resources/read text and blob, prompts/get,
unknown method.

Commit: `feat(mcp): add MCP server lifecycle and dispatch`

### Task 7: Policy: roots, budget and confirmations

Tier B. Size: 3 files, about 250 lines.

Read: plan MR-6 and MR-7.

Create `gui/mcp/policy.h`/`.cpp`:

```cpp
namespace Mcp {
struct Budget { int engines = 4; double jobHours = 6; double diskGb = 2; int sweepPoints = 200; };
Budget defaultBudget();     // engines = clamp(QThread::idealThreadCount() - 1, 1, 4)
class Policy {
public:
    void addRoot(const QString &directory, bool writable);
    bool canRead(const QString &path, QString *why) const;
    bool canWrite(const QString &path, QString *why) const;
    QString resolve(const QString &path, const QString &base) const;      // relative to base; cleaned; not checked
    bool requiresConfirmation(const QString &kind) const;                 // "overwrite", "over_budget", "attach"
    Budget budget; bool sandbox = true;
private:
    struct Root { QString canonical; bool writable; };
    QVector<Root> roots;
};
}
```

Paths are compared after `QDir::cleanPath` of the absolute path and, for the
nearest existing ancestor, `QFileInfo::canonicalFilePath` (this resolves
junctions and symlinks). Comparison is case-insensitive on Windows. A root
`C:/a/b` must not match `C:/a/bc`.

Create `gui/tests/test_mcppolicy.cpp`, suite `mcpPolicy`: `..` escape,
prefix collision, case, a file that does not exist yet under a writable root,
read-only roots refuse writes, default budget limits.

Commit: `feat(mcp): add roots, budget and confirmation policy`

### Task 8: Engine `--sandbox` option

Tier C. Size: `src/bridge.c`, `src/bridge.h`, `src/evalmore.c`, protocol
docs, one harness group.

Read: `src/AGENTS.md`; in `src/bridge.c` the functions `bridge_open` (search
`int bridge_open`), `bridge_system` (search `void bridge_system`) and
`add_capabilities` (search `static void add_capabilities`), about 60 lines
each; `src/bridge.h`; in `src/evalmore.c` the `popen` call (search
`popen(s,"w")`) and `case SHELL_:`; `planning/gui/protocol.md` (search
`capabilities` for the section on capability keys); `gui/protocol/schema.json`
(search `capabilities`).

Change:

1. `bridge_open` removes `--sandbox` from `argv` (like its own options) and
   sets a static `bridge_sandbox_on`. Add `int bridge_sandboxed(void)` to
   `bridge.c`, and in `bridge.h` a macro returning 0 when `EVOLVER_BRIDGE` is
   not defined, following the existing pattern in that header.
2. `bridge_system`, the `SHELL_` case and the `popen` path call
   `kb_error(<n>, "External processes are disabled in this engine (--sandbox).", RECOVERABLE)`
   when sandboxed. Pick three unused error numbers (`rg -n "kb_error\(<n>," src`
   must find nothing) and list them in the report.
3. `add_capabilities` adds `external_processes`: `"available"`, or
   `{"state": "disabled", "reason": "--sandbox"}` following how other keys
   with reasons are written there (copy that shape exactly).
4. Document the option and key in `planning/gui/protocol.md` (a short
   section "External processes, added for MCP (D-214)") and in
   `gui/protocol/schema.json` as an optional key.
5. Add one group to `gui/protocol/test_real_engine.py` that starts the engine
   with `--sandbox`, runs `system "echo hi"` and checks the recoverable error
   and the capability.

Check: build `build-native`; CLI smoke (`cmake -P scripts/smoke.cmake`) output
identical to before (save both and `fc` them); protocol CTest; `py -3 -I
gui/protocol/test_real_engine.py` (all groups).

Commit: `feat(bridge): add --sandbox to refuse external processes`

### Task 9: Engine pool and headless workspace

Tier C. Size: about 6 files, about 400 lines.

Read: `gui/engine.h` (whole); in `gui/engine.cpp` the launch code (search
`QProcess` and `start(`); `gui/fluid/seedsweeprunner.cpp` lines 1-140 (how a
disposable engine is launched, fed and stopped); `gui/install.h`.

Modify `gui/engine.h`/`.cpp` (additive): `void setExtraArguments(const QStringList &)`,
appended to the engine's arguments at launch. Existing callers are unchanged.

Create `gui/mcp/workspace.h`:

```cpp
namespace Mcp {
struct CommandOutcome { bool ok = false; QString outcome, stdoutText, stderrText, error; qint64 revision = -1; };
class Workspace : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
    virtual QString id() const = 0;
    virtual QString kind() const = 0;                 // "headless" or "gui"
    virtual bool busy() const = 0;
    virtual void submit(const QString &command, const QString &origin, std::function<void(CommandOutcome)> done) = 0;
    virtual void queryState(std::function<void(QJsonObject values, QString error)> done) = 0;
    virtual void queryElements(const QJsonObject &request, std::function<void(QJsonObject page, QString error)> done) = 0;
    virtual void cancel() = 0;
    virtual QJsonObject capabilities() const = 0;
    virtual bool loadModel(const QString &datafile, QString *error) = 0;
    virtual std::optional<Fluid::FluidDesign> design() const = 0;
    virtual bool replaceDesign(const Fluid::FluidDesign &after, const QString &what, QString *error) = 0;
    virtual QString transcriptPath() const = 0;
};
}
```

Create `gui/mcp/headlessworkspace.h`/`.cpp` (owns an `Engine` launched with
`--sandbox -p1` unless the policy allows external processes; a transcript
file; a design document held in memory) and `gui/mcp/enginepool.h`/`.cpp`:

```cpp
class EnginePool {
public:
    EnginePool(QString enginePath, QString workingDirectory, Policy &policy);
    HeadlessWorkspace *acquire(QString *why);   // refuses above policy.budget.engines with "budget: engines"
    void release(HeadlessWorkspace *);          // stops the engine
    int inUse() const;
};
```

Add the new files (`headlessworkspace.cpp`, `enginepool.cpp`) to
`EVOLVER_MCP_SOURCES`; the GUI-hosted server also uses the pool for jobs.
Add the existing `engine.cpp`, `install.cpp`, `protocol/protocol.c` and
`protocol/vendor/cJSON.c` to `EVOLVER_MCP_HEADLESS_SOURCES`, and to the unit
target's own list if it lacks them.

Test: `gui/tests/test_mcppool.cpp`, suite `mcpPool`: budget refusal and
release accounting with a fake launcher function (inject
`std::function<HeadlessWorkspace*()>` through a test-only constructor). The
real engine is exercised in Task 13.

Commit: `feat(mcp): add engine pool and headless workspace`

### Task 10: `evolver-mcp` stdio host and session tools

Tier B. Size: 5 files, about 350 lines.

Read: `gui/mcp/mcpserver.h`, `gui/mcp/policy.h`, `gui/mcp/enginepool.h`,
`gui/mcp/app/main.cpp`.

Create `gui/mcp/stdiotransport.h`/`.cpp`: binary-mode stdin and stdout
(`_setmode(_fileno(stdin), _O_BINARY)` on Windows); a reader thread that
reads bytes and posts them to the main thread with a queued connection; the
main thread feeds `LineReader` and the server; `send` writes and flushes
under a mutex. End of input quits the application.

Create `gui/mcp/sessions.h`/`.cpp`: `SessionManager` holds workspaces by id
(`h1`, `h2`, ...; `gui` is reserved for Task 39). Tools (toolset `core`):

- `session_open {mode: "headless", model?: string, design?: string}` →
  `{session, kind, capabilities, budget}`; `model` is a datafile path checked
  by the policy and loaded.
- `session_close {session}`, `session_list {}`.

Rewrite `gui/mcp/app/main.cpp`: options `--mode headless|attach|auto`
(attach and auto behave as headless until Task 38), `--engine PATH`
(default: `install.h` resolution, then `build-native/bin/evolver-engine.exe`
next to the repository), `--project DIR` (writable root), `--root DIR`
(repeatable, read-only), `--toolsets a,b,c`, `--engines N`,
`--allow-external`, `--log FILE`, `--version`. Register the tools, the
resource `evolver://catalog` (tool names, toolsets, catalog version) and run.

Check: unit suites so far; manual: pipe an `initialize` and a `tools/list`
line from a file into `evolver-mcp.exe --mode headless` and see two answers.

Commit: `feat(mcp): add stdio host and session tools`

### Task 11: Core engine tools

Tier B. Size: 3 files, about 350 lines.

Read: `gui/mcp/workspace.h`, `gui/mcp/sessions.h`, `gui/mcp/schema.h`;
`planning/gui/protocol.md` section "Element pages, added in phase 12"
(about 40 lines).

Create `gui/mcp/tools_core.cpp` registering (toolset `core`):

- `engine_command {session, command, timeout_s?}` → `{ok, outcome, stdout_tail, stderr_tail, transcript, revision}`.
  Tails are the last 40 lines; `transcript` is an `evolver://run/...` or file
  link. Origin text: `Agent (<client>)`.
- `engine_cancel {session}`.
- `state_get {session, fields?, precision?}` → energy, area, body table
  (`table()` helper with units), quantity table, named variables, element
  counts, revision. Default `fields` all; compact numbers unless
  `precision: "full"`.
- `elements_query {session, type, offset?, limit?, ids?, to_file?}`: one
  element page; with `to_file`, writes CSV into the project and returns a
  link and a summary.
- `history_get {session, last?}` from the session's own command log.

Test: `gui/tests/test_mcpcoretools.cpp`, suite `mcpCoreTools`, with a fake
`Workspace` that returns canned state and pages: output shapes, tail
trimming, compact versus full numbers, `to_file` refusal outside roots.

Commit: `feat(mcp): add core engine tools`

### Task 12: Registry tools `actions_list` and `action_run`

Tier C. Size: 2 files, about 250 lines.

Read: `gui/actions.h` (whole, about 200 lines); find the function that turns
an `ActionSpec` plus values into command text with
`rg -n "commandTemplate" gui/actionform.cpp gui/actionshell.cpp gui/actions.cpp`
and read about 60 lines around the best hit; find the availability function
(search `Availability` in `gui/actions.cpp`, first hits only).

Create `gui/mcp/tools_actions.cpp` (toolset `advanced`):

- `actions_list {filter?, available_only?}` → compact rows: `id`, `title`,
  `category`, `ribbon`, `availability` (from the session's published
  capabilities), and a one-line parameter summary.
- `action_run {session, id, params}`: build the JSON Schema from the
  `ParamSpec` kinds (map each `Kind` to a JSON type; enums to `enum`), validate,
  build the command with the same function the forms use, and submit it.
  Never send a bare redefinable letter (the registry already avoids it).

If `actions.cpp` needs QtWidgets or QtGui to link into `evolver-mcp`, add
`Qt6::Gui Qt6::Widgets` to `evolver-mcp`'s link line and say so in the report;
never construct a widget.

Test: suite `mcpActions`: schema mapping for every `ParamSpec::Kind`;
`action_run` builds the same text as the form function for three real
actions (pick ones with a number, a choice and no parameters).

Commit: `feat(mcp): expose the action registry to agents`

### Task 13: Conformance harness (checkpoint A)

Tier B. Size: 2 files, about 300 lines.

Read: `gui/mcp/app/main.cpp` (options); `gui/protocol/test_real_engine.py`
lines 1-80 (style and engine path handling).

Create `gui/mcp/python/test_mcp.py` using the official SDK
(`from mcp import ClientSession, StdioServerParameters`,
`from mcp.client.stdio import stdio_client`). Arguments: `--server`,
`--engine`, `--cli`, `--project` (a temporary directory by default). Groups:

1. initialize: protocol version, server name, capabilities.
2. tools/list: every listed tool has a description of at most two sentences
   and an object input schema.
3. `session_open` with `fe/cube.fe`; `engine_command` `g 10`, `r`, `g 10`;
   `state_get` with `precision: "full"`; a fresh CLI run of the same commands
   (input from a file, never a PowerShell pipe) prints
   `printf "%21.17g\n", total_energy`; the two energies are equal at 17
   significant digits.
4. Cancellation: start `g 100000` and cancel; the session stays usable.
5. Errors: unknown tool, bad arguments, a path outside the roots.
6. `actions_list` returns rows; `action_run` of one parameterless action.
7. Sandbox: `engine_command` `system "echo hi"` returns the engine error.

Create `planning/agent/validation/checkpoint-A/checks.txt` with the results.

Check: `py -3 -I gui/mcp/python/test_mcp.py --server build-mcp-gui/gui/bin/evolver-mcp.exe --engine build-native/bin/evolver-engine.exe --cli build-native/bin/evolver.exe`.

Done when: every group passes. Stop here for checkpoint A (user review).

Commit: `test(mcp): add the MCP conformance harness`

## Phase P2: design tools

### Task 14: Design operations, document level

Tier B. Size: 3 files, about 350 lines.

Read: `gui/fluid/fluiddesign.h` (whole); `gui/fluid/units.h`.

Create `gui/mcp/designops.h`/`.cpp`:

```cpp
namespace Mcp {
struct OpResult { bool ok = true; int failedIndex = -1; QString error; QStringList changed; };
OpResult applyDesignOps(Fluid::FluidDesign &design, const QJsonArray &ops);   // all or nothing: work on a copy
}
```

Ops in this card (each is `{"op": "<name>", ...}`): `set_units`,
`set_parameter {name, value, runtime?}`, `add_fluid {name, density, ambient?}`
(use the `FluidSpec` field names), `set_tension {a, b, sigma}`,
`set_contact_angle {fluid, wall, degrees}`, `set_gravity {enabled?,
magnitude?, direction?, bond?}`, `set_mesh {target_length?, order?}`,
`set_study {refinements?, iterations?, tolerance?}`. Fluids and features
are named by `name`; resolve to `Id`; an unknown name fails the op. Values
stay expression strings, as the design stores them.

Test: suite `mcpDesignOps`: each op on `FluidDesign::empty()`; a failing op
leaves the design unchanged and reports its index; JSON of an unchanged
design is byte-identical after a no-op list.

Commit: `feat(mcp): add document-level design operations`

### Task 15: Design operations, features and roles

Tier B/C. Size: 2 files, about 350 lines.

Read: `gui/mcp/designops.h`; `gui/fluid/fluiddesign.h` (Feature, Role,
FeatureKind); the fill command with
`rg -n "Choose an unsuppressed tank wall" gui/fluid/geometry.cpp` (read the
whole function around it).

Add ops: `add_feature {kind, name, role, fluid?, dims, origin?, rotation?}`
(kind names are the `FeatureKind` enumerator names; dims keys are the
existing `dims` keys), `update_feature {name, ...same fields}`,
`delete_feature {name}`, `suppress_feature {name, suppressed}`,
`set_role {name, role, fluid?}`, `set_fill {tank, fluid, fill}` (reuse the
fill function found above; `fill` is a liquid volume fraction between 0 and
1, converted the way that function expects), `move_seed {name, origin}`
(moves a Gas feature's origin; F5).

Test: suite `mcpDesignOps2`: a DomedTank sphere (length 0, both aspects 1)
plus a Gas sphere; update, suppress, delete; `set_fill` refusal messages match
the GUI's; `move_seed` changes only the origin.

Commit: `feat(mcp): add feature and role design operations`

### Task 16: Design tools: new, open, get, edit, save

Tier B. Size: 2-3 files, about 350 lines.

Read: `gui/mcp/designops.h`, `gui/mcp/workspace.h`, `gui/fluid/templates.h`;
find the `.fe` embedded-design reader and writer with
`rg -n "embedded" gui/fluid/*.h` (read only the declarations).

Create `gui/mcp/tools_design.cpp` (toolset `design`):

- `design_new {session, template?, name?}`: from `templateLibrary()` by file
  name (for example `15-zero-vane-tank`) or `FluidDesign::empty()`.
- `design_open {session, path}` and `design_save {session, path, overwrite?}`
  (`.fe` with the embedded design; policy checks; overwrite needs
  `overwrite: true` or confirmation per MR-7).
- `design_get {session}` → outline: units, parameters, fluids, tensions,
  features (name, kind, role, fluid, key dims), angles, gravity,
  acceleration (after Task 25), study, mesh, and the generator diagnostics.
  No geometry.
- `design_edit {session, ops, what}` → `applyDesignOps` on a copy, then
  `Workspace::replaceDesign(after, what)`; returns `changed` and diagnostics.

If `templates.cpp` pulls in Theme or widgets, add the needed sources to
`EVOLVER_MCP_HEADLESS_SOURCES` and `Qt6::Gui Qt6::Widgets Qt6::Svg` to the
link line; the server still runs under `QCoreApplication` and never creates a
widget or `QPixmap`.

Test: suite `mcpDesignTools` with a fake workspace: new from template, edit
then get, save refuses overwrite, open round trip equals the saved document.

Commit: `feat(mcp): add design document tools`

### Task 17: Generate, apply and results

Tier C. Size: 3 files, about 350 lines.

Read: `gui/fluid/generator.h` (whole); `gui/fluid/report.h` and
`gui/fluid/results.h` (declarations); find how the GUI loads a generated
study into the engine with `rg -n "generateDesignStudy|previewDesignStudy" gui/fluid/designworkspace.cpp gui/shell.cpp`
and read about 80 lines of the apply path.

Create `gui/mcp/tools_study.cpp` (toolset `design`):

- `design_generate {session, path?}`: `Fluid::generate` of the session's
  design; write the `.fe` (default `designs/<name>.generated.fe` in the
  project); return diagnostics, scales, Bond numbers and a link.
- `design_apply {session}`: generate and load into the session engine,
  exactly as the GUI's apply does (same text, same load command).
- `results_get {session}`: run the generated report procedure the GUI uses
  (find its name in `report.h`), parse it with the same parser, convert with
  `results.h`, and return bodies, walls, energy, Bond numbers, warnings and
  provenance (`design_sha256`, engine build, coefficient after Task 26).

Add the generator's source closure to `EVOLVER_MCP_HEADLESS_SOURCES`: build,
read the undefined-reference list, add the missing `fluid/*.cpp` and
`authoring/*.cpp` files, repeat. Record the final list in the report.

Check: a manual MCP session (from a file of JSON lines) that creates
`01-sessile-drop`, applies it and gets results without error; unit suites.

Commit: `feat(mcp): add generate, apply and results tools`

## Phase P3: jobs, runs and studies

### Task 18: Jobs and `design_solve`

Tier B. Size: 3 files, about 350 lines.

Read: `gui/mcp/toolregistry.h` (ToolContext), `gui/mcp/sessions.h`,
`gui/mcp/tools_study.cpp`.

Create `gui/mcp/jobs.h`/`.cpp`:

```cpp
namespace Mcp {
struct JobRecord { QString id, kind, session, state; double progress = 0, total = 0; QString message; QJsonObject result; QDateTime started, finished; };
// states: queued, running, done, failed, cancelled, partial
class JobHandle;   // given to the job body: setProgress(p, total, msg), cancelled(), finish(result), fail(error)
class JobManager : public QObject {
public:
    QString start(const QString &kind, const QString &session, std::function<void(JobHandle &)> body);
    std::optional<JobRecord> status(const QString &id) const;
    void wait(const QString &id, int timeoutMs, std::function<void(JobRecord)> done);   // timeout at most 20000
    bool cancel(const QString &id);
};
}
```

Tools (toolset `jobs`): `job_status {id}`, `job_wait {id, timeout_s?}`,
`job_result {id}`, `job_cancel {id}`. Add `design_solve {session, schedule?,
wait_s?}` to `tools_study.cpp`: runs `fluid_solve` (or the named schedule) as
a job, cancels through `Workspace::cancel`, and returns the job id plus, if it
finished within `wait_s` (default 15, at most 20), the results. Progress
messages come from the engine's boundary events.

Test: suite `mcpJobs`: state transitions, wait timeout, cancel, and a body
that finishes synchronously.

Commit: `feat(mcp): add jobs and design_solve`

### Task 19: Run store, ledger and cache

Tier B. Size: 3 files, about 300 lines.

Read: plan sections 6.1 and MR-4 (h); `research/veal-2026/runs/ledger.csv`
(header).

Create `gui/mcp/runstore.h`/`.cpp`:

```cpp
namespace Mcp {
struct RunRecord { QString id, time, target, kind, designSha256, paramsJson, engineBuild, schedule, coefficient, energy, status, replay; bool converged = false; };
class RunStore {
public:
    explicit RunStore(QString projectDirectory);
    QString create(const QString &kind, QString *folder);                       // runs/<yyyyMMdd-HHmmss>-<n>
    static QString cacheKey(const QByteArray &datafile, const QJsonObject &params, const QString &engineBuild, const QString &schedule);
    std::optional<RunRecord> findCached(const QString &key) const;              // status "ok" only
    bool append(const RunRecord &, QString *error);                            // ledger.csv, RFC 4180 quoting
    QVector<RunRecord> query(const QString &target, const QString &kind, int last) const;
};
}
```

Each run folder holds `model.fe`, `run.cmd` (the exact commands, ending with
`printf "EVOLVER_REPLAY_ENERGY %21.17g\n", total_energy`), `transcript.txt`,
`results.json`, `status.json`. Wire `design_solve` to record a run and to
return a cached run when the key matches (`cached: true` in the result).

Test: suite `mcpRunStore`: ledger quoting, cache hit and miss, query filters.

Commit: `feat(mcp): add the run store and result cache`

### Task 20: `sweep_run`

Tier C. Size: 2 files, about 400 lines.

Read: `gui/mcp/enginepool.h`, `gui/mcp/jobs.h`, `gui/mcp/runstore.h`;
`gui/fluid/fluiddesign.h` (`DesignParameter`, search `runtime`).

Create `gui/mcp/tools_sweep.cpp` (toolset `jobs`): `sweep_run {design |
session, parameters: [{name, values | linspace: [a, b, n] | logspace: [a, b,
n]}], combine: "grid" | "zip", start: "cold" | "warm", schedule?, parallel?,
outputs?}` as a job. Runtime parameters are set with `name := value` on a
loaded engine; design parameters regenerate the datafile per point. Cold:
one pool engine per point. Warm (runtime parameters only): one engine walks
the points in order. Each point is a run (Task 19). The sweep folder holds
`sweep.csv` (one row per point: parameters with units, status, energy, body
volumes and pressures, converged, run id) and `sweep.json` (the spec, design
SHA-256, engine build, column dictionary). Refuse a point count above the
budget unless confirmed (MR-7).

Test: suite `mcpSweepPlan` for point expansion (grid, zip, linspace,
logspace) and runtime/design classification; real engine runs in Task 47.

Commit: `feat(mcp): add parameter sweeps`

### Task 21: `export_data`

Tier B. Size: 2 files, about 250 lines.

Read: `gui/mcp/schema.h` (`table`), `gui/mcp/tools_core.cpp` (element page
handling), plan MR-6.

Create `gui/mcp/tools_export.cpp` (toolset `jobs`): `export_data {session |
run, tables: ["bodies", "walls", "moments", "vertices", "facets"], where?,
name, overwrite?}`. Each table is written as `data/tables/<name>-<table>.csv`
(UTF-8, header cells `name [unit]`, full precision from the engine) and a
sidecar `.json` (columns, units, source run or session, engine build, time).
Element tables page through element pages (200 per request) and stop at
200,000 rows with a warning. The result lists files and row counts only.

Test: suite `mcpExport`: header format, sidecar shape, refusal to overwrite.

Commit: `feat(mcp): add CSV and JSON data export`

### Task 22: `replay_cli`

Tier B. Size: 1-2 files, about 200 lines.

Read: `gui/mcp/runstore.h`; `gui/mcp/app/main.cpp` (options).

Add option `--cli PATH` (default `build-native/bin/evolver.exe` or the
installed CLI). Create `gui/mcp/tools_replay.cpp` (toolset `jobs`):
`replay_cli {run}` runs `<cli> -x -f run.cmd model.fe` in the run folder (no
shell), reads the `EVOLVER_REPLAY_ENERGY` line, compares with the recorded
energy (relative 1e-12) and writes `replay` (`pass`, `fail <rel>`,
`error <text>`) into `status.json` and the ledger. Only runs created by this
server may be replayed.

Test: suite `mcpReplay` for parsing and comparison with a canned output.

Commit: `feat(mcp): replay runs in a fresh CLI`

### Task 23: Critical-fill planner

Tier A/B. Size: 3 files, about 200 lines.

Read: plan sections MR-11 and 7.3.

Create `gui/fluid/criticalfill.h`/`.cpp` (pure):

```cpp
namespace Fluid {
struct FillProbe { double fill = 0; enum Event { Unknown, Yes, No, Failed } event = Unknown; QString runId; };
struct CriticalFillPlan {
    double lo = 0, hi = 1, tolerance = 0.0025; int perRound = 4;
    QVector<FillProbe> probes;
    QString state = "running";          // running, done, non_monotone, failed
};
QVector<double> nextFills(const CriticalFillPlan &);          // perRound points evenly inside (lo, hi), skipping probed fills
void recordProbe(CriticalFillPlan &, const FillProbe &);
}
```

Convention: the event is `Yes` (for example severed) at low liquid fill and
`No` at high fill. After each complete round, sort the probes by fill. If the
events are not `Yes...Yes No...No`, set `non_monotone`. Otherwise set `lo`
to the highest `Yes` and `hi` to the lowest `No` and finish (`done`) when
`hi - lo <= tolerance`. A round with any `Failed` probe sets `failed`.

Test: `gui/tests/test_criticalfill.cpp`, suite `criticalFill`: a step
predicate at 0.6925 converges to a bracket containing it within tolerance in
the expected number of rounds; non-monotone and failed cases.

Commit: `feat(fluid): add the critical-fill planner`

### Task 24: `critical_fill_find`

Tier C. Size: 2 files, about 350 lines. Needs Tasks 20, 23 and 32.

Read: `gui/fluid/criticalfill.h`, `gui/fluid/topology.h` (Task 31),
`gui/mcp/tools_topology.cpp` (Task 32), `gui/mcp/tools_sweep.cpp`.

Add `critical_fill_find {design, gas, event: "severed" | "touches_wall" |
"touches_feature" | "centroid_shift", feature?, distance?, bracket: [lo, hi],
tolerance?, per_round?, start: "cold" | "warm", schedule?}` (toolset `jobs`)
in `gui/mcp/tools_criticalfill.cpp`. Each probe: a pool engine, the generated
datafile, set the gas target volume to `(1 - fill) * V_tank` (find the tank
volume function with `rg -n "tankVolume" gui/fluid/tankvolume.h`), solve,
classify with the topology code, record the run. Output: the final bracket,
every probe (fill, event, regions, minimum gap, energy, converged, run id),
the volume check (target against engine gas volume, relative difference) and
the state.

Test: suite `mcpCriticalFill` with a fake probe runner: the job drives the
planner and stops on `non_monotone`.

Commit: `feat(mcp): find critical fill fractions`

## Phase P4: gravity-gradient physics

### Task 25: Acceleration block and orbit presets

Tier B. Size: 5 files, about 300 lines.

Read: `gui/fluid/fluiddesign.h` (Gravity, `toJson`/`fromJson`
declarations); in `gui/fluid/fluiddesign.cpp` the gravity JSON code (search
`"gravity"`); plan MR-9 and section 7.1.

Add to `fluiddesign.h`:

```cpp
struct Acceleration {
    QString model;                         // "", "off", "uniform", "gradient", "both"; "" follows gravity.enabled
    QString body = "Earth";                // Earth, Moon, Mars, custom
    QString mu, bodyRadius, altitude = "320e3", omega;   // SI expressions; empty mu/bodyRadius take the preset; omega overrides
    Vec3Expr axis{"0", "0", "1"}, normal{"0", "1", "0"}, cm{"0", "0", "0"};
    QString coefficient = "hydrostatic";   // hydrostatic, published
    QString tidal = "radial";              // radial, full
    bool isDefault() const;
};
```

and a member `Acceleration acceleration;` in `FluidDesign`. JSON key
`"acceleration"`, written only when `!isDefault()`; unknown enum values are a
`fromJson` error. Existing documents load unchanged and re-serialize to the
same bytes.

Create `gui/fluid/orbit.h`/`.cpp`:

```cpp
namespace Fluid {
struct OrbitBody { QString name; double mu, radius; };
const QVector<OrbitBody> &orbitBodies();                 // Earth 3.986004418e14, 6371.0e3; Moon 4.9048695e12, 1737.4e3; Mars 4.282837e13, 3389.5e3
double orbitOmega(double mu, double bodyRadius, double altitude);
double gradientAcceleration(double omega, double s);    // 3 omega^2 s
double gradientBond(double rho, double radius, double sigma, double omega);   // 3 rho omega^2 R^3 / (4 sigma), thesis Eq. 2.20
}
```

Test: `gui/tests/test_orbit.cpp`, suite `orbit`: ω at Earth 320 km
1.153539e-3, Earth 80 km 1.218507e-3, Moon 50 km 9.26790e-4, Mars 125 km
with radius 3390e3 9.93066e-4 (relative 1e-6); Bo_gg for LOX (ρ 1141, σ
0.0132) at R = 4.5 m and 320 km is 7.86 (relative 1e-2). Suite
`fluidDesignAcceleration`: default round trip is byte-identical; a non-default
block round trips; a bad enum is refused.

Commit: `feat(fluid): add the acceleration block and orbit presets`

### Task 26: Generator: gravity-gradient energy on free surfaces

Tier C. Size: 2-3 files, about 250 lines.

Read: in `gui/fluid/generator.cpp` about 60 lines around each of these
anchors: `designScales(`, `bodyBond(`, `const Id grav=instance("gravity_"`,
`integralOrder2D`, `out.gravityConstants[bondName]` (the first hit);
`gui/fluid/generator.h` (GeneratedStudy); plan section 7.1.

Change:

1. When `acceleration.model` is `gradient` or `both`, emit design-level
   runtime parameters `gg_ax gg_ay gg_az` (unit axis), `gg_nx gg_ny gg_nz`
   (unit normal), `gg_cx gg_cy gg_cz` (cm divided by L0), `gg_k` (0.5 for
   `hydrostatic`, 1 for `published`) and `gg_t` (1 for `full`, else 0).
2. Per fluid, a runtime parameter `ggbond_<fluid>` = Δρ ω² L0³ / σ0, with
   Δρ formed the way `bodyBond` forms the uniform Bond's density difference.
3. Per fluid, after the `gravity_` instance, an instance `ggrad_<fluid>`
   (`facet_vector_integral`, modulus `ggbond_<fluid>`) with three components.
   With `S = (gg_ax*(x-gg_cx)+gg_ay*(y-gg_cy)+gg_az*(z-gg_cz))` and `M` the
   same expression with `gg_nx gg_ny gg_nz`, the x component is
   `-gg_k*S^3*gg_ax + gg_t*M^3*gg_nx/6`, and y and z use `gg_ay`/`gg_ny` and
   `gg_az`/`gg_nz`. Its divergence is `-3*gg_k*S^2 + gg_t*M^2/2`, the
   dimensionless potential of plan section 7.1. Use the same sign convention
   as the `gravity_` instance (whose divergence is the uniform potential) for
   the same body orientation.
4. When `model` is `gradient`, the uniform gravity is off; `both` keeps it.
5. While the field is on, set `integralOrder2D` to at least 3 and
   `integralOrder1D` to at least 4.
6. `GeneratedStudy` gains `QString accelerationModel, coefficient, tidal;
   double omega = 0;` filled from the design, for results provenance.
7. A design whose liquid touches a wetted wall gets a generator error
   "gravity gradient on wetted walls needs Task 27/28" until those cards land.

Test: suite `generatorGradient`: the generated text for a free gas sphere in
liquid contains `ggrad_` with the expected parameters for each coefficient
and tidal option; for every template in `gui/fluid/templates/`, the generated
datafile is byte-identical before and after this change (compute SHA-256 in
the test against values printed by the pre-change build and pasted into the
test).

Commit: `feat(fluid): emit gravity-gradient energy for free surfaces`

### Task 27: Wall field for plane walls

Tier C. Size: 3 files, about 250 lines.

Read: `gui/fluid/wallfields.h`; `gui/fluid/wallfields.cpp` lines 1-87; in
`gui/fluid/generator.cpp` about 40 lines around `wallField(Density::Gravity)`,
`out.gravityConstants[bondName]+=integral(grav)` and
`instance("gravity_wall_"`; `gui/fluid/poly.h`.

Add `Density::GravityGradient` (density `-k s^2 + (t/2) m^2` with s and m as
in Task 26, in the generator's dimensionless coordinates). `planeField`
returns a field w with `curl w · n = density` on the plane, as text and as
`Poly`, following how `Density::Gravity` builds its polynomial (the
derivation is the same with a cubic in place of a quadratic). `densityAt`
handles it. In the generator, emit `ggrad_wall_<suffix>` edge integrals and
add the fixed-disk constants to a new `gradientConstants` map, everywhere the
`gravity_wall_`/`gravityConstants` code does it for plane walls. Remove the
Task 26 error for plane walls only.

Test: suite `wallFieldGradient`: for random plane frames, the line integral
of w around a small square on the plane equals the density integral over it
(relative 1e-9, the existing `lineIntegral` helper); generator text for a box
tank half full contains the wall terms.

Commit: `feat(fluid): add gravity-gradient wall fields for planes`

### Task 28: Wall fields for curved walls

Tier C. Size: 3 files, about 350 lines.

Read: `gui/fluid/wallfields.cpp` `revolutionField` (search
`FieldText revolutionField`) and its `Density::Gravity` branch (line 35
area); `gui/fluid/paramwall.cpp` around `Density::Gravity` (two hits); in
`generator.cpp` about 30 lines around `revolutionField(Density::Gravity`.

Extend `revolutionField` and the `paramwall.cpp` branches for
`Density::GravityGradient` on cylinder, sphere, cone and the DomedTank
domes. Where a closed form is long, build w numerically as a `Poly` fit only
if the existing Gravity branch does the same; otherwise derive it the same
way the Gravity branch does and write the derivation in a comment. Remove the
Task 26 error for these surfaces.

Test: suite `wallFieldGradientCurved`: the same curl check as Task 27 on
patches of each surface type; a DomedTank sphere and capsule generate without
errors.

Commit: `feat(fluid): add gravity-gradient wall fields for curved walls`

### Task 29: Gravity-gradient gates (checkpoint B)

Tier C. Size: 4 files, about 450 lines.

Read: an existing physics route for its pattern, `rg -n "verifyTankReference|tankphysicsgate" gui/main.cpp gui/tests/tankphysicsgate.h`
then about 80 lines of `gui/verify_tankreference.cpp` from its entry
function; `gui/tests/tankphysicscli.h` (CLI replay helper);
`gui/fluid/oracles.h`; plan section 7.1.

Add to `gui/fluid/oracles.h`/`.cpp`:
`double slotMeniscusRise(double B, double L)` = ∫₀ᴸ tan(asin((B/2)(L²x − x³))) dx
by 64-point Gauss-Legendre; returns NaN if the argument of `asin` reaches 1.

Create `gui/verify_fluidgg.cpp` with `--verify-fluid-gg DIR` (register in
`gui/main.cpp` the way the other routes are; append one line to
`planning/gui/validation/regression-routes.txt`). It builds designs in code
and runs the real engine:

- G-GG0: gas sphere of radius 0.3 at offset z0 = 0.2 in a large liquid tank
  with no wetted contact; the magnitude of the `ggrad` quantity against
  `3k·B·V·(z0² + r²/5)` for both coefficients, at refinements 1, 2 and 3,
  with the observed order near 2; its sign agrees with the `gravity_`
  instance of the same body under a uniform field along the axis.
- G-GG1: a half-full box tank, cylinder tank, sphere and capsule; `ggrad`
  plus wall terms against the `closeWettedFaces` variant at the same shape,
  relative 1e-10.
- G-GG2: a slot box (thin in y, 90° everywhere, axis x, walls at ±L with
  L = 1, B such that the maximum of sin ψ is 0.3); evolve to convergence;
  Δh from vertex heights at x = 0 and x = ±L (element pages) against
  `slotMeniscusRise(B)` for `hydrostatic` and `slotMeniscusRise(2B)` for
  `published`.
- A fresh CLI replay of each converged state at 1e-12 relative energy.

Fix each tolerance at the first passing run and record it in
`planning/agent/validation/checkpoint-B/checks.txt`, with D-01's outcome
stated in one sentence. Add the outcome to
`research/veal-2026/research.json` D-01 `evidence`.

Commit: `test(fluid): add gravity-gradient physics gates`

### Task 30: Physics tools and the acceleration design op

Tier B. Size: 2 files, about 250 lines.

Read: `gui/fluid/orbit.h`, `gui/fluid/oracles.h`, `gui/fluid/units.h`,
`gui/mcp/designops.h`.

Add op `set_acceleration` (all Acceleration fields, names in snake_case) to
`designops.cpp`. Create `gui/mcp/tools_physics.cpp` (toolset `physics`):
`acceleration_compute {body?, mu?, body_radius?, altitude?, omega?, rho?,
sigma?, length?}` → ω, a_gg at `length`, Bo_gg, and the uniform-equivalent
Bond; `scales_compute` wrapping `units.h`; `oracle_solve {kind:
"spherical_cap" | "tube_meniscus" | "slot_meniscus", ...}`.

Test: suite `mcpPhysics`: the four ω values; `set_acceleration` round trip.

Commit: `feat(mcp): add physics helper tools`

## Phase P5: topology and moments

### Task 31: Topology classifier

Tier B/C. Size: 3 files, about 400 lines.

Read: plan sections MR-10 and 7.2; `gui/fluid/vaneset.h` (vane polygons);
`gui/fluid/tankvolume.h`.

Create `gui/fluid/topology.h`/`.cpp` (pure):

```cpp
namespace Fluid {
struct TopologyInput {
    QVector<Vec3> gasVertices;                     // model coordinates
    QVector<std::array<int, 3>> gasFacets;         // indices into gasVertices, closed surface
    std::function<double(const Vec3 &)> wallDistance;   // >= 0 inside the tank, 0 on the wall
    std::function<bool(const Vec3 &)> insideTank;
    QVector<QVector<Vec3>> barriers;               // vane polygons
    Vec3 axis{0, 0, 1}, axisPoint, drain;
    Vec3 boxMin, boxMax;
    double contactTolerance = 1e-6; int voxels = 96;
};
struct TopologyRegion { double volume = 0; bool hasDrain = false; };
struct TopologyResult {
    int contactVertices = 0; double ringCoverage = 0; bool ringClosed = false;
    QVector<TopologyRegion> regions; bool severed = false; double voxelSize = 0;
    double reachableFraction = 0;                  // liquid volume in drain regions / all liquid
};
TopologyResult classifyTopology(const TopologyInput &);
}
```

Gas interior: ray parity against the gas facets (cast along a fixed
irrational direction; retry with a second direction on a degenerate hit).
Flood fill uses 6-neighbour moves; a move is blocked if the segment between
the two voxel centres crosses a barrier polygon. Regions below 0.1 % of the
tank volume are dropped. Ring coverage uses 72 azimuth bins of the contact
vertices around `axis`.

Test: `gui/tests/test_topology.cpp`, suite `topology`: a sphere tank with a
small centred gas sphere (1 region, no contact); with a gas disk spanning the
tank (2 regions, ring closed, severed); with the same disk and a vane plane
through the axis (still 2 regions); a gas sphere touching the wall at one
point (contact, ring open, 1 region). Voxel volumes within 2 % of exact.

Commit: `feat(fluid): classify gas and liquid topology`

### Task 32: Topology acquisition and `topology_get`

Tier C. Size: 2-3 files, about 300 lines.

Read: `gui/fluid/topology.h`; `planning/gui/protocol.md` "Element pages"
section (facet `corners` and bodies); `gui/fluid/geometry.h` (find the tank
signed-distance or containment helper with `rg -n "inside|distance" gui/fluid/containment.h gui/fluid/geometry.h`).

Create `gui/mcp/tools_topology.cpp` (toolset `design`): `topology_get
{session, gas?, voxels?}`: page through facets of the gas body and their
vertices (element pages, at most 200 per request), build `TopologyInput` from
the design's tank and vanes, classify, and return the result with
`"advisory": true` and the voxel size. Also expose
`Mcp::acquireTopologyInput(Workspace &, const FluidDesign &, ...)` for Task
24.

Test: a real-engine check added to `test_mcp.py` (group 8): a sphere tank
with a centred gas sphere at fill 0.45 and zero acceleration is 1 region and
not severed.

Commit: `feat(mcp): report topology of a converged state`

### Task 33: Volume moments in results and tools

Tier B. Size: 2 files, about 200 lines.

Read: `gui/fluid/bodymoments.h`, `gui/fluid/centroidresults.cpp` lines 1-60,
`gui/fluid/results.h`.

Add `moments_get {session}` (toolset `design`): for every body, V, M_x, M_y,
M_z and the centroid, from the moment quantities that D-191 already emits
(`bodyMomentQuantities`), as engine decimal strings converted to physical
units. Add the same table to `results_get`.

Test: `test_mcp.py` group 9: a zero-g centred gas sphere has |M|/(V·R) below
1e-10 (the shape of thesis Table 3.1).

Commit: `feat(mcp): report volume moments`

## Phase P6: research project, MATLAB and figures

### Task 34: Research project library

Tier B. Size: 3 files, about 400 lines.

Read: plan sections MR-12 and 6; `research/veal-2026/research.json` (first
120 lines).

Create `gui/research/project.h`/`.cpp` (pure QtCore):

```cpp
namespace Research {
struct Gate { QString kind; std::optional<double> tolerance; QString fixedAt; };
struct Target { QString id, chapter, tool, what, result, status, review; QStringList figures, variants; QJsonObject published, trace; Gate gate; };
struct Project { QString directory, id, title; QJsonObject source, budget; QJsonArray assumptions, discrepancies; QVector<Target> targets; };
std::optional<Project> loadProject(const QString &directory, QString *error);
bool saveProject(const Project &, QString *error);       // preserves unknown keys and key order of the loaded file
struct Evaluation { QString status; QString detail; };
Evaluation evaluateTarget(const Target &, const QJsonObject &resultFile);   // gate kinds of plan 6.2
}
```

`evaluateTarget` returns `needs_review` for `review` and for
`overlay_approved` without `trace.approved_by`; `matched` or `discrepancy`
for numeric gates; a null tolerance gives `needs_review` with "tolerance not
fixed yet".

Test: `gui/tests/test_research.cpp`, suite `research`: load the Veal project;
round trip preserves bytes when nothing changed; each gate kind.

Commit: `feat(research): add the research project library`

### Task 35: Research tools and report

Tier B. Size: 2 files, about 400 lines.

Read: `gui/research/project.h`, `gui/mcp/runstore.h`.

Create `gui/mcp/tools_research.cpp` (toolset `research`): `project_open
{path}` (adds the folder as a writable root only if the user started the
server with it or confirms), `project_create {path, title}`, `target_list
{status?, tool?}`, `target_get {id}`, `target_evaluate {id}` (reads the
result file, applies the gate, writes the status), `assumption_add`,
`discrepancy_add` (and `discrepancy_update {id, status, evidence}`),
`ledger_query {target?, kind?, last?}`, `figure_register {target, files}`,
`report_build {format: "md" | "html"}` writing `reports/replication.md`
(and `.html`): a summary table of targets, each target's published and
replicated values, the gates, discrepancies, assumptions and run
provenance. Resource `evolver://project/{path}` serves project files read-only.

Test: suite `mcpResearch` on a temporary copy of the Veal project.

Commit: `feat(mcp): add research project tools and reports`

### Task 36: MATLAB contract library

Tier B. Size: about 7 files, MATLAB and docs.

Read: plan MR-13 and section 6.4.

Create under `research/lib/matlab/`: `ev_read_inputs.m` (`jsondecode` of
`data/inputs/<T>.json`), `ev_write_result.m` (writes the 6.4 schema with the
script path and its SHA-256 from `fileread` plus Java `MessageDigest`, and
`version('-release')`), `ev_read_table.m` (`readtable` with
`VariableUnitsLine` taken from the `name [unit]` headers and the sidecar),
`ev_write_table.m`, `ev_project_root.m`, and `tests/test_ev_io.m` (a
`matlab.unittest` test that round trips a result and a table in `tempdir`).
Create `doc/agent/matlab-contract.md` (served later as
`evolver://guide/matlab-contract`): the file contract, the naming
convention `matlab/R<id with dots replaced by underscores>.m`, and how the
agent runs scripts through the MATLAB MCP server (`run_matlab_file`,
`run_matlab_test_file`).

Check: `matlab -batch "addpath('research/lib/matlab'); results = runtests('research/lib/matlab/tests'); assert(all([results.Passed]))"`.

Commit: `feat(research): add the MATLAB file contract library`

### Task 37: Figure crop and curve tracing

Tier C. Size: 4 files.

Read: plan MR-14.

Create `research/tools/pdf_figure.py` (run with `py -3 -I`): arguments
`--pdf`, `--page` (1-based), `--bbox x0,y0,x1,y1` in PDF points or
`--whole`, `--dpi 300`, `--out`; uses PyMuPDF; also `--list-images PAGE` to
print image boxes. Create `research/lib/matlab/digitize_curve.m`:
`trace = digitize_curve(image, calibration, options)`, where `calibration`
has four pixel points with values (two per axis, linear or log), `options`
has `color` (RGB), `tolerance`, `xRange` and `columnStep`; it masks pixels
near the colour, takes the median row per column, maps to data units, and
writes `trace.csv`, `calibration.json` and `overlay.png` (trace drawn over
the image). Create `research/lib/matlab/tests/test_digitize.m`: plot a known
curve with MATLAB, save the PNG, trace it, and require a maximum error below
0.5 % of the y range.

Check: the MATLAB test; `py -3 -I research/tools/pdf_figure.py --help`.

Commit: `feat(research): add figure crop and curve tracing tools`

## Phase P7: GUI

### Task 38: Discovery, AutomationHost and the relay

Tier C. Size: 5 files, about 400 lines.

Read: `gui/mcp/mcpserver.h`, `gui/mcp/stdiotransport.h`,
`gui/mcp/app/main.cpp`; plan MR-1 and MR-8.

Create `gui/mcp/discovery.h`/`.cpp`: discovery files in
`%LOCALAPPDATA%/SurfaceEvolver/agents/<pid>.json` with `pipe`, `token` (32
random bytes, hex), `catalog`, `document`, `pid`; written with user-only
permissions (`QFile::setPermissions` owner read/write); removed on exit;
stale files (dead pid) are ignored and deleted. Create
`gui/automationhost.h`/`.cpp` (GUI side): a `QLocalServer` with
`UserAccessOption`, started only when Preferences › Automation allows it
(Task 40); the first line from a client must be
`{"evolver_attach": 1, "token": "...", "client": "..."}`; then lines go to a
GUI-hosted `McpServer`. Create `gui/mcp/relay.h`/`.cpp`: `--mode attach`
connects to the newest live discovery file (or `--attach PID`), sends the
handshake and copies lines both ways; `--mode auto` attaches if a window
accepts, else runs headless and logs which.

Test: suite `mcpDiscovery` (write, read, stale cleanup, permissions); the
relay is tested in Task 51.

Commit: `feat(mcp): attach agents to a running window`

### Task 39: ShellWorkspace and agent origin

Tier C. Size: 3 files, about 300 lines.

Read: `gui/mcp/workspace.h`; `gui/shell.h` lines 160-240 and 410-460
(dispatch, applyDesignEdit); in `gui/shell.cpp` the body of `Shell::dispatch`
(search `bool Shell::dispatch`).

Create `gui/shellworkspace.h`/`.cpp`: implements `Workspace` with id `gui`
over `Shell::dispatch(command, "Agent (<client>)")` and
`Shell::applyDesignEdit(after, what)`; completion comes from the engine
boundary the Shell already observes. `busy()` is true while the user's own
command runs or a command dialog or modal dialog is open; an agent call
waits up to 30 s and then returns `busy`. Register it in the GUI-hosted
`SessionManager` when an agent attaches.

Test: covered by the attach route (Task 51). Build and run all unit suites.

Commit: `feat(gui): let attached agents use the shared dispatcher`

### Task 40: Consent dialog and Preferences › Automation

Tier B. Size: 4 files, about 350 lines.

Read: mockup screen 6 (described in plan section 9); the existing
preferences code (`rg -n "Preferences" gui/shell.cpp`, first hits only,
about 60 lines); `gui/responsive.h`.

Create `gui/consentdialog.h`/`.cpp` (client name, relay process id, project
folder, what it can and cannot do; Deny, Allow once, Allow for this session)
and the Automation page: allow attach, ask before new clients, project
folders, budget (engines, longest job, disk, sweep points without asking),
"ask me before" (overwrite, over budget, each solve or sweep), and the
sandbox note. Settings persist with `QSettings` under `automation/`. Add
`ActionSpec` rows `automation.preferences` and a `commands/coverage.csv` row
`automation.connect` (status: implemented, route Task 51). Add MCP
elicitation for `ui_ask` and confirmations when the client declared the
`elicitation` capability; otherwise return `needs_confirmation` and show the
question in the Agent dock (Task 41).

Commit: `feat(gui): add agent consent and automation preferences`

### Task 41: Agent dock and ribbon chip

Tier B. Size: 5 files, about 400 lines.

Read: mockup screen 1 (plan section 9); `planning/gui/chrome-spec.md`;
`gui/docktitle.h`; how another dock is created
(`rg -n "designPanelDock\(" gui/shell.cpp`, first hit, 40 lines).

Create `gui/agentlog.h`/`.cpp` (pure model: call rows with time, tool,
argument summary at most 80 characters, outcome, duration; pending questions;
budget usage) with suite `agentLog`, and `gui/agentdock.h`/`.cpp`: client
line, project line, three budget tiles, pending question card with buttons,
call log list, Pause (queue calls), Stop job (cancel the current job) and
Revoke (disconnect and remove the session). The ribbon chip reads
"Agent · <client> · connected | working | paused" and opens the dock. Add
`ActionSpec` rows `agent.dock`, `agent.stop`, `agent.pause`,
`agent.revoke` and the coverage row `automation.agent`. Use Theme tokens only.

Commit: `feat(gui): add the Agent dock and chip`

### Task 42: FLUID › Acceleration field UI

Tier B/C. Size: 4 files, about 400 lines.

Read: mockup screen 2; in `gui/fluid/designpanels.cpp` the gravity section
(search `Gravity` and read about 80 lines around the first section builder
hit); `gui/fluid/fieldlabels.h`; `gui/fluid/orbit.h`.

Create `gui/fluid/accelerationpanel.h`/`.cpp`: the field model buttons (Off,
Uniform, Orbital gravity gradient, Uniform + gradient), Orbit (body, altitude,
μ, body radius, ω readout), Orientation (radial axis presets z, y, custom;
vehicle CM), Energy coefficient (hydrostatic default, published, with the D-01
note), Tidal model (radial, full), readouts (a_gg at the tank extremity,
Bo_gg, regime) and the read-only generated-energy preview. Every change is
one `Shell::applyDesignEdit`. Replace the old gravity section with this panel
(uniform settings stay inside it). Relabel the `design.gravity` ribbon action
"Acceleration" (id unchanged) and add the coverage row
`design.acceleration`. Add a display-only field-arrow overlay to the Design
view (toggle "Show field arrows"), drawn with the existing overlay layout
(`gui/fluid/overlaylayout.h`), labelled as display only.

Create `gui/verify_accelerationui.cpp` with `--verify-acceleration-ui DIR`:
set each model through the production controls, Apply, check the generated
datafile contains or omits `ggrad_`, check readouts against `orbit.h`, and
capture the panel at scales 1, 1.5 and 2.

Commit: `feat(gui): add the acceleration field panel`

### Task 43: Critical fill UI and Results cards

Tier B/C. Size: 5 files, about 450 lines.

Read: mockup screen 3; `gui/fluid/sweeppanel.cpp` lines 1-120;
`gui/fluid/resultspanel.cpp` (search the first card builder, about 80
lines); `gui/mcp/tools_criticalfill.cpp`.

Add a mode switch to the Study › Sweep section (Fill sweep, Critical fill,
Parameter grid). Create `gui/fluid/criticalfillpanel.h`/`.cpp`: gas body,
event, bracket, tolerance, engines in parallel, start shape, convergence,
contact tolerance; Run, Stop, Copy as JSON (the same spec `critical_fill_find`
takes), Open folder; the probe table and the bracket strip. The panel runs the
same job code as the MCP tool (call the shared function, not the tool). Add
Results cards "Topology" and "Volume moments" (engine values, the advisory
label, and the "Attach to target evidence" button when a research project is
open). Rows `design.critical_fill`, `design.topology`.

Create `gui/verify_criticalfill.cpp` with `--verify-critical-fill DIR`: a
sphere tank R = 1 with a centred gas bubble and a gradient field strong
enough to sever between fills 0.3 and 0.9; run the panel; the bracket width is
at most the tolerance; the table matches `sweep` run records; captures at
three scales.

Commit: `feat(gui): add critical fill and topology results`

### Task 44: RESEARCH task tab and Research dock

Tier B/C. Size: 5 files, about 450 lines.

Read: mockup screen 4; in `gui/fluid/designworkspace.cpp` the
`designTasks` table (search `const DesignTask designTasks`) and how a task
tab is added to the ribbon (search `addGroupWidget("STUDY"`);
`gui/research/project.h`.

Add the RESEARCH task (sixth tab) with groups PROJECT (New, Open, Manifest),
REPLICATION (Scoreboard, Figures, Discrepancies), AGENT (Agent dock, Connect
an agent…) and REPORT (Build report). Create
`gui/researchpanel.h`/`.cpp`: the scoreboard table (ID, Target, Tool,
Published, Replicated, Gate, Status chip), filters (All, Evolver, MATLAB),
"Run selected with agent…" (copies a prompt for the attached agent to the
clipboard and shows it in the Agent dock), the discrepancy log, the
assumptions and "Open ledger". It reads the project through
`Research::loadProject` and reloads on `QFileSystemWatcher` changes; edits
(review approval, discrepancy status) go through `saveProject`. Rows
`research.workspace`.

Create `gui/verify_researchui.cpp` with `--verify-research-ui DIR` (opens a
copy of the Veal project, checks the row count, a status change on disk
appears within 2 s, a review approval writes the file) and captures.

Commit: `feat(gui): add the RESEARCH tab and dock`

### Task 45: Figures view and Connect dialog (checkpoint C)

Tier B. Size: 5 files, about 400 lines.

Read: mockup screens 5 and 6; `gui/researchpanel.h`.

Create `gui/figurespanel.h`/`.cpp`: three panes (published crop, trace
overlay with calibration summary and the "check against text" value,
replication image), Approve trace (writes `trace.approved_by` with the
Windows user name and the time, and the SHA-256 of `trace.csv`), Edit
calibration (opens `calibration.json` in the system editor), Reject; metrics
table from the result file; Evolver figure pairs (published crop and a
viewport capture taken with a saved view). Create `gui/connectdialog.h`/`.cpp`:
the three steps of mockup screen 6 with this install's real paths, Copy
buttons, "Copy Claude Desktop config" and "Test connection" (starts
`evolver-mcp --version`). Rows `research.figures`, `help.connect_agent`.
Extend `--verify-research-ui` with an approval in the Figures view.

Collect the captures of Tasks 41-45 at scales 1, 1.5 and 2 into
`planning/agent/validation/checkpoint-C/` (compact list plus the paths in
the build tree) and stop for user review.

Commit: `feat(gui): add figure review and the connect dialog`

## Phase P8: replication campaign

These cards are executed by an agent that uses the built system through MCP
(Evolver server attached or headless, plus the MATLAB MCP server). They
write research files, not product code. If a product bug blocks a target,
report NEEDS_CONTEXT with the tool call and its result; do not patch product
code inside a campaign card.

### Task 46: Vane geometry spike and Chapter 3 designs

Tier C. Size: research files only.

Read: `research/veal-2026/README.md`; thesis §3.3-3.5 and Figs. 3.9-3.14
(PDF in `source/`, look at the page images); `gui/fluid/templates/15-zero-vane-tank.fe`
header comment; `evolver://guide/research`.

Build with MCP tools and save under `research/veal-2026/designs/`:
`sphere-R0.1.fe`, `sphere-R4.5.fe`, `sphere-R9.fe`, `capsule-R4.5.fe` (all
DomedTank, liquid LOX per A-01, gas bubble, contact angle 0, gradient field
Earth 320 km axis z, CM at the tank centre), plus the vane variants: four
simple vanes spanning 70 % of the tank length, the full vane offset 0.9R, and
the asymmetric vanes for the horizontal capsule. For each vane design, write
in `research/veal-2026/designs/VANES.md` which existing zero-vane features
were used, what was read from which figure, and what could not be built. Add
an assumption for each guess. A missing feature is recorded as a new
discrepancy or a follow-up item, not built here.

Commit: `research(veal): add Chapter 3 designs and vane notes`

### Task 47: Chapter 3 runs

Tier C. Size: research files only.

Read: `research/veal-2026/research.json` targets R3.1-R3.9; designs from Task
46.

For each Chapter 3 target and each variant (`published`, `hydrostatic`): run
the solves, critical-fill jobs, moments and topology through MCP; replay each
reported run in the CLI (`replay_cli`); capture the viewport views that match
the thesis figures (front and isometric, saved views); write
`data/results/<target>.result.json` with `producer.tool: "evolver"`, the run
ids and both variants; run `target_evaluate`. Fix tolerances at the first run
where the target has none, with the reason. Run the σ and ρ sensitivity sweep
for R3.2 (σ ± 20 %, ρ ± 10 %) for D-04. Update D-01 and D-03 with evidence.

Commit: `research(veal): run the Chapter 3 targets`

### Task 48: Chapter 2, Appendix A.5 and Chapter 4 in MATLAB

Tier C. Size: research files only.

Read: `doc/agent/matlab-contract.md`; thesis Ch. 2, App. A.5, Ch. 4,
Tables 4.1-4.4, Listing A.1.

Write `matlab/R2_1.m`, `R2_2.m`, `RA_5.m`, `R4_1.m` to `R4_6.m` with their
`data/inputs/*.json`, following the contract. For R4.1 run both area
variants (D-02). Crop thesis Figs. 4.2 and 4.3 with `pdf_figure.py`, trace
them with `digitize_curve.m`, register the figures, and ask the user to
approve the overlays in RESEARCH › Figures before computing MAPE and RMSE.
Run every script through the MATLAB MCP server, then `target_evaluate`.

Commit: `research(veal): replicate Chapters 2 and 4 in MATLAB`

### Task 49: Chapter 5 in MATLAB

Tier C. Size: research files only.

Read: `doc/agent/matlab-contract.md`; thesis Ch. 5, Tables 5.1-5.3, Listing
A.2, Eqs. 5.1-5.24.

Write `matlab/R5_1.m` to `R5_7.m` (steady ODE with `ode45` and the 1e-6 m
stop; the Lax-Wendroff transient with F_mult 2.5 and cyclic boundaries; the
gg sign of Eq. 5.19; LOX and CH4 at Earth 80 km, Moon 50 km, Mars 125 km
using ω from `acceleration_compute`). Trace Figs. 5.6 and 5.14 for overlay
gates. Record the volume loss of the non-conservative form (§5.8.1). Run
through the MATLAB MCP server and evaluate.

Commit: `research(veal): replicate Chapter 5 in MATLAB`

### Task 50: Appendix A.6-A.8 and the report (checkpoint D)

Tier C. Size: research files only.

Write `matlab/RA_6.m` and `RA_7.m`, run and evaluate them. Then
`report_build` (Markdown and HTML) and review it: every target has a status,
every discrepancy has evidence and a conclusion, and Chapter 3 shows both
coefficient variants side by side. Write
`planning/agent/validation/checkpoint-D/checks.txt` (targets by status, open
discrepancies) and stop for user review. The user decides how D-01 is
communicated to the thesis author.

Commit: `research(veal): add appendix targets and the replication report`

## Phase P9: release

### Task 51: Same-output and attach routes

Tier C. Size: 2 files, about 400 lines.

Read: `gui/shellworkspace.h`, `gui/mcp/headlessworkspace.h`,
`gui/mcp/relay.h`, an existing real-window route's entry (about 60 lines).

Create `gui/verify_agentattach.cpp` with `--verify-agent-attach DIR`: start
the GUI with automation allowed, start `evolver-mcp --mode attach` as a child
with a scripted client (a JSON-lines file), accept consent through the
production dialog, then check: History shows `Agent (<client>)`; a
`design_edit` is one Undo entry and Undo restores the document bytes; Stop
cancels a solve; Pause queues; Revoke disconnects; Deny refuses everything;
a call waits while a command dialog is open and then returns `busy`. Same
output: for templates 01-15 and the Veal designs, `design_generate` through
the attached window and through a headless session produce identical bytes.
Append the route to `regression-routes.txt`. Run the affected regression
routes (`regressions.ps1` with the route list) and record results.

Commit: `test(gui): verify attached agents and same-output generation`

### Task 52: Docs, guides and skills

Tier B. Size: docs only.

Write: `doc/agent/research.md` (served as `evolver://guide/research`: project
layout, budget, run rules, gates, discrepancy logging, the MATLAB handoff),
`doc/agent/fluid-statics.md` (served as `evolver://guide/fluid-statics`:
intake checklist, scales, acceleration fields including D-01, solve and
verify), a user-guide chapter "Automation and AI agents" in
`gui/user-guide.html`, `gui/README.md` sections for `evolver-mcp` and the
RESEARCH tab, `.claude/skills/evolver-research/SKILL.md` (for agents that use
Evolver for research), `.mcp.json` registering a local build
(`build-mcp-gui/gui/bin/evolver-mcp.exe --mode auto --project research/veal-2026`),
and `CLAUDE.md` "Automation and MCP" (a short section with pointers, no
counts). Register the two guide resources in the server.

Check: every path in these files exists; `git diff --check`.

Commit: `docs(mcp): add agent guides, skills and user documentation`

### Task 53: Package, coverage and status

Tier B. Size: packaging and planning files.

Read: `packaging/windows/stage.ps1` (search `evolver-gui.exe` to find where
executables are staged); `planning/gui/validation/V14-coverage.py` usage
(first 30 lines).

Stage `evolver-mcp.exe` and `doc/agent/` with manifest hashes; regenerate
coverage with `V14-coverage.py`; run the full route batch, the protocol
tests, `test_mcp.py`, the numerical comparison and the CLI smoke; record
results in `planning/agent/validation/P9/checks.txt`; add a dated entry at
the top of `planning/gui/STATUS.md`. Do not install or publish.

Commit: `build(package): stage evolver-mcp and record release checks`

### Task 54: MCP 2026-07-28 support (optional)

Tier C. Size: 2 files, about 200 lines. Run only when the user's MCP clients
support the 2026-07-28 revision.

Read: the 2026-07-28 specification's changes for `server/discover` and
per-request capability negotiation; `gui/mcp/mcpserver.cpp`.

Add `server/discover`; accept requests without `initialize` that carry the
2026-07-28 version; keep 2025-11-25 working. Extend `test_mcp.py` with a raw
JSON-lines check for the new method.

Commit: `feat(mcp): support the 2026-07-28 protocol revision`
