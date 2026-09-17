# Engine protocol and state machine ? v1

Status: **frozen v1**, phase-04 transport gate. This freezes the envelope,
transport rules and scheduling contract, not the unimplemented real-engine
adapter or the phase-08 primitive layout. Evidence: [validation.md](validation.md),
[session 04](sessions/04.md), [coverage](../../gui/protocol/coverage.csv).

## Boundary and implementation

One Qt workspace launches one isolated native C process. The engine's one owner
calls the existing interpreter and accesses `web`. IPC receipt, transcript
capture and the writer run independently of the owner. No C recovery jump crosses
C++ lifetimes. The GUI retains no second simulation model.

Phase 04 supplies a reusable C incremental frame decoder and cJSON encoding /
strict JSON preflight in [gui/protocol](../../gui/protocol/README.md), a native C
mock engine, and a development-only Python client/mock-output fixture. The mock
selects a scenario at launch and echoes opaque input. It does not evaluate Evolver
commands. Phase 05 adds the real C owner adapter in `src/bridge.c` and the Qt
QProcess/controller in `gui/engine.cpp`. Production state/geometry snapshot
assemblers remain later phases. The main console route uses this frozen contract;
phase 06 completes nested contexts and cooperative cancellation.

Select **cJSON 1.7.19**, vendored unchanged with MIT license and hashes in
[vendor manifest](../../gui/protocol/vendor/README.md). C remains C; Qt uses its own
JSON facilities later. Do not change cJSON global allocation hooks or locale after
starting receiver threads. Parse errors are per-call outcomes; do not use its
global error pointer. Serialize a given connection through one receiver and one
writer. cJSON is not a UTF-8, schema or transport validator; the wrapper performs
those checks. The C shape validator and [JSON Schema](../../gui/protocol/schema.json)
record every required message field. State, direction, integer range and byte
limits below are additional normative constraints.

## Private connection and transcript

Use a loopback TCP control socket (Winsock2 on Windows, BSD sockets on Unix).
The launcher binds IPv4 `127.0.0.1` to an ephemeral port before spawning, passes
port and a freshly generated 128-bit random session token through explicit
arguments, and accepts the child's connection. The first message validates the
token before any model input is accepted. Never listen on a wildcard address.
Each launch has a new token; a disconnected socket is never resumed. This is
local process isolation, not a remote service or a security boundary against
other processes with access to the same user's launch arguments.

`stdout` and `stderr` are independent transcript byte streams, never control
channels. Drain both concurrently even while running, waiting for input or
closing; neither stream's arrival orders events on the other stream. Direct
writes, redirection and pipes retain CLI behavior. Text resembling a header or
JSON has no protocol meaning. Decode display text incrementally, retaining raw
bytes and the negotiated engine transcript encoding; invalid bytes may display
replacement characters without changing control framing. Structured diagnostics
carry execution attribution; arbitrary transcript bytes have no authoritative
execution ID or global ordering.

Production launch uses an absolute executable, an argument list, explicit working
directory and `EVOLVERPATH` (native semicolon separators; Unix colons). Avoid a
shell. Unicode/spaced paths must survive GUI launch and native file APIs; phase
04 tests Unicode transport strings, not the legacy engine's Unicode file-opening
support. Give stdin EOF: all interactive replies go through control. Inherit only
required stream/socket handles. Phase 05 must provide child/job cleanup (Windows
Job Object kill-on-close), startup timeout and mismatch UI. A test fixture port
and constant token are deliberately reproducible, not production credentials.

## Framing and encoding

Every frame starts with this 12-byte header. Integers are unsigned, big-endian.

| Offset | Bytes | Meaning |
| --- | --- | --- |
| 0 | 4 | ASCII `EVG1` |
| 4 | 2 | protocol major version, exactly 1 |
| 6 | 1 | kind: 1 JSON control, 2 binary geometry chunk |
| 7 | 1 | reserved, exactly zero |
| 8 | 4 | payload byte count, excluding header |

