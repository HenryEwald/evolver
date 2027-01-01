# Engine protocol and state machine ? v1

Status: **frozen v1**, phase-04 transport gate. This freezes the envelope,
transport rules and scheduling contract, not the unimplemented real-engine
adapter or the phase-08 primitive layout. Evidence: [validation.md](validation.md),
[session 04](sessions/04.md), [coverage](../../gui/protocol/coverage.csv).

## External processes, added for MCP (D-214)

The bridge-only `--sandbox` launch option is consumed before legacy option
parsing. It refuses `system`, `shell` and piped output with recoverable errors
5901, 5902 and 5903, before creating a child process or changing output streams.
The optional `values.capabilities.external_processes` boolean is false in
this mode, with optional `external_processes_reason: "--sandbox"`; otherwise
it is true. This follows the existing flat capability map and reason convention.
Absent keys mean unknown. The CLI has no sandbox option or changed behavior.
This process restriction does not replace MCP allowed-root file policy.

The bridge-only `--data-only` launch option (D-EXP-10) makes a loaded datafile
contribute its surface only. The engine closes the file before its `read`
section runs, also through `#include` and `load`, and refuses `load_library`
with error 5904. Only in this mode the capability map has
`datafile_commands: false` and `datafile_commands_reason: "--data-only"`.
A client that needs the guarantee checks that key before it submits a file,
because an older engine ignores the option. Commands submitted later still run.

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
QProcess/controller in `gui/engine.cpp`. Phase 07 adds the authoritative state
assembler and freezes its payload; the geometry assembler remains phase 08. The main console route uses this frozen contract;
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
Metadata and value entries are capability-specific state payloads; phase 07
measures REAL/ID preservation rather than converting through GUI doubles.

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
include their query's R to correlate an optional response. The selection payload
is still open: it is frozen and tested by **phase 12 - Selection and inspector**,
which is the phase that implements picking. This note previously named phase 09,
written before the plan's phase table settled; phase 09's own card and
`GUI_PLAN.md` row exclude selection, and phase 09 changed no selection message.
Freezing that payload does not change the v1 envelope.

### State payload, frozen in phase 07

`state_snapshot.payload` carries `state`, `values` and `real_format`. `state` is
`NO_MODEL`, `READY_MAIN` or `READY_GRAPHICS`; a snapshot is published only at
those owner boundaries and, for a `query_state`, only while the owner already
waits at `READY_MAIN`. The machine-readable shape is in
[schema.json](../../gui/protocol/schema.json); `protocol.c` mirrors the required
keys so C and schema agree.

`real_format` declares this build's REAL: `kind`, `bytes`, `decimal_digits`
(round-trip significant digits, `(int)(mantissa_bits*0.30103)+2`), `radix`, and
the exact non-finite spellings `nan`, `+inf`, `-inf`. Every authoritative REAL in
`values` is a decimal string in that format; every count, ordinal and packed
element ID is a canonical decimal string. The GUI must round-trip those strings
without converting through a display float, so an unedited field committed back
sends no command and cannot change a value.

`values` always carries `model_present`, `representation`
(`none`/`string`/`soapfilm`/`simplex`), `model_type`
(`none`/`linear`/`quadratic`/`lagrange`), `counts` (`vertices`, `edges`,
`facets`, `bodies`, `facetedges`, `quantities`, `parameters`),
`detail_truncated`, and `capabilities`. With a model present it also carries
`lagrange_order`, `space_dimension`, `surface_dimension`, `total_energy`,
`total_area`, `scale`, `ambient_pressure`, `constraint_tolerance`,
`volumes_current`, `values_stale`, and the `bodies`, `parameters` and
`quantities` lists with their `*_listed` counts.

Values are read straight from `web` through the ordinary accessors. A snapshot
never calls `recalc()`, `calc_content()` or anything else that advances the
solver, so it reports that stored values are old instead of silently recomputing
them; refreshing them stays an explicit user command (`recalc`, `Q` or `v`).

One rule decides this (D-304): a value is current only if a pass computed it after
the last change that can affect it. Each quantity and method instance, and since
D-304 each body and body element record (optional field), has `stale`.
`volumes_current` is true if no body is stale. `values_stale` is true if a body or
a fixed, energy or info_only quantity is stale. Redrawing changes no value.

### Positioned annotations, added in card 21ah1 (D-108)

Card 21ah1 (D-108) adds optional positioned annotations to `values.display`:
`texts` entries contain the engine's one-based `id`, exact REAL strings `x`
and `y`, and `text`. Engines built on 2.70a also send an optional exact REAL
string `size`, the third argument to `display_text(x,y,size,string)` (D-241).
It specifies font height in window units. Absence means unknown. Coordinates are window units from lower left (0,0) to
upper right (1,1), independent of camera and model geometry. `text_count`
reports the engine count, `text_id_limit` its MAXTEXTS, and `texts_truncated`
declares whole entries omitted by the shared control-frame detail budget
(including worst-case JSON escaping). Text publication spends that budget
before other detail lists. IDs belong to `model_generation`; reload clears
them and can reuse the same number. Absent fields mean unknown. Publication
reads owner state without evaluating text or forcing a display.

Optional `display.colorfile` is the remembered backend filename. Optional
`capabilities.display_colormap` and `display_colormap_reason` report whether
the integrated renderer can apply that resource. This build publishes false:
the indexed primitive snapshot does not carry the file's RGB palette. The
engine still accepts typed colorfile assignments and retains its backend
behavior. No required v1 field, envelope, binary encoding or limit changes.

### Quantity and second-order metadata, added in phase 16 (D-053)

Each quantity row additionally carries its tolerance, volume constant, absolute
total, method count, and an ordered `methods` list.  A method row identifies the
existing method-instance name and index, its registered basic method and element
type, stored value and modulus, global/ignore flags, optional `parameter_1` and
element-modulus attribute, and staleness.  This is registry inspection; it does
not evaluate an integrand or create a method instance.

With a model present, `values.second_order` reports the exact Hessian toggles,
epsilon/slant settings, augmented-Hessian mode and active factorizer read by the
implemented engine.  Publishing it never allocates, assembles or factors a
Hessian.  `capabilities.hessian`, `histograms` and `diagnostics` describe the
ordinary built-in command forms. `metis_partitioning` alone gates METIS ordering:
a build without METIS still has its YSMP and minimal-degree Hessian paths, and a
client must not disable second-order work merely because METIS is absent.

### Redefined single letters, added in phase 11 (D-037)

With a model present, `values` also carries `redefined_letters`: an array of
one-character strings, the single letters the loaded model has given a new
meaning through `letter :::= command` (doc/single.htm). It is empty when
nothing is redefined, and it is read from the engine's own `single_redefine[]`
table with the same `start` guard `dump.c` uses; `lexinit.c` clears that table
on every load, so a reload empties the array.

This is an optional additive v1 field, allowed by the envelope rule above. It
adds no message type, changes no required field, limit or state semantics, and
a client that ignores it behaves exactly as before. A client that reads it must
treat its absence as *unknown*, not as "nothing is redefined": an engine build
that does not publish the key has not said anything either way.

Card 21af adds optional `capabilities.permload` (false in this engine) and
`capabilities.permload_reason` (both bare and permanent-defined commands raise
3364, loading nothing). Absence means unknown, as for other capabilities. The
read form displays the measured reason. This confirms the phase-21aa refusal;
it changes no interpreter behavior.

### Session logs, added in card 21af (D-104)

`values.session_logs` optionally contains `transcript` and `keystrokes`, each
with boolean `active` and string `path`, plus boolean `legacy_commands_active`
for the separate F parsed-command log (`logfd != NULL`). Its filename is not
stored in an engine global. These are the owner's `logfile_flag`,
`keylogfile_flag`, `logfilename` and `keylogfilename` at the safe boundary,
including NO_MODEL. Absence means unknown. A stopped log retains its last name;
a relative name is the spelling supplied at start, resolved by the engine then.
The names are UTF-8 under the bridge on Windows. A failed open can finish with
outcome `ok` and only a stderr diagnostic, so clients must use the published
flag. Logging appends; it does not overwrite. No command or polling is used to
collect this state.

### Working directory, added in card 21ae (D-103)

For loaded models, optional v1 fields `values.gravity_enabled` (boolean,
`web.gravflag`) and `values.gravity_constant` (decimal string,
`web.grav_const`) describe built-in gravity. A disabled constant can be
nonzero. Absence means unknown. Generated fluid potentials continue to
publish their own parameters separately.

`values.working_directory` is the engine's own current directory: where a
relative name in `read`, `load`, `dump` and the other file commands resolves
before EVOLVERPATH is searched, and what `chdir` changes. No engine command
prints it (`whereami` prints a stack trace at a debugging breakpoint), so it is
published on every snapshot, with or without a model. On Windows it is UTF-8,
read with `_wgetcwd`, and under `EVOLVER_BRIDGE` `chdir` takes a UTF-8 name
(`bridge_chdir`), like `bridge_fopen`. A failed `chdir` (ERROR 1116) leaves it
unchanged, and `q` back to NO_MODEL does not reset it.

This is an optional additive v1 field under the envelope rule above. Its
absence means unknown (an older engine, or a directory that could not be
read), never the launch directory.

### First-order solver settings, added in phase 13 (D-045)

With a model present, `values` also carries `solver`: the first-order settings
`iterate()` itself reads, plus the motion total it accumulates.

| Field | Source | Meaning |
| --- | --- | --- |
| `scale_mode` | `web.motion_flag` | `fixed` when the scale is held, `optimizing` while `iterate()` line-searches for one |
| `scale` | `web.scale` | the current scale factor (also published at the top of `values`, unchanged) |
| `scale_limit` | `web.maxscale` | the upper bound an optimized scale is clamped to |
| `scale_scale` | `web.scale_scale` | the over-relaxation factor the accepted move is multiplied by |
| `conjugate_gradient` | `conj_grad_flag` | whether conjugate-gradient directions are in use |
| `ribiere` | `ribiere_flag` | whether the Polak-Ribiere coefficient is used |
| `check_increase` | `check_increase_flag` | whether a move that raises the energy is refused |
| `jiggle`, `jiggle_temperature` | `web.jiggle_flag`, `web.temperature` | whether each move is followed by a jiggle, and its amplitude |
| `area_normalization` | `web.area_norm_flag` | whether the force is normalized by surrounding area |
| `runge_kutta` | `runge_kutta_flag` | whether the motion uses the Runge-Kutta integrator |
| `diffusion`, `diffusion_coefficient` | `web.diffusion_flag`, `web.diffusion_const` | whether each iteration diffuses first, and with what coefficient |
| `homothety` | `web.homothety` | whether a homothety is applied after each move |
| `total_time` | `total_time` | the sum of the accepted scales, not wall-clock time |

Every REAL is a decimal string in the same `real_format` spelling as the rest of
the snapshot. Nothing here is computed or refreshed: these are settings and one
accumulated total, read where the interpreter itself keeps them, so publishing
them perturbs no number.

This is an optional additive v1 field, allowed by the envelope rule above. It
adds no message type, changes no required field, limit or state semantics, and a
client that ignores it behaves exactly as before. Its absence means *unknown*,
never a default: an engine build that does not publish the key has said nothing
either way. **No second-order or Hessian setting appears here**; those belong to
phase 16 and would need their own entry.

### Mesh operation counters, added in phase 14 (D-049)