TCP reads/writes may split any byte or combine many frames. Keep at most one
bounded incomplete frame. Validate header before allocating body; no zero-length
frame, BOM, compression or delimiter framing. A wrong magic/version/reserved
byte/kind, oversized body, invalid body, sequence violation or EOF inside a frame
is terminal. Discard incomplete transactions and close; never scan for a later
magic string. A best-effort framed `protocol_error` may precede close, but is not
required when the header itself cannot be trusted.

Control body is one complete UTF-8 JSON object, maximum **65,536 bytes**. Require
valid scalar Unicode: reject overlong UTF-8, surrogate code points, out-of-range
scalars, unmatched escaped surrogates, and NUL (raw or `\u0000`) in keys/strings.
Surrogate pairs for supplementary characters are valid. Reject duplicate keys,
trailing non-whitespace, non-JSON number syntax and non-finite JSON numbers.
Allow only JSON whitespace. Maximum container nesting is 16; maximum syntax
budget is 2,048 values plus object keys. These limits apply before C allocation.
Every `payload.text`, including optional diagnostic/prompt/echo text, is at most
**16,384 UTF-8 bytes**. Split long diagnostics into separately sequenced events;
stdout/stderr remain streaming transcripts. Authoritative REALs never use JSON
numbers: use decimal strings with `real_format` metadata (`kind`, `bytes`,
`decimal_digits`, `radix`). Finite values use enough significant digits for that
build's round trip (double: 17); special values are exactly `nan`, `+inf`, `-inf`.
Metadata and value entries are capability-specific state payloads; phase 07 must
measure REAL/ID preservation rather than converting through GUI doubles.

### Envelope and IDs

All control messages require `protocol_version` (JSON number equal to 1),
`message_type`, `session_id` (32 lowercase hexadecimal characters), `sequence`
and object `payload`. Every ID/counter is a canonical decimal **string** in
`0..18446744073709551615`: no signs, leading zeros, fractions or exponent.
Sequence begins at 1 independently in each direction and increments exactly
once per frame, including binary chunks. On overflow, retire the session.
Optional additional fields are allowed; unknown families/wrong directions are
terminal. Unknown optional capability features can be ignored. An extension
cannot alter required field meaning, limits, kinds or state semantics within v1;
such a change requires a new major version and a new adversarial gate.

The client sends `hello` first with `role=client`, `versions=[1]`. Engine replies
`capabilities` with selected version 1, role `engine`, build identifier, current
state and features array. The mock declares `role=mock_engine` explicitly. No
input before negotiation. The production GUI requires role `engine`; only the
development fixture client accepts `mock_engine`. No fallback to prompt scraping
on incompatibility.
Features unavailable in the build are disabled; arbitrary JSON is not an engine
command API.

`request_id` is assigned by the GUI, positive and increasing for new requests.
All chunks of one submission use the same request. Query requests also consume
new request IDs. `execution_id` is assigned by the owner, positive and increasing
when assembled input actually starts. Replies/cancel use the active request and
execution; they do not create another execution. Request zero denotes engine-
origin startup/model-name work. Zero execution/request together are reserved for
unsolicited boundary prompts/diagnostics while no execution is active: a NO_MODEL
file-name prompt uses R=0,E=0, and its reply echoes those IDs. When that reply
actually starts a load, the owner assigns a new positive E and emits
command_started with R=0; subsequent events/cancel identify that startup-origin
execution. Console/model-action requests remain positive. `prompt_id` is positive and never
reused in a session, even after recovery. Prompt replies must match session,
request, execution, generation, prompt and engine-declared input context.

`model_generation` is zero before the first model and increases whenever the
owner resets/replaces/discards the model, including failed loads that destroy old
state. Publish `state_invalidated(reason=model_replaced)` for the new generation
before any new-generation snapshot. Old IDs, selections and queued answers are
invalid. `state_revision` increases after every potentially mutating execution
boundary, including partial failure; it may reset to zero in a new generation.
`geometry_revision` increases for each display snapshot in a generation; changing
view/display may change geometry without changing numerical state. Snapshot IDs
increase and are not reused. Reject stale generation/revision instead of guessing.

### Required message fields

The machine-readable schema defines shape. This table adds direction/semantics.
`R/E/G/S/V/P/B` mean request/execution/generation/state revision/geometry
revision/prompt ID/snapshot ID in the envelope; all are decimal strings.

| Family | Direction | Envelope beyond common | Required payload and meaning |
| --- | --- | --- | --- |
| hello | client ? engine | ? | role, versions; as above |
| capabilities | engine ? client | ? | selected_version, role, state, build, features |
| protocol_error | either | ? | code string, fatal boolean; a fatal error closes session |
| submit_input | client ? engine | R,G | input_context, text, chunk_index string, final boolean |
| prompt_reply | client ? engine | R,E,G,P | input_context, text; exactly one active prompt |
| command_started | engine ? client | R,E,G | state = RUNNING or RUNNING_GRAPHICS |
| input_needed | engine ? client | R,E,G,P | state, input_context, text |
| command_finished | engine ? client | R,E,G,S | outcome = ok/error/cancelled, boundary; error does not imply rollback |
| diagnostic | engine ? client | R,E,G | severity = info/warning/error, code string, text |
| state_invalidated | engine ? client | G,S | reason string; model_replaced changes generation |
| state_snapshot | engine ? client | G,S | state, values object, real_format object; authoritative safe boundary |
| geometry_begin | engine ? client | G,S,V,B | chunk_count, byte_count strings, encoding string |
| geometry_end | engine ? client | G,S,V,B | empty object; commits matching transaction |
| query_state | client ? engine | R,G | empty object; safe-boundary query, not Evolver source |
| query_selection | client ? engine | R,G,S | elements array |
| selection_snapshot | engine ? client | R,G,S | elements array; query response |
| cancel_request | client ? engine | R,E,G | empty object; out-of-queue route |
| cancel_ack | engine ? client | R,E,G | status = observed; owner checked a safe point |
| shutdown / shutdown_ack | client ? engine / engine ? client | ? | empty object |

Selection entries are capability-specific objects retaining element type, packed
oriented ID as a decimal string, generation and copy identity. Queries never
mutate state and are rejected while executing or waiting. State snapshots may
include their query's R to correlate an optional response. Phase 07/09 must freeze
and test state/selection payload contents; these do not change the v1 envelope.

### Input chunks and geometry transactions

One logical submission is at most **1 MiB**, at most **64 chunks**, each text
chunk at most 16 KiB. Indices begin at zero, are consecutive, and all chunks match
request/generation/context. Non-final chunks must be nonempty; chunk 63 must be
final. Only one submission can assemble at once. Execute nothing until final
input validates. Concatenate bytes with no added newline or Unicode normalization.
Then the phase-05 adapter feeds the existing input machinery in its expected
buffer/MOREIN units, preserving newline and long-input semantics. Do not build
another parser. Empty final input is valid. `input_context` is main or graphics
for boundary submissions; continuation/value/file_name/choice/help/other are
engine-issued contexts answered by `prompt_reply`, never by an unrelated action.
A prompt reply is one bounded text response; if a long line needs more input,
issue the next unique continuation prompt using the existing interpreter route.

Binary kind-2 payload begins with **32 bytes**: u64 sequence, u64 generation,
u64 snapshot ID, u32 zero-based chunk index, u32 chunk count, all big-endian,
then **1..65,536 bytes** of opaque snapshot data. The session is the authenticated
connection; revisions/encoding are pinned by `geometry_begin`. At most **256
chunks / 16 MiB** in one snapshot. Count, total bytes, generation, IDs, order and
begin/end revisions must match. Reject duplicate/missing/out-of-order/overflow
chunks. Allow diagnostics and control events between chunks. Publish only on
valid end after exact total bytes and chunk count. Invalidation, recovery,
timeout and disconnect discard pending snapshots and stale editable selections.
One pending snapshot plus one visible snapshot is allowed; account for the
16 MiB join copy (maximum 48 MiB geometry storage in the Python fixture).

`opaque-v1` is **fixture-only**, never a renderer geometry capability. Phase 08
will negotiate a named primitive encoding and freeze coordinate-space/layout
rules. The engine's graphgen clipping, wrapping, symmetry and projection must
have exactly one audited boundary; the GUI must not repeat transformations.
Synthetic primitives have no editable element identity. Numerical coordinates
come from authoritative queried REAL strings, not display floats.