With a model present, `values` also carries `mesh_counts`: the operation
counters the interpreter itself keeps and prints ("Edges switched in
equiangulation: 12"), read where `web.h` declares them.

| Field | Source | Meaning |
| --- | --- | --- |
| `equiangulations` | `web.equi_count` | edges switched by equiangulation |
| `edge_refines`, `facet_refines` | `web.edge_refine_count`, `web.facet_refine_count` | elements subdivided by `refine` |
| `edge_deletes`, `facet_deletes` | `web.edge_delete_count`, `web.facet_delete_count` | elements removed by `delete`, `edgeweed` or `areaweed` |
| `vertex_dissolves`, `edge_dissolves`, `facet_dissolves`, `body_dissolves` | `web.*_dissolve_count` | elements dissolved by `dissolve` |
| `vertex_pops`, `edge_pops` | `web.vertex_pop_count`, `web.edge_pop_count` | elements popped by `pop`, `o` or `O` |
| `pop_tri_to_edge`, `pop_edge_to_tri`, `pop_quad_to_quad` | `web.pop_*_count` | the directed pop operations |
| `edgeswaps`, `t1_edgeswaps` | `web.edgeswap_count`, `web.t1_edgeswap_count` | edges swapped |
| `notches` | `web.notch_count` | facets notched |

Every value is a canonical decimal string, like the other counts. Nothing is
computed, reset or reported here: `web.counts_reported` and
`web.counts_changed` are not touched, so publishing a counter changes neither
what the engine prints nor when it next zeroes one.

What a number means is the engine's own meaning, and the client must not
improve on it. A counter is zeroed when that operation next runs *after* having
been reported, so the value at a boundary is the count from the most recent
batch of that operation. An operation whose element generator matched no
element runs on no element, so it zeroes nothing and the previous value stands;
a client that wants "what did this command do" must compare the snapshot before
with the snapshot after, which is what the GUI panel does. An operation that
changes no element count at all - equiangulation and the edge swaps are the
plain cases - is visible here and nowhere else in the published state.

This is an optional additive v1 field, allowed by the envelope rule above. It
adds no message type, changes no required field, limit or state semantics, and
a client that ignores it behaves exactly as before. Its absence means
*unknown*, never zero.

### Display settings, added in phase 17 (D-055)

With a model present, `values` also carries `display`: the settings the
graphics pipeline itself branches on, read where the engine keeps them.

| Field | Source | Meaning |
| --- | --- | --- |
| `clip_view`, `slice_view` | `clip_view_flag`, `slice_view_flag` | whether `graphgen()` clips with `clip_coeff[][]` or takes the `slice_coeff[]` cross-section |
| `clip_plane_count`, `coefficients_per_plane` | `MAXCLIPS`, `SDIM+1` | the shape of the two coefficient arrays below |
| `clip_coeff` | `clip_coeff[][]` | ten rows of REAL decimal strings, indexed as the command language indexes them (`clip_coeff[i][j]`, both one-based). Every plane is applied on every pass; an all-zero row leaves every point inside |
| `slice_coeff` | `slice_coeff[]` | the slicing plane's coefficients, same spelling |
| `torus_display_mode` | `torus_display_mode` | `default`, `raw`, `connected` or `clipped` |
| `transforms`, `transform_count`, `transform_depth`, `transform_expr`, `transform_generator_count`, `transform_swap_colors` | `transforms_flag`, `transform_count`, `transform_depth`, `transform_expr`, `transform_gen_count`, `transform_colors_flag` | the `view_transforms[][][]` copy expansion and where it came from |
| `edges_shown`, `triple_edges_shown`, `hidden_surface`, `bounding_box`, `full_bounding_box`, `boundary_facets`, `no_wall`, `ridge_colors`, `show_inner`, `show_outer` | `edgeshow_flag`, `triple_edgeshow_flag`, constant `true` in 2.70a, `box_flag`, `full_bounding_box_flag`, `bdry_showflag`, `no_wall_flag`, `ridge_color_flag`, `innerflag`, `outerflag` | element visibility, most of it flipped by `src/grapher.c` view_transform |
| `facet_colors`, `rgb_colors`, `shading`, `backcull`, `interp_normals`, `colormap`, `thicken`, `thickness`, `fill_color`, `background_color`, `brightness` | `color_flag`, `rgb_colors_flag`, `shading_flag`, `backcull_flag`, `normflag`, `colorflag`, `thickenflag`, `thickness`, `fillcolor`, `background_color`, `brightness` | colour and shading |
| `labels` | `labelflag` | `unset` (the PostScript writer has not asked), `none`, `id` or `original` |
| `grid_lines`, `crossings`, `ps_colors`, `visibility_test` | `gridflag`, `crossingflag`, `ps_colorflag`, `visibility_test` | PostScript writer options the engine keeps whether or not anything writes PostScript |
| `view_4d`, `smooth_graph`, `bezier_basis`, `circular_arc_draw`, `string_curve_tolerance` | `view_4D_flag`, `smooth_graph_flag`, `bezier_flag`, `circular_arc_flag`, `string_curve_tolerance` | projection and higher-order display |

Publishing this block calls no `graphgen()`, `resize()` or `update_display()`,
so a snapshot still produces no picture and perturbs no number. Every REAL is a
decimal string in the same `real_format` spelling as the rest of the snapshot.

`capabilities` additionally carries `element_id_offset_bits`,
`element_id_sign_bit`, `element_id_valid_bit` and `element_id_type_shift`: how
this build packs an element ID (`src/storage.h`), so a client can name an
element the way the interpreter prints it - `ordinal = id & ((1<<offset_bits)-1)`
and the command-language index is `ordinal+1` - instead of assuming a packing.

This is an optional additive v1 field, allowed by the envelope rule above. It
adds no message type, changes no required field, limit or state semantics, and
a client that ignores it behaves exactly as before. Its absence means
*unknown*, never a default. Settings that live only inside a screen backend
rather than in the engine (glutgraph's per-thread `facetshow_flag`) are absent
because the engine does not have them to publish.

### Source symbols and located diagnostics, added in phase 18 (D-057)

With a model present, `values` also carries `symbols`, an ordered array of
the interpreter's own named symbols, plus `symbols_listed`, the number of
rows actually published under the control-frame budget. A row carries
`name`, `kind` (`variable`, `function`, `procedure`, `array`, `quantity`,
`method_instance`, `constraint`, `boundary` or `string`), `type`, and the
`permanent` and `read_only` flags. A callable row additionally carries
`arg_count` and an `arguments` array of `{name, type}`, read from the
engine's own `procstuff` locals; an argument the interpreter does not name
is published as `argN` with type `real` rather than omitted. Internal and
unused symbols are not published. This is metadata only: nothing here is
evaluated. If a row exceeds the detail budget, its name alone may appear in
the optional space-separated `extra_symbol_names` string (D-245). This string
is limited to the remaining byte budget and 16384 bytes. `symbols_listed`
still counts detailed rows only. A client builds completion and procedure forms from the metadata
instead of parsing declarations itself.

A `diagnostic` may additionally carry `source_file`, `line` and
`source_kind` (`input`, `command_file` or `datafile`). They are captured in
`bridge_error()` from the interpreter's live source stack before
`kb_error()` unwinds it, so the file and line named are the parser's own,
never a reconstruction from transcript text. A path is published exactly as
the interpreter holds it, which for a nested `read` is the spelling that
`read` was given; a client resolves a relative spelling against the working
directory it launched the run in. Their absence means the engine did not
know the location, never a default or a guess.

Both are optional additive v1 fields, allowed by the envelope rule above.
They add no message type and change no required field, limit or state
semantics, and a client that ignores them behaves exactly as before.

### Declared constraints and boundaries, added in phase 15 (D-051)

With a model present, `values` also carries `constraints` and `boundaries` with
their `constraints_listed` and `boundaries_listed` counts, and `counts` gains
`constraints` and `boundaries`. These are the model's own *declarations*, read
exactly where `dump.c` `list_constraint()` and `list_boundary()` read them: a
slot that is not `IN_USE` is not a declaration and is skipped, as `top_dump()`
skips it.

| Field | Source | Meaning |
| --- | --- | --- |
| `constraints[].number`, `.name` | the constraint's index, `con->name` | its number, and its name when it was declared with one |
| `constraints[].global`, `.nonnegative`, `.nonpositive`, `.convex`, `.nonwall` | `con->attr` | the declaration's attribute words |
| `constraints[].energy`, `.content`, `.quantity_energy` | `CON_ENERGY`, `CON_CONTENT`, `USURPED_BY_QUANTITY` | whether the declaration carries an energy or content integrand, and whether a named quantity has taken the energy over |
| `constraints[].content_rank` | `con->content_rank` | the declared content rank, or 0 when it is negative |
| `constraints[].formula` | `print_express(con->formula,'X')` | the level-set function, as source text |
| `boundaries[].number`, `.name`, `.parameters` | `bdry->num`, `bdry->name`, `bdry->pcount` | the boundary's identity and how many parameters it takes |
| `boundaries[].convex`, `.nonwall`, `.partner_hitting`, `.energy`, `.content`, `.content_rank` | `bdry->attr`, `bdry->content_rank` | the declaration's attribute words |
| `constraints[].content_rank_signed`, `boundaries[].content_rank_signed` | the same | optional: the declared rank when it is negative (FIX-423). Prefer it to `content_rank` when it is present |
| `boundaries[].coordinates[]` | `print_express(bdry->coordf[i],'P')` | one entry per space dimension: `index` (1-based) and `formula`, as source text |

A formula is **source text, not a value**: nothing is evaluated at a coordinate
to publish it, so a snapshot still perturbs no number (D-008, D-025). It is the
interpreter's own printer's output, so it is exactly what `list constraint` and
`list boundary` print, with the printer's line breaks folded to single spaces so
the value stays one display string. It is bounded at 240 characters; when the
tail is dropped, `formula_truncated` is `true` beside it and the full text
remains available from `list constraint` / `list boundary`. A constraint or
boundary whose expression is empty carries no `formula` key at all.

`capabilities` gains `constraints`, `boundaries` and `parameters`: each is true
only when the loaded model declares at least one of them, because inspecting or
assigning one is meaningless otherwise.

The element page gains the other half of the same picture. A vertex on a
parametric boundary is *stored* as its boundary parameters - its coordinates are
whatever the boundary's coordinate functions make of them - so a vertex entry
carries `boundary_parameters`, the stored `p1 ... pn` as decimal strings, beside
its `boundary` number. An edge or facet on a boundary carries `boundary` too,
and all three carry `boundary_negative` for the `NEGBOUNDARY` attribute.

These are optional additive v1 fields, allowed by the envelope rule above. They
add no message type and change no required field, limit or state semantics, and
a client that ignores them behaves exactly as before. Their absence means
*unknown*: an engine build that does not publish `constraints` has not said the
model has none. Note that `counts` is an object whose required keys are fixed;
a client must read the keys it needs rather than compare the whole object.

`capabilities` is a flat boolean map plus `thread_count`, `real_kind`,
`max_coordinates` and `element_id_bits`. It is derived, never hard-coded: build
entries come from the compiled options (`METIS`, threads, `EVOLVER_HEADLESS`,
precision, ID width) and model entries from `web.representation`,
`web.modeltype`, `web.torus_flag`, `web.symmetry_flag`, `web.bodycount` and
`gen_quant_count`. Each model entry names the source guard that makes the
operation unavailable, so an operation the engine would refuse is reported
unavailable instead of offered.

Detail lists are bounded so one snapshot always fits the 65,536-byte control
frame and the 2,048-value syntax budget: entries are added against a token and
byte budget and `detail_truncated` is set when a list stops early. The GUI also
distinguishes an unapplied edit from an applied engine value; the engine
publishes applied values only.

D-234 adds an optional read-only numerical detail profile. Engines advertise
`values.capabilities.state_numerical_details: true`. A client may then send
`query_state.payload.detail_profile: "numerical"`, without `elements`. The
matching snapshot echoes `values.detail_profile: "numerical"` and retains
the request ID, generation, revision, exact REAL format, fixed state/settings
and numerical lists (bodies, parameters, quantities, constraints, boundaries).
It intentionally omits `display`, `symbols` and `symbols_listed`; those are
outside the selected profile. All existing frame limits remain unchanged.
`detail_truncated` still declares any budget omission within the selected
profile: a numerical response can be too large and must not be treated as
complete. No expression evaluation, recalculation or solver step occurs.

Unsupported/malformed profiles, or a profile combined with `elements`, are
refused non-fatally with `query_state_detail_profile_unsupported`. Empty
queries and ordinary boundary publications retain their existing detail
selection and never echo a profile. Clients must match the explicit response
to its request/generation/revision and keep it separate from their ordinary
GUI state; they must not clear or reinterpret an old truncation marker.
An engine without the capability retains the legacy query/refusal behavior.

D-196 measures the complete fixed snapshot before allocating the detail
budget. A requested element page reserves its first available entry before
other lists (all identities for an explicit ID query). Entry costs include
their actual constraint memberships and coordinates; the first entry does
not bypass the budget. Additional entries use the remaining space and retain
the existing `more`/`next_offset` pagination. The v1 limits and fields are
unchanged; inspection remains read-only.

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
chunks / 16 MiB** in one snapshot, unless the client raised the ceiling (D-300, below). Count, total bytes, generation, IDs, order and
begin/end revisions must match. Reject duplicate/missing/out-of-order/overflow
chunks. Allow diagnostics and control events between chunks. Publish only on
valid end after exact total bytes and chunk count. Invalidation, recovery,
timeout and disconnect discard pending snapshots and stale editable selections.
One pending snapshot plus one visible snapshot is allowed; account for the
16 MiB join copy (maximum 48 MiB geometry storage in the Python fixture).

**Larger snapshots (D-300).** A client that starts the engine with
`EVOLVER_GEOMETRY_MIB=n`, n from 17 to 128, accepts snapshots of up to n MiB in
16 n chunks. Chunk size, ordering, deadlines and every other rule are unchanged.
Without the variable, or with any other value, the 16 MiB ceiling holds.

**Simplified snapshots (D-301, additive v1).** With a raised ceiling, a surface
that does not fit is sent whole from fewer vertices instead of being cut short.
`manifest.simplified` is present only then, with header flag `0x20`:

- `source_facet_count`, `source_edge_count` (count strings): what the engine
  drew before merging.
- `region`: up to six rows `[a,b,c,d]` of REAL strings, the half spaces
  `a.x <= d` in model display space that got the detail; empty is the whole model.
- `region_exact` (boolean): no vertex inside the region was merged.

A merged facet carries the ID, colour and normal of one source facet and the
positions and IDs of real vertices. Edges carry source edge IDs, but their ends
may be other vertices.

`query_state` accepts `geometry_region: {"planes": [[a,b,c,d], ...]}` in the same
form; no rows means the whole model. The engine answers with the state snapshot,
then a new geometry transaction with the same `state_revision` and the next
`geometry_revision`. The region holds for later snapshots until it is replaced
or a new model loads. A malformed region is refused non-fatally with
`query_state_geometry_region_unsupported`.

`opaque-v1` is **fixture-only**, never a renderer geometry capability. The named
primitive encoding is `evolver-primitives-v2`, revised in phase 17 from the
`evolver-primitives-v1` frozen in phase 08 below. The
engine's graphgen clipping, wrapping, symmetry and projection have exactly one
audited boundary; the GUI must not repeat those transformations. Synthetic
primitives have no editable element identity. Numerical coordinates come from
authoritative queried REAL strings, not display floats.

### Geometry payload, frozen in phase 08

`geometry_begin.encoding` is `evolver-primitives-v2` and its payload carries a
`manifest`; the machine-readable shape is in
[schema.json](../../gui/protocol/schema.json), and `protocol.c` requires the
same manifest keys for both primitive encodings so C and schema agree.
`opaque-v1` carries no geometry and no manifest.

**Encoding revision, phase 17 (D-056).** `evolver-primitives-v2` differs from
v1 in one place: the magic is `EVGEOMS2` and the facet record is 240 bytes
instead of 216, because each corner block now also carries the `u64` packed
source ID of the facet edge leaving that corner - the same `graphdata.id` the
screen backend picks a wireframe edge by. The 88-byte edge record, the 64-byte
header, the manifest keys and the coordinate space are unchanged. Every record
size is declared in the manifest and repeated in the header, so a reader
validates the sizes it was told and rejects a layout it cannot decode rather
than misreading one. The addition is identity only: coordinates remain the
declared rendering approximation and authoritative numbers stay on the state
route.

**Coordinate space.** Snapshots are in **model display space**: after every
model-dependent step `graphgen()` performs (torus wrapping or clipping,
symmetry/`view_transforms` copy expansion, slice and clip planes, arc and
curved-element tessellation, and the homogeneous normalization that divides by
`x[SDIM]`) and **before** the interactive camera, which each device backend
applies itself. The client applies only its own camera matrix. `axis_order` is
`model`: components are `x[0]`, `x[1]`, `x[2]` in model order, not a renderer's
swizzle. `manifest.transforms_applied` names what graphgen already did, so no
transformation is applied twice and none is silently omitted.

**Approximation.** These are rendering primitives, not authoritative geometry:
tessellated, clipped, duplicated, narrowed to three components, and emitted as
IEEE binary64 whatever the build's REAL. `manifest.approximate` is always true.
Every number the GUI displays or edits comes from the phase-07 state route
(D-025) instead, where REALs are round-trippable decimal strings. A primitive
with a non-finite coordinate is dropped and counted in
`manifest.dropped_nonfinite`, so a published coordinate is always finite.
`manifest.truncated` is set if the snapshot stopped at the ceiling (16 MiB, or the D-300 value).

**Identity.** Every primitive carries the packed, oriented source element ID it
came from, the packed vertex ID of each corner, and the zero-based index of the
`view_transforms[]` copy that produced it (`-1` for the untransformed
primitive), so a transformed copy is distinguishable from its original and from
the other copies while keeping its source element. A synthetic primitive with
no source element carries `NULLID` and is not an editable identity.

**Layout.** All integers and floats are big-endian, matching the frame header;
floats are IEEE binary64. Sizes are in the manifest, so a reader validates
against declared values rather than hard-coded ones.

```text
header, 64 bytes
   0  char[8]  "EVGEOMS1"          40  u32  edge_section_offset
   8  u32  header_bytes (64)       44  u32  facet_section_offset
  12  u32  space_dimension         48  u32  dropped_nonfinite
  16  u32  coordinates_emitted     52  u32  reserved
  20  u32  flags                   56  u64  reserved
  24  u32  edge_record_bytes (88)
  28  u32  facet_record_bytes (216)
  32  u32  edge_count
  36  u32  facet_count

edge record, 88 bytes
  2 x [ 3 x f64 point, u64 vertex_id ],
  u64 edge_id, u32 ecolor, u32 etype, u32 flags, i32 transform_index

facet record, 216 bytes
  3 x [ 3 x f64 point, 3 x f64 normal, u64 vertex_id, u32 ecolor, u32 etype ],
  u64 facet_id, u32 color, u32 backcolor, u32 flags, i32 transform_index
```

Header `flags` are `0x1` truncated, `0x2` transform copies expanded, `0x4`
torus wrapping or clipping applied, `0x8` clip view, `0x10` slice view, `0x20` simplified (D-301); they
repeat what the manifest says so a reader holding only the bytes still knows.
`space_dimension` is the model's `SDIM` and `coordinates_emitted` is
`min(SDIM,3)`: a point record always holds three coordinates, the rest
zero-filled, and components past the third are dropped. A corner's `ecolor` and
`etype` describe the facet edge leaving it, which is how the soapfilm model's
visible wireframe travels with the facet record.

D-146 (VP3 prerequisite closure): the bridge adds the existing
`CONSTRAINT_EDGE` bit (0x20) to visible source edges with an edge constraint
whose two endpoints both have active membership in that same constraint.
Inactive one-sided guards, vertex-only membership, hidden edges, synthetic
edges and edges of constraint facets do not acquire the bit. This read-only
classification repairs graphgen's historical edge `HIT_WALL` test, whose bit
is maintained only on vertices. Record sizes, encoding and all other bits
remain unchanged; no GUI inference or solver state change is involved.

**When it is published.** Capture runs on the interpreter owner inside the
ordinary `graphgen()` pipeline, driven by the engine's own `display()`, so it
is the existing Evolver display route and not a second one. Publication waits
for the same `READY_MAIN`/`NO_MODEL` owner boundary the state snapshot uses and
follows that snapshot, so geometry and state always describe the same boundary.
A capture unwound by a recoverable error is never completed and therefore never
begun on the wire; an execution that ends in error or cancellation drops its
capture rather than publishing it against a boundary it may not match. A model
replacement discards any staged capture and restarts `geometry_revision`.

### Optional constraint surfaces (D-197)

`evolver-primitives-v3` is accepted alongside v2. Its header magic is
`EVGEOMS3`, header size remains 64 and edge records remain 88 bytes. Facet
records are 256 bytes: the v2 240-byte record followed by a big-endian u64
constraint-number-plus-one at offset 240 and reserved u64 zero at 248.
Tag zero retains ordinary model identity; a nonzero tag identifies a
display-only constraint triangle with all facet, edge and vertex IDs zero.
The manifest `facet_count` includes both classes. Clients must separate
tagged triangles from editable model primitives before picking. Disabled
preview emits the original v2 layout.

The optional geometry manifest `constraint_preview` contains boolean
`supported`, `enabled`, `catalog_truncated`, a `reason` string and `catalog`
of at most 32 declared constraints (`number` decimal string, `name`, `sense`
of equality/nonnegative/nonpositive). When enabled it additionally contains
six alternating low/high `bounds` decimal strings, decimal strings
`resolution`, `builds`, `triangle_count`, `dropped_nonfinite` and boolean
`truncated`. Triangle counts describe emitted preview facets after view-plane
clipping; the overall geometry truncation flag still reports the 16 MiB wire limit.
The optional state capability `constraint_surfaces` and its reason describe
the supported 3D transform/slicing configuration.

Explicit display capture evaluates formulas in the engine. State queries
remain inert. Configuration is ordinary `gui_constraint_view real[10]`
(enabled, resolution, xmin/xmax/ymin/ymax/zmin/zmax, clipping constraint
number plus one or zero, refresh serial) and `gui_constraint_numbers
integer[16]` (selected numbers plus one, zero unused), followed by `showq`.
All six bounds zero selects automatic cached bounds. Samples are approximate,
bounded and cached across mesh motion; configuration/scalar parameter edits
or explicit Refresh rebuild them. Reload clears the cache. D-199 brackets
actual expression roots and locally subdivides mixed tetrahedra at nonlinear
junctions (maximum depth nine), within the same triangle budget. No field,
record layout or numerical mesh changes.

D-203 adds optional `selection` (up to sixteen decimal-string constraint
numbers) and `clip` (decimal-string number plus one, or zero) to
`constraint_preview` when the interpreter configuration arrays exist.
`resolution` is then also available with preview disabled. This lets the
panel honor a datafile's authored initial selection and clipping. With
preview enabled it reports the effective resolution: oversized captures
retry at successively smaller even grids down to 16, within the same 32768
triangle budget. If 16 cannot fit, `truncated` is true and no partial preview
triangles are published; numerical model geometry remains available.

Optional ordinary interpreter array `gui_constraint_patches real[N][7]`
defines finite display domains. N is any row count from 1 to 1024 (16 before
D-222); another shape is a recoverable error. Each nonzero row holds a declared constraint
number plus one and xmin/xmax/ymin/ymax/zmin/zmax. Bounds are finite and
nondecreasing; equal bounds permit a zero-thickness plane. Matching rows
form a union of boxes (author disjoint interiors to avoid overdraw), applied
before the one-sided guard and engine clip planes. A constraint with no
matching row retains its whole sampled zero set. Patch values participate
in cache invalidation. They are explicit authored display geometry, never
inferred from numerical memberships or evaluated in the GUI. State queries
do not sample or evaluate these domains. No new encoding or record layout.

D-299 adds optional fields to `constraint_preview` and one clip value.
Clip `-1` means automatic: every one-sided constraint that the whole mesh
satisfies cuts the other surfaces. Each catalog entry has boolean `drawable`,
false when the formula reads mesh elements and so has no surface. With the
preview enabled, `automatic` says that the engine's default chose it,
`requested_resolution` is the resolution before a fallback to fit the limits,
`clipped_by` lists the constraints that cut the others, and `coincident`
lists `{number, drawn_as}` for a constraint whose surface equals that of an
earlier one; it is drawn once, tagged `drawn_as`. `selection` and `clip`
then describe what was sampled even without configuration arrays.
An engine started with `EVOLVER_CONSTRAINT_PREVIEW=auto` shows the preview
when the arrays are absent, or present with enabled 0 and refresh serial 0
(a layout that a file prepared). Enabled 0 with another serial hides it.
Without the variable the preview stays off until asked for, as before.
A formula error at a sample point counts as nonfinite there. The automatic
box keeps closed surfaces whole and cuts open ones a little beyond the mesh;
it is sampled again only when the mesh passes such a cut.

### Camera contract, frozen in phase 09

`graphgen()` deliberately stops before the interactive camera: every device
backend multiplies by the global `view` matrix itself (`src/glutgraph.c`,
`src/painter.c`). The GUI is a device backend, so the snapshot publishes that
camera beside the primitives and the GUI applies it - the one transformation
graphgen did *not* do. Two manifest keys carry it, required by
[schema.json](../../gui/protocol/schema.json) and by `protocol.c` for the named
encoding:

- `view_dimension` - `HOMDIM`, the engine's `SDIM+1`, as a decimal string. It is
  `0` only when the engine has no view matrix yet, and then `view_matrix` is empty.
- `view_matrix` - `view_dimension` rows of `view_dimension` REAL decimal strings,
  row major, so entry `[i][j]` is the interpreter's `view_matrix[i+1][j+1]`.
  The strings use the phase-07 `real_format` spelling (D-025), so the GUI sends
  one straight back without passing it through a display float.

**The camera is display state, not authoritative geometry.** It moves the
picture and nothing else: a view change never moves a published coordinate,
because the coordinates are pre-camera. It is published on the geometry route
because a view change is exactly what bumps `geometry_revision` without changing
`state_revision`.

**One camera, one operation.** The GUI's navigation *is* `view_matrix[][]`.
Orbit, roll, zoom, pan and fit build the same matrices `src/grapher.c` builds
for the graphics-prompt letters `r l u d c C z s`, the arrow keys and `resize()`,
and left-multiply them the same way (`view := A * view`). The GUI's projection
reproduces the legacy screen backend's own convention - the `vt3`/`vt2` axis
rotation and the +/-1.4 orthographic window of `src/glutgraph.c` - so the same
`view` frames the same picture in the GUI as in the legacy display. That is what
makes a typed view command and a pointer drag the same operation rather than two
approximations of each other.

**Committing a camera.** Dragging is local and does not touch the engine, so
navigation stays responsive and no partial gesture reaches the interpreter. The
gesture commits once, at its end, as ordinary `view_matrix[i][j] := value`
commands submitted at a ready boundary through the existing input route; there
is no new message and no second input path. A camera the engine already holds -
because it published it, or because this client already sent it - produces no
command at all.

Assigning `view_matrix[i][j]` writes through the interpreter's `view_matrix`
global array, which aliases `view`, so it is an ordinary array store and sets no
redisplay flag: **a committed camera does not itself cause a new snapshot.**
(`set facet color`, by contrast, does set that flag and does redisplay. This was
measured against the real engine in phase 09, not assumed.) The committed camera
is therefore confirmed by the next snapshot the engine publishes for any reason,
and a client must not block waiting for an echo it caused. This costs nothing in
fidelity: the coordinates are pre-camera, so the picture the client draws from
the camera it just sent is already the right one.

**Boundary consequence.** Publication still waits for the `READY_MAIN`/`NO_MODEL`
owner boundary (D-027). A view change made *inside* the graphics prompt - `s`,
then `r`, then `q` - is therefore captured immediately but published when the
prompt is left, not while it is open. The GUI says so rather than pretending the
picture is current.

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

Handshake: 60 seconds from spawn on both sides (D-305; 5 seconds before). Frame assembly: 5 seconds **absolute** from first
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
discards unconsumed lines in an assembled submission. V13 (D-076): observed while a
`read` command file executes, the owner sets the legacy interrupt level
(BREAKFULL) instead of BREAKREPEAT, so error 2073 at the next node ends the
command and the rest of the command files; the execution still finishes
`cancelled`. Wire messages, fields and states are unchanged. The GUI offers explicit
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
Phase 07 freezes the authoritative state payload above, phase 08 freezes the
geometry payload and phase 09 freezes the camera keys in that geometry manifest;
all three leave the v1 envelope unchanged.

### Element pages, added in phase 12 (D-042)

Selection needs the engine's own view of one element, on demand and at a safe
boundary. That travels on the existing `query_state`/`state_snapshot` pair as
**optional additive v1 fields**; no message type, required field, limit or state
semantic changed, and a client that sends no `elements` gets exactly the phase-07
answer. The machine-readable shape is in
[schema.json](../../gui/protocol/schema.json).

**The request.** `query_state.payload.elements` carries a `type`
(`vertex`, `edge`, `facet`, `body`, `facetedge`) and either a page
(`offset`, and `limit` of at most 200) or an explicit `ids` list of 1 to 64
packed element IDs. A well formed request the engine will not serve is refused
non-fatally with `query_state_element_request_unsupported`, exactly like the
other query refusals, and the session keeps working. The boundary rules are
unchanged: a query is served only while the owner is already idle at its
declared boundary, and it runs no interpreter code.

**The answer.** `state_snapshot.payload.values.element_page` appears **only** on
the snapshot that answers such a query, never on an ordinary boundary snapshot.
It reports `type`, `total` (the engine's own count for that type), the page's
`offset`, `listed`, `next_offset` and `more`, with `by_id` true for an ID list, and an
`elements` array. Every REAL in it is a decimal string in the same
`real_format` spelling as the rest of the state, every count and packed ID is a
canonical decimal string, and nothing in the page is recalculated: stored
values are reported, as the rest of the state route reports them (D-025).

**Identity.** Each entry carries the packed ID, its `type`, its `inverted` bit,
its `valid` flag, and `ordinal` - the 1-based index the command language takes,
which is what `vertex[k]` resolves and what the `id` attribute prints
(`src/evaltree.c`, `ID_`). A packed ID whose storage slot is free is answered
with `valid: false` rather than skipped or renumbered, so a stale selection
learns it is gone. A page walks storage ordinals and skips free slots; it never
compacts them, so paging cannot shift an element onto another's ordinal.

**Fingerprint.** Entries also carry `original` (the element's datafile lineage)
and their structural neighbourhood - an edge's `tail` and `head`, a facet's
`corners` and bodies, a facetedge's incidences. Storage slots are reused, so a
packed ID alone cannot prove identity across a topology change; a client stores
this fingerprint with the selection and revalidates against it whenever the
revision moves. See D-042 for what that does and does not establish.

**Bound.** A page shares the snapshot's existing detail budget, because the
binding limit is the receiving parser's v1 token ceiling rather than the byte
count. The engine answers with however many entries fit and says so through
`more` and `next_offset`; the first entry of a request is always emitted, so a
client that asked for one element always gets an answer.

**ID lists, long loops and units (D-281).** All of this is additive.

- An ID list is answered in order, as a prefix when not every entry fits. Then
  `more` is true and `next_offset` is the index in the list of the first
  unanswered ID; ask again with the rest. When all are answered `more` is false
  and `next_offset` is `0`. `listed` counts the answers.
- An ID that does not fit the build's ID type (`capabilities.element_id_bits`)
  refuses the whole request with `query_state_element_request_unsupported`.
- `corners` holds at most the first 12 corners of an edge loop as objects. A
  string facet with more than 12 edges, or whose loop is open, also has
  `corner_count` (edges), `corners_open`, `corner_digest` (FNV-1a over every
  oriented vertex and edge ID in loop order) and `corners_complete`. When that is
  true, `corner_vertices` and `corner_edges` give the whole loop as one string
  each: vertex ordinals, and edge ordinals with a minus sign when reversed, as in
  a datafile. An open loop has one more vertex than edges. When it is false the
  loop was too long for a frame (about 3000 edges) and only the digest covers it.
- `valence` counts edges around the vertex, facets in the simplex model, as the
  `valence` attribute does. It is absent if the count cannot be made.
- The page repeats `representation` and `surface_dimension` d, which give the
  units: surface measure is length^d, body volume length^(d+1). A string facet's
  `area` is the area inside its loop, length^2.

### 21ag: external process status and transport capabilities (D-105)

Optional additive v1 `values.last_system_status` is the actual CRT `system()`
return value, present only after a system command completes. It persists across
model loads and at NO_MODEL. Windows uses the process exit code; POSIX uses the
raw wait status; -1 means invocation failure. A nonzero value does not change
legacy command outcome. The bridge also prints `External process status: N`
to stdout after the CRT call, so the result appears in the transcript. CLI builds
still make the original CRT call and discard its result.

`capabilities.external_shell` and its `_reason` state that the isolated engine
cannot forward interactive child-terminal input. `geomview_transport` and its
`_reason` publish the unavailable reader/backend: no OOGL (2076) on the native
build, no Windows Geomview (2414) if OOGL was compiled, or no configured reader
endpoint in the isolated session. These optional keys are available at every
owner boundary, including NO_MODEL; absence means unknown. No endpoint detection,
reader lifecycle or transport fidelity is claimed. File exports are separate.

## Backend arrays and current camera (21ah2 / 21ai, D-109 / D-110)

Optional `values.display` fields publish `view_dimension` and row-major
`view_matrix` at every owner boundary, independent of geometry captures. All
entries are exact REAL strings. The snapshot's captured camera remains immutable;
the current state camera lets a client reconcile ordinary assignments and
graphics commands without requesting a redisplay. An in-progress local preview
keeps its camera until committed or released. No ownership or prompt changes.

`view_transform_swap_colors` contains exact integer strings from the registered
global array, with `transform_color_count` and `transform_colors_truncated`.
Its allocation can be empty even when the default identity transform exists.
Whole entries spend the existing shared detail budget. Despite its READONLY
symbol flag and manual text, this build accepts indexed stores; the GUI bounds
them by the current published allocation, binds the form to session/generation,
and requests an ordinary display after writing 0 or 1. It does not reinterpret
other raw color codes. The existing `transform_swap_colors` flag governs whether
the pipeline applies those entries. `view_transform_parity` is a disabled lexer
keyword without a registered global replacement; reads fail with 2381 and indexed
writes with 2380. It is published as unavailable, with no derived parity array.

`periods_available` identifies loaded torus period storage. Only then are
`torus_periods` and `inverse_periods` published as nested exact REAL strings.
Both complete matrices spend the shared detail budget together; if unavailable
at that budget, both are omitted and `periods_truncated` is true. Reload and
NO_MODEL do not retain period fields. The GUI exposes only read-only views.

SE-FIT E2 (export campaign): while view transforms are allocated,
`view_transform_matrix_count` and `view_transform_matrices` publish every
transform graphgen.c applies, each a flat row-major list of (sdim+1)^2 exact
REAL strings in homogeneous form (index 0 is normally the identity). Whole
matrices spend the shared detail budget; `view_transform_matrices_truncated`
is true when the list was cut, and a client must then not treat the list as
complete. Facet element pages add `no_transform` (the facet's NO_TRANSFORM
attribute: graphgen.c draws no copies of it). Capability
`transform_matrix_array` is true in engines that publish these fields. The
fields are read-only views; nothing is applied to the model.

Capabilities `close_native_display`, `transform_parity_array`,
`transform_color_array` and `surface_zoom` carry `_reason` strings. Closing the
native display is a measured null callback in this isolated engine. Surface
zoom/Z deletes geometry and is unavailable for soap films with bodies, matching
error 1540. All additions are optional under v1; required fields, frame limits,
primitive encoding and the parser are unchanged.

### 21aj2: explicit pause input (D-113)

The bridge build routes PAUSE_ through the existing bridge_input with context
`other` and prompt `Paused; hit RETURN to continue, b to break: `.
It remains owned by the running command until the user's prompt reply:
an empty line continues, `b` sets the legacy break flag. No automatic reply,
new field, message or protocol-version change is introduced. The CLI retains
its stdin route; EOF initializes the reply to empty instead of reading stale
msg bytes. Recalc remains an explicit operation and is never used for polling.

### 21ak: automatic topology settings (D-114)

Optional additive `values.topology_settings` is published only with a model.
`autopop`, `autopop_quartic`, `autochop` are boolean reads of the corresponding
engine globals; `autochop_length` is the engine's exact REAL decimal string.
Owner publication reads only, without recalc or mutation. Querying keeps the
revision and settings unchanged. Absence means unknown; NO_MODEL omits the
block. Refinement may halve the length. No message, required field, version,
frame limit, primitive encoding or parser changes. The existing 2.30c parser
rejects `autochop_length := value`; use `autochop := value` to set the cutoff
without enabling the flag. This corrects the HTML manual to measured behavior.

### 21ak1: remaining topology modifiers (D-115)

The optional `topology_settings` object also publishes boolean reads of
`immediate_autopop`, `star_finagling`, `force_deletion`, `pop_disjoin`,
`pop_enjoin`, `pop_to_edge`, `pop_to_face`, `kraynikpopvertex` and
`kraynikpopedge`. Read the corresponding interpreter globals, with no mutation
or implied operation. Enabling disjoin/enjoin clears its counterpart; enabling
to-edge/to-face clears its counterpart. The GUI refreshes both from owner state.
All additions are optional, absent without a model and unknown when omitted;
protocol v1 and its required fields remain unchanged.

### 21an: element flags, orientation and wrap (D-122)

Element page entries gain optional booleans for the flags `set` and `unset`
change (`src/evaltree.c`): a vertex's `bare` and `hit_partner`; an edge's
`bare`, `no_refine` and `noncontent`; a facet's `no_refine`, `noncontent` and
`nodisplay` (the one flag the lexer also spells `no_display`). Edges and
facets carry `orientation`, `"1"` or `"-1"`: the `NEGBOUNDARY` attribute that
`reverse_orientation` toggles and `list` prints as `orientation -1`. In a
torus or symmetry group model (`web.symmetry_flag`) an edge also carries
`wrap`, the stored group element `wrap_vertex` composes into it, as a decimal
string. They are read from stored attributes, with no recalculation. The
per-entry token estimates rise to 64 (vertex), 102 (edge) and 150 (facet), so
a page still fits the v1 token ceiling. All are optional and additive;
protocol v1 and its required fields are unchanged.

### 21ao: quantity mode (D-123)

State `values` gain an optional boolean `everything_quantities`, present with a
loaded model: the engine's `everything_quantities_flag`, the value the
read-only internal variable `everything_quantities` prints. `-q`, the
`everything_quantities` datafile keyword and `convert_to_quantities` set it;
reloading a datafile without them clears it. It is read from the stored flag
with no recalculation. Each method entry of `quantities[].methods[]` already
carries `ignore_constraints` and `ignore_fixed` (phase 16). Optional and
additive; protocol v1 and its required fields are unchanged.


### 21ap1: explicit energy/force inspection (D-125)

Optional additive capabilities vertex_mean_curvature and vertex_force_dump,
with corresponding _reason strings, describe the legacy routines: curvature
supports string/soapfilm, not simplex; E emits force components only for space
dimension 2 or 3. No required fields, message types or limits change.

Inspector curvature and normals are explicit print commands on a confirmed
vertex capture, through the ordinary dispatcher/interpreter. They are not
computed during query_state or element-page publication: constraint and special
normal expressions may evaluate or raise recoverable errors. A form owns its
reviewed ActionSpec and previews the temporary output redirection. The engine
closes the report before command_finished; the client reads the exact printed
digits there, retires the file on success/error, and shows a result only for
the same session/generation/packed identity and completed revision. A later
revision clears the result. Private temporary files live inside one owned
directory, removed on shell destruction. Engine failure retires pending reads.


### Curvature energy settings (21as, additive v1)

Optional `values.curvature_settings` is published only with a model loaded.
It contains booleans for boundary_curvature, normal_curvature,
mean_curvature_integral, sqgauss, conf_edge, div_normal_curvature, kusner and
effective_area, read directly from their owner globals. Each has a boolean
`<name>_applicable` indicating the configured energy path uses that setting.
Missing fields mean unknown. The corresponding optional capability
`curvature_<name>` and string `curvature_<name>_reason` describe dispatch
availability. div_normal_curvature is unavailable for evolution: its force
is unimplemented (1646/1761). Applicability is distinct from dispatch support.
Legacy formula controls require a linear 3D soapfilm with its corresponding
header declaration, outside quantities_only mode. boundary_curvature also
applies to the named sq_mean_curvature family, which reads this global.
Kusner and conf_edge commands clear each other's flags; effective_area on also
enables area_normalization, and off does not undo it. All effects are engine
owned. Publication and GUI refresh call no evaluator and never recalculate.
No required v1 field, frame, message, limit or numerical routine changes.

### Second-order flows and Hessian menu (21at, additive v1)

Optional `values.second_order` gains `metric_convert` (metric_convert_flag,
set by metric_conversion), `move_constraints` (hess_move_con_flag, the
hessian_menu M toggle) and `last_eigenvalue` (the internal variable, as a REAL
string). Optional capabilities have matching string `_reason` fields:
- `sobolev_flow` requires a linear soap film with no volume, pressure or
  fixed-quantity constraints, and also the engine's own fixed_constraint_flag
  clear. That flag keeps the previous model's value after a load until an
  iteration.
- `dirichlet_flow` is false in this engine: the system is cleared before
  factoring (1839/1837).
- `metric_conversion` is true only while the flag is on: with a metric, g
  never returns.
- `blas` is false without -DBLAS (2472).

hessian_menu forms use the ordinary prompt-reply route. The client answers
only prompts in its plan. An unexpected prompt abandons the plan and leaves
that prompt to the user. Publication evaluates nothing and allocates no
Hessian. No required field, message, limit or frame changes.

### Engine preconditions for Hessian and storage commands (D-257, additive v1)

Optional `values.second_order` gains three booleans. Each is the exact test
the engine makes before it refuses:
- `pressures_valid`: `count_fixed_vol()` is zero, or `pressure_set_flag` or
  `web.pressure_flag` is set (`hessian_legal`, ERROR 1606). It is false on a
  fresh load of a model with fixed volumes until a regular iteration.
- `finite_difference_allowed`: `web.pressure_flag` is set or
  `count_fixed_vol()` is zero (the hessian_diff toggle, ERROR 3902).
- `special_normal_vector_set`: `hessian_special_normal_vector` has an
  expression (the hessian_special_normal toggle, ERROR 3835).

Optional capability `reorder_storage` is true when every element type that
has elements also has its `*_order_key` extra attribute (`reorder_storage`,
`storage.c`, ERROR 2188); `reorder_storage_reason` names the first missing
attribute. `count_fixed_vol()` only counts bodies and quantities; publication
evaluates nothing. Absent fields mean unknown. No required field, message,
limit or frame changes.

### Flow model settings (21au, additive v1)

Optional `values.flow_settings` is published only with a model loaded. It
holds booleans for sobolev_mode, dirichlet_mode, deturck, zener_drag,
pinning, self_similar, ambient_pressure, volgrads_every and homothety. The
coefficients are REAL strings: deturck_factor, ambient_pressure_value,
homothety_target, and zener_coeff and self_sim_coeff when the model defines
those globals. Optional capabilities `flow_<name>` describe dispatch, with
`_reason` strings where a switch can be refused:
- sobolev_mode is always false (the evaluator never sets its flag).
- dirichlet_mode needs a linear soap film.
- deturck needs a soap film.
- ambient_pressure and homothety need bodies.
Publication evaluates nothing. No required field, message or limit changes.

### Numeric settings (21av, additive v1)

Optional `values.numeric_settings` is published only with a model loaded. It
holds booleans for estimate, post_project, normal_motion, old_area and
approx_curv, read from their owner globals. There are three optional
capabilities, each with a `_reason` string:
- `numeric_approx_curv` is true only while approx_curv is on, so only
  switching it off is offered.
- `stability_test` is false: the mobility matrix code crashes this engine.
- `utest` is true for the simplex model only.
No required field, message or limit changes.

### Console output settings (21aw, additive v1)

Optional `values.output_settings` is published only with a model loaded. It
holds booleans for quiet, quietgo, verbose, quietload, break_after_warning
and show_all_quantities, read from their owner globals, and
`warning_messages_new`, the engine's count of new accumulated warnings, as a
count string. The warning text itself is read only by an explicit print. The
stdout and stderr transcript channels are unchanged.

### Breakpoints (21ax, additive v1)

Optional `values.breakpoints` is published only with a model loaded. It is
the engine's breakpoint list: one object per entry, with `procedure`, `line`
(a count string) and `active`. `active` is false when the procedure was
redefined after the breakpoint was set, so no node carries the flag any
more. There are two optional capabilities, with a `_reason` when unsupported:
- `whereami` is true in the corrected 2.70a bridge (D-262). The reply prints the
  stopped stack and returns to the Debug prompt. Older bridges publish false
  with the reason for their engine.
- `unset_one_breakpoint` is false (its syntax is not in the grammar, 2333).
Debug prompt answers use the ordinary prompt reply route. No required field,
message or limit changes.

### Diagnostic builds (21ay, additive v1)

Three optional capabilities, `time_profiling`, `evaluation_profiling` and
`memory_strings`, each with a `_reason` string, say whether this engine was
built with cycle timers, with PROF_EVALS and with MEMSTRINGS. The commands
run either way; without these builds they print their not-enabled message,
or a listing that names no source lines. No required field changes.

### Platform settings and optional builds (21az/21ba, additive v1)

Optional `values.platform_settings` holds booleans for big_endian,
little_endian, debug, itdebug, memdebug, assume_oriented, autorecalc and
mpi_debug. Optional capabilities: `mpi` with `mpi_reason` (whether this is
the MPI build), and `metis_partitioning_reason` beside the existing
`metis_partitioning`. No required field, message or limit changes.

### Live geometry frames (D-204, additive v1)

While an execution is running, the engine may publish provisional geometry
transactions between `command_started` and the boundary's
`state_invalidated`. Each is a complete, ordinary `geometry_begin` / binary
chunks / `geometry_end` transaction with every existing rule (one pending
transaction, ordered chunks, exact byte count, increasing
`geometry_revision`). Its `geometry_begin` payload carries the optional
boolean `provisional: true`. The final frame never carries the field.

- `state_revision` on a provisional frame is the revision current when the
  execution started. It does not move until the boundary, so a client's
  "not behind the applied state" check accepts it.
- A provisional frame is a capture from a completed `display()` call. It is
  never a partial capture. Authoritative numbers still come only from the
  state route.
- The engine sends at most one frame per 200 ms, never during the first
  200 ms of an execution, and only when its writer queue is empty. The gap
  also grows to four times the time the previous frame took to send and
  drain (D-210), so a large frame cannot dominate the execution.
- A successful boundary always publishes a final, unmarked frame after its
  state snapshot. A failed or cancelled execution publishes no final frame,
  so the last frame the client holds may be provisional.
- Capability `live_geometry` (boolean) is `true` in engines that send these
  frames. No message type, required field, limit or encoding changed.

### Run progress on live frames (D-259, additive v1)

A provisional `geometry_begin` payload may carry an optional `progress`
object describing the running execution when the frame was sent. Every value
is a decimal string.

- `energy`, `scale`: `web.total_energy` and `web.scale` as iterate() last
  stored them. Provisional, like the frame; the state snapshot at the
  boundary is the authority.
- Present only inside a counted repeat (`g 500`, `{ g 10; r } 5`): `loop`, the
  ordinal of the execution's outermost counted repeat (1 for the first);
  `done` and `count`, that loop's completed passes and total; `depth`, the
  number of nested counted repeats; `fraction`, the completed share of the
  whole nest, from 0 to 1.
- The final, unmarked frame never carries `progress`. A client clears it at
  `command_started` and `command_finished`.

### Result of solve (D-285, additive v1)

Optional `values.second_order` gains:

- `solve_status` (`"0"` to `"5"`, `doc/commands.htm#solve_status`), `solve_steps`
  (count string) and `solve_decrement` (REAL string): the internal variables that
  the last `solve` set. All three are absent when no `solve` ran on this model.
  They keep their values while later commands move the surface.
- `solve_name_taken` (boolean): the model has a procedure, function, variable or
  attribute named `solve`, so the word is not the command. Absent means that the
  engine does not report the command.