## States, ownership, queues and cancellation

```text
STARTING -> NEGOTIATING -> NO_MODEL (or declared loaded READY_MAIN)
NO_MODEL --file-name reply/load--> RUNNING
READY_MAIN --main submit--> RUNNING
RUNNING --more source--> WAITING_CONTINUATION
RUNNING --value/file/choice/etc--> WAITING_PROMPT
WAITING_* --matching prompt_reply--> RUNNING
RUNNING --graphics boundary--> READY_GRAPHICS
READY_GRAPHICS --graphics submit--> RUNNING_GRAPHICS
RUNNING_GRAPHICS --safe completion--> PUBLISHING -> READY_GRAPHICS
READY_GRAPHICS --graphics q/x--> PUBLISHING -> READY_MAIN
RUNNING --safe completion/recoverable error--> PUBLISHING -> READY_MAIN/NO_MODEL
READY_MAIN --q leaves surface--> PUBLISHING -> NO_MODEL
NO_MODEL --q/EOF--> SHUTTING_DOWN -> STOPPED
any live state --socket loss/crash/forced kill--> FAILED
```

A boundary reached during nested scripts/subshells is declared with the active
input context; it is not inferred from printed prompt text. The execution remains
active across nested/continuation prompts until the owner returns to its actual
completion boundary. Graphics entry can complete at READY_GRAPHICS; graphics
input then has its own execution. `command_finished` follows coherent publication
and explicitly declares the resulting boundary. `NO_MODEL` filename input is a
unique `input_needed` prompt, not a queued model action.

The transport queue holds **one assembled/in-progress input**, no backlog of
commands during RUNNING/WAITING/PUBLISHING. GUI pending actions are bounded to
32 items / 1 MiB and only dispatched at their matching ready boundary; overflow
rejects locally with a visible reason. Clearing a prompt must clear obsolete
answers. A rejected wire action may emit a recoverable protocol_error, or close
fail-closed (the mock uses fatal errors); never deliver it to an active prompt.
Queries use the owner at a ready boundary. Model edits, query handlers and graphgen
never run on the receiver thread. Internal numerical workers remain owner-managed.

Use a bounded writer queue: 128 events / 4 MiB total, reserving 16 events / 64 KiB
for prompt, completion, errors, cancellation and shutdown. No unbounded blocking
from receiver into writer/owner. Complete pending geometry may coalesce before
begin is sent; partial snapshots cannot be mixed. Already sequenced frames are
never dropped or reordered. Do not drop diagnostics/completed history: if their
reserved queue cannot drain within the write deadline, fail the connection and
report transcript/session loss instead of hanging the interpreter. Transcript
UI retains at most 2 MiB per stream plus a visible truncation counter; it still
drains discarded bytes. Optional disk logging has a separately bounded quota.

`cancel_request` bypasses all command queues. Receiver validates active IDs and
writes a C11 atomic (or Win32 interlocked/pthread-synchronized equivalent) mailbox;
only the owner maps it to the legacy break mechanism at checked safe points.
Do not send SIGINT to the GUI, enqueue Stop behind a command, call interpreter
code on receipt, or use an unsynchronized volatile flag between threads.
The owner emits `cancel_ack(status=observed)` after observing the mailbox, then
unwinds/publishes and emits `command_finished(outcome=cancelled)` at a safe
boundary. GUI remains Stopping until completion. Late/stale cancel cannot affect
a new execution. Unsupported/noncooperative legacy operations may never reach a
safe point: offer explicit force termination after 10 seconds, never claim
cancellation completed. Real flag cleanup, `prompt()` clearing breakflag,
setjmp/loadjumpbuf/subshell recovery and callback restoration are required bridge
work: phase 05 establishes owner bookkeeping/lifecycle; phase 06 completes nested
input, recovery and real Stop.

## Deadlines and disconnect recovery

Handshake: 5 seconds from spawn. Frame assembly: 5 seconds **absolute** from first
byte, not extended by a slow drip. Input assembly and geometry transaction:
10 seconds absolute from first chunk/begin. Writes that cannot progress: 2 seconds.
No running-command or human-prompt idle timeout. Implement timer checks even with
no incoming bytes; C `evg_tick` takes caller-supplied monotonic milliseconds.
The mock additionally uses a 2-second read-idle timeout to keep adversarial fixture
processes bounded; that stricter fixture timeout is not a user-session policy.
Harness socket/process waits are bounded; CTest has a 60-second outer timeout.

Shutdown is out-of-queue: receiver asks owner to stop cooperatively, then owner
acknowledges at a safe boundary and exits. Drain transcripts until child exit.
If no safe response in 5 seconds, GUI offers force close; explicit GUI exit can
terminate its own child/job. The mock has no model cleanup and acknowledges
immediately. Even clean socket EOF between frames during execution invalidates
the session (mock transport exit 0 does not mean command completion).

On disconnect/crash/protocol failure, mark FAILED, invalidate model/geometry and
all pending IDs, abandon unsent actions/replies and retain the transcript/history
with an interrupted marker. Owner must never wait forever for lost prompt input;
request stop and terminate the child/job if it cannot reach a safe exit. Reconnect
means spawning a fresh engine/session and explicitly loading a known source or
checkpoint, never replaying partially executed commands. External effects and
partial mutation are not rolled back. Do not keep stale inspector controls active.

## Phase-05 implementation boundary

`exec_commands(NULL, ...)` publishes completion only at outer stdin input with
subshell depth zero, after temporary/discard cleanup. `startup(NULL)` explicitly
publishes the filename boundary. Included datafiles, READ scripts and recursive
interpreter loops never finish an outer execution. Remaining lines in one assembled
submission execute under the same ID; lexer continuation consumes MOREIN segments.
`reset_web()` advances generation before replacement; `kb_error()` marks outcomes
and emits diagnostics before C recovery. Failed commands are not rolled back.

The receiver holds one bounded assembly, validates session/sequence/request,
generation and prompt context, and hands bytes to the owner under a mutex.
The sole writer drains 128 events / 4 MiB with the specified reserve for essential
events. Absolute frame/input deadlines run on receiver timer ticks; writes have a
two-second deadline. Transport failure closes control and wakes the owner; GUI
job cleanup also covers owners stuck in operations without a safe exit. Startup
and shutdown are bounded by five seconds in Qt. GUI drains protocol through EOF
and waits for child exit before classifying shutdown; notification ordering is
not assumed. Owner-initiated `q` exit publishes `command_finished(STOPPED)`;
client-requested shutdown additionally sends `shutdown_ack`.

Windows engine argv, fopen and wildcard lookup use wide APIs to retain UTF-8
protocol/launch paths. This is scoped to the isolated engine; legacy CLI and
other OS APIs retain their prior encoding behavior. UTF-8 is the current engine
transcript convention. Native TDM-GCC main recovery targets use the CRT's null
setjmp context after a measured RtlVirtualUnwind crash on CLI/engine LOAD;
all such targets and intervening interpreter frames are C.

Phase 06 uses the existing v1 `cancel_request`/`cancel_ack` messages. The receiver
sets a synchronized mailbox; only the C interpreter owner observes it between
complete `iterate()` calls or while waiting for a prompt reply. It emits
`cancel_ack(observed)` separately from `command_finished(cancelled)`. Cancellation
discards unconsumed lines in an assembled submission. The GUI offers explicit
force termination after 10 seconds without completion. A fresh process/session,
not replay, is the recovery path after a worker crash.

`input_needed` carries the exact engine prompt text and a declared context:
`continuation`, `graphics`, `subshell`, `file_name`, or `other` (value/help prompts).
The graphics prompt has state `READY_GRAPHICS`; `q` there returns to the loaded
surface. A nested recoverable error ends the whole active bridge execution at
the outer C target because legacy bailout clears the evaluation frame. It clears
pending replies and resumes at `READY_MAIN`; no partial command rollback is
claimed. The outer boundary still publishes completion after cleanup. The
native MinGW nested setjmp target uses the same null-context C recovery as main.
Geometry and authoritative state payloads remain phases 08 and 07 respectively.
