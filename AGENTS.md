# AGENTS.md: tinyactors-cpython

The Python extension `tinyactors`: one C extension module, written against
the CPython C API, that drives `ta_host`. It is being rewritten from
scratch (`6426816a` removed the first one; [ROADMAP.md](ROADMAP.md) says
where the work is). This file is the rulebook the rewrite starts from: it
holds the binding's rules, true at every step. The repository root's
`AGENTS.md` applies too.

Read first, in this order:
[`tinyactors-core/docs/embedding.md`](https://github.com/tinyactors-dev/tinyactors/blob/60decec3d392b2740c1e41dd9428c481cee3b079/tinyactors-core/docs/embedding.md)
(how to use the core: the loop, lifetimes, memory, a complete loop in C),
[`tinyactors-core/docs/bindings.md`](https://github.com/tinyactors-dev/tinyactors/blob/60decec3d392b2740c1e41dd9428c481cee3b079/tinyactors-core/docs/bindings.md)
(the guide for a binding),
[`tinyactors-core/docs/boundary.md`](https://github.com/tinyactors-dev/tinyactors/blob/60decec3d392b2740c1e41dd9428c481cee3b079/tinyactors-core/docs/boundary.md)
(the contract of every host call), [ADR 0012](https://github.com/tinyactors-dev/tinyactors/blob/60decec3d392b2740c1e41dd9428c481cee3b079/docs/adr/0012-lifetimes-follow-the-loop.md),
and the public headers. Build from those, not from the removed binding or
the proposals' sketches.

## Whom it serves

First the **application developer writing Python**: chart logic in Python
(the native `"python"` datamodel), a `Host` driven from a script or from
asyncio, values that are Python objects. Then the **binding author**, held
to the guide by the conformance suite, and the **maintainers**, who run one
suite against every implementation. Every API item is a host input, a
typed method over a posted message, the handling of an effect, or a call
of the compiler (`docs/api-map.md`); what core does not have is not in
the API.

## Layers

Decided by the maintainer (2026-10-13; bindings.md section 1, "Two
layers"):

- **The direct layer is the C extension `tinyactors`.** It mirrors the C
  API more or less one to one: `compile_charts` is `ta_compile_charts`,
  `Host.chart` is `ta_host_chart`, `Host.spawn` is `ta_host_spawn` and
  takes the chart reference `chart` returns, `Host.add_image` is
  `ta_host_add_image` and returns the segment. Everything below ("The
  API") is this layer, and it is what step 8.4 builds.
- **The application API** (the maintainer, 2026-11-19; root
  `ROADMAP.md`, step 8.6, "The shape of items 1 to 9") is built on the
  direct layer's calls, in the same extension, and is what applications
  use: `Host(charts, system=..., ...)` adds its images at creation;
  I/O processors are objects with `receive(send)`; handlers take no host
  (each view and record has `.host`); `Actor` handles; `store=` and
  `resident=`; `on_done`, `on_error`, `on_handler_error`; `compile_dir`;
  `ask`; `Spawner`. It adds no
  request to core. Where it is plain Python over the public calls it
  lives in `src/datamodel/support.py` (`Actor`, `MemoryStore`,
  `SQLiteStore`, `Spawner`, `compile_dir`, `host_config`, `actors`), exported by the module; the
  rest is C beside the direct layer's (`host.c`, `effects.c`). The
  direct layer's calls stay (`chart`, `add_image`, `sweep`, `hibernate`,
  `wake`, the typed methods), as operator calls for an application with
  its own policy.
- **No other convenience layer is built now.** A chart builder so people
  need not write XML (over `ta_xml_writer`, `compile.h:84-110`, once the
  direct layer exposes it) waits. A resolver that reads a directory does
  not bind core's file resolver: `ta_runtime_resolve`
  (`tinyactors-core/src/runtime/runtime_hosted.c:78`) accepts absolute
  paths and does not confine reads to a root.

## Names

Our names carry the prefix `ta_python_*`: every function this binding
defines or declares, static helpers included, and its types and globals.
A platform's name appears only where the platform requires it: the module
init function `PyInit_tinyactors` (CPython's import finds it by that name,
PEP 489), a slot such as `Py_tp_traverse` filled with our
`ta_python_host_traverse`. When you write a name in prose, say whose it
is. The lint rule `functions-carry-the-prefix` checks functions. Python
names follow the root's acronym rule: constants in capitals, methods
snake_case (`session_id`).

## The API

Decided by the maintainer (2026-10-13); every item is in
[`docs/api-map.md`](docs/api-map.md) with the core behind it.

- **`tinyactors.compile_charts(sources: list[Source], resolver=None) ->
  Compiled`**: `ta_compile_charts`, with `resolver` as
  `ta_compile_options.resolve` (below, "The resolver"). A `Source` is a
  name and a text (`ta_source`, `compile.h:27-30`); the first is the
  default boot chart. A compilation with an error raises
  **`CompileError`**, a subclass of `TinyactorsError`, carrying every
  diagnostic (`ta_compile_diagnostics`: `file`, `line`, `column`,
  `message`, and the severity) and freeing the result before it raises.
- **`tinyactors.compile_system(manifest: Source, resolver=None) ->
  Compiled`**: `ta_compile_system` (2026-10-15), the image of a
  `<system>` manifest: its `<chart name src>`s, read through the
  resolver, and the `<actor name chart>`s `host.boot` spawns. The same
  path as `compile_charts` (`ta_python_compile` takes a
  `ta_python_compilation`), the same `Compiled` and `CompileError`.
- **`tinyactors.compile_dir(path, *, resolver=None) -> Compiled`**
  (2026-11-19, step 8.6 item 1; support.py): every `*.scxml` under
  `path`, sorted, named by its path under it, given to `compile_charts`
  with a resolver confined to `path` (a `src` relative to its document,
  its real path refused with `ResolveError` when it leaves `path`,
  symbolic links included), or the `resolver` given.
- **`Compiled`** holds the compile result: **`compiled.image`** is
  `ta_compile_image`'s bytes as `bytes`, copied at the first read and kept
  (valid after `close` too; a first read after it raises
  `TinyactorsError` with `TA_ERROR_STALE`; the maintainer, 2026-11-19,
  replacing the buffer view, whose only gain was one copy of an image
  read once), **`compiled.diagnostics`** the warnings and notes
  of a compilation that succeeded, converted once. It is a context
  manager, `with tinyactors.compile_charts(...) as compiled:`, whose exit
  and **`close()`** call `ta_compile_free`; the collector calls it as a
  fallback.
- **`tinyactors.Host(charts, *, system, io_processors=None, config=None,
  clock=None, store=None, resident=None, log=None, telemetry=None,
  services=None, transport=None, on_done=None, on_error=None,
  on_handler_error=None, migrated=None, migration_done=None,
  datamodels=None, modules=None)`** (the maintainer, 2026-11-19, changed
  in place; `datamodels` and `modules`, 2026-12-03). `charts` is a `Compiled`,
  an image's bytes (any buffer) or a list of them, each added with
  `ta_host_add_image` in order at creation. `system` is the config's
  `systemID` (passed to core as given: core checks it; `None` leaves it
  out); `config` the rest of the config (a `dict`: `system`,
  `migrateQuantum`, `telemetry`), refused with `TypeError` when it holds
  `systemID` or `ioProcessors`; the config's `ioProcessors` are made from
  `io_processors` in its order (support.py's `host_config`), a system id
  of `"tinyactors-ask"` refused (reserved for `ask`'s replies).
  **`datamodels`** is the datamodels the host registers, in its order,
  each name with its options (support.py's `datamodels_of`):
  `{"ecmascript": {"max_ops", "memory_limit", "stack_limit", "realm":
  "shared" | "isolated"}, "python": {}}`, the first
  `ta_datamodel_ecmascript_config`'s fields (0: core's default); absent,
  `{"ecmascript": {}}` alone. An unknown name or option is a `TypeError`,
  a value out of range a `ValueError`. It is the sandbox's boundary: a
  host that does not name `"python"` runs no Python chart code, and a
  chart whose datamodel the host lacks is refused when its image is added
  (core's message, naming both). `Host.restore` takes the datamodels the
  snapshot was taken with, in their order (core numbers a payload's
  datamodel by its place), else `ValueError`.
  **`modules`** is `{name: module}`, the logic `"python"` charts call
  (support.py's `modules_of`): a module is any object whose public
  attributes that are plain functions are its functions, taken once at
  creation; an `async def`, a generator, or a name a chart cannot call by
  (not an identifier, a keyword, a leading `_`, a builtin the rewrite
  allows, `In`) is a `TypeError`. A chart's `pricing.total(x)` is
  rewritten to `_ta_call(_ta_s, "pricing", "total", x)`, a C function of
  the host's namespace (`ta_python_module_call`, `expressions.c`) that
  calls `total(view, x)`: the view a `SessionView` of the evaluating
  session (not exported) that reads and writes the chart's declared
  variables, each value copied (`ta_python_value_copy`, an `Event`
  shared), offers `In`, and refuses every use once the call returned
  (`StaleError`); the arguments and the result are copied as between
  actors. While it runs, `host->calling` makes every call of the host a
  `StateError`; an awaitable result, a module the host lacks or a module
  used as a value is the evaluation's `error.execution`. Every chart of
  the host sees every module; a `<data>` id that is a module's name
  refuses the chart at attach; nothing of a module is in a blob, a
  migration or a snapshot, and `Host.restore` takes `modules` as
  `Host(...)` does.
  Everything is per host: the config (written as CBOR into the
  call's arena for `ta_host_create`), the handlers and the clock. A host
  has no resolver ("The resolver"). No global configuration (no
  `logging.basicConfig`, no
  module-level handler, no default logger). The extension reads
  `host.config` once at creation for `system.ticksPerSecond` and the
  `systemID` (`host.system`; bindings.md section 3). **The binding picks the trace seed** (the maintainer,
  2026-11-18): a config whose `"system"` has no `"traceSeed"` is copied
  with a random 64-bit one from `os.urandom(8)`, as the nonce is drawn,
  before `ta_host_create` (`ta_python_config_seeded`), so hosts start
  different trace ids; a seed the caller sets is kept and reproduces;
  `Host.restore` passes its config as given, its segments keeping the
  snapshot's generators. Core stays free of I/O.
- **Handlers take no host** (2026-11-19): `receive(send)`, `log(entry)`,
  `telemetry(signal, data)`, a service handler `(invocation)` and its
  service's `receive(send)` and `stop()`, `transport(send)`,
  `migrated(migrated)`, `migration_done(result)`, a typed method's
  `handler(result)` and `on_error(error)`. Every view and record (`Send`,
  `LogEntry`, `Invocation`, `Migrated`) has `.host`.
- **`with Host(...) as host`** (the synchronous driver) and **`async with
  Host(...) as host`** (asyncio) on the same class. Leaving either frees
  the host (`trace.end`, the last take of traces, `ta_host_free`); pending
  response handlers are dropped, never called.
- **`host.add_image(image) -> int`**: `ta_host_add_image`, which copies
  the bytes during the call (any buffer: `compiled.image`, `bytes` read
  from a `.tai` file); returns the segment, as C does. The compile
  result can be closed as soon as it returns.
- **`host.chart(name) -> ChartRef`**: `ta_host_chart`, the current
  version of chart `name` (`host.h:121-126`); the reference holds the
  segment and the chart index.
- **`tinyactors.Actor`** (support.py): what `spawn`, `actor()`,
  `send.sender` and `on_done` give, a small immutable value of `(host,
  id)`, compared and hashed by session, with `address`
  (`Address.from_session`), `send`, `terminate`, the awaitable typed
  methods `state()`, `context()`, `get()`, and `done`, a future the host
  keeps in a dict by session only while someone awaits it, settled at the
  actor's `TA_EFFECT_DONE` or `TA_EFFECT_ERROR` (`StaleError` for an
  actor that ended already; never settled once the host closes). No
  table of actors. Every call that takes a session takes an `Actor` too.
  **`host.actor(which)`**: by session (`ta_host_locate`), by the name it
  was spawned with (`ta_host_actor_by_name`), or by a local address
  (`ta_host_resolve`); none: `StaleError`. **`await
  host.actors(chart=None)`**: `actor.list` a page at a time, a chart's
  name read for each with `ta_image_chart_name` (support.py's `actors`).
- **`ask(event, data=None)`** (2026-11-19, step 8.6 item 6): request
  and reply over existing calls. A row of the **asks** table (`ta_table`)
  holds a future of the host's loop; the event goes with `origin`
  `tinyactors://tinyactors-ask/@<the row's handle>` (a system id the
  binding reserves: `Host` refuses it as its own); the chart answers
  with `<send targetexpr="_event.origin">`, a send to another system, and
  the drain takes it before the transport (`ta_python_ask_reply`): the
  row found by the handle (a stale one: dropped) settles the future with
  `(event, data)`. A cancelled future removes its row (a done callback);
  rows left at close are dropped, never settled; no timeout of its own;
  `TypeError` under the synchronous driver.
- **`tinyactors.Spawner()`** (support.py; step 8.6 item 4): an I/O
  processor whose `receive` spawns `send.data`'s `{chart, name, params}`
  (`host.spawn`, the chart's current version under the name) and answers
  `spawned` with `{name, address}` (`address` the new actor's session
  address; the answer keeps the sendid), or fails the send (an unknown
  chart, data of another shape, a spawn core refuses). It spawns; it
  does not look names up (the maintainer, 2026-11-19, replacing a
  get-or-spawn per version). A name has one owner: the collection actor
  that decides which actors of a kind exist spawns those names, one
  request at a time, and records its spawns in flight (the chat's
  `creating`, keyed by sendid). Two actors spawning one name is the
  application's design error; core then keeps the oldest holder within a
  version and lets a newer version's win (`ta_host_actor_by_name`). A
  spawn under an existing name after `add_image` of a new version is the
  update: new spawns run the newest version, running actors finish on
  theirs, `migrate` moves those that must not wait.
- **`on_done(actor, donedata)`** and **`on_error(actor, error)`**: every
  top-level actor that ends (`TA_EFFECT_DONE` with its donedata payload,
  `TA_EFFECT_ERROR` with the fault in `FLAGS`, a `TinyactorsError` of
  status `TA_ERROR_FATAL`); core gives no chart on these effects, so
  they are one handler each, not per chart. **`on_handler_error(error,
  effect)`**: an `Exception` a handler raised, with the view or record it
  handled (`None` for telemetry, the store, `migration_done`, a typed
  method's handler); a send whose processor raised is failed as before;
  without it, the driver raises the first after the turn.
- **`host.spawn(chart, name=None, params=None, traceparent=None) ->
  Actor`** (`ta_host_spawn`, `ta_spawn`; `chart` a name, `ta_host_chart`,
  or a `ChartRef`), **`host.send(session, event, data=None,
  *, sendid=None, traceparent=None, origin=None)`** (`ta_host_send`; or
  `host.send(message)`, below, "Other systems"), **`host.fail(target,
  sendid=None)`**, **`host.send_many(items) ->
  int`** (`ta_host_send_many`: each item carries the arguments of `send`,
  `traceparent` included; it returns the length of the accepted prefix,
  `host.h:192-195`), **`host.terminate(session)`**
  (`ta_host_terminate`; a hibernated actor is woken to end it, its blob loaded from the store and deleted there),
  **`host.boot(segment)`** (`ta_host_boot`, the
  image's boot actors): applied at the call, read during it; a payload
  moves to core on success and is released on refusal. Under asyncio an
  input made outside a turn schedules one turn.
- **`traceparent` in: W3C text, parsed by core.** `ta_spawn.traceparent`
  and `ta_event_in.traceparent` are `ta_string_view`s of W3C text
  (`tinyactors-core/include/tinyactors/system.h:125-132`, `:171-173`),
  which core parses itself (`ta_traceparent_parse`, `trace.h:79`): the
  extension passes the `str`'s own UTF-8 for the call ("The binding's
  memory"), no conversion. Text that does not parse starts a new trace,
  as `None` does (`tinyactors-core/src/system/tracing.c:13-22`). An HTTP handler
  continues its caller's trace:

  ```python
  def on_request(request):
      host.send(session, "http.request", request.json(),
                traceparent=request.headers.get("traceparent"))
  ```
- **The resolver** is any callable **`resolver(base, source) -> str`**
  (a function, a lambda, an object with `__call__`; 2026-10-15, the
  API review), given to `compile_charts` only:
  **it lives only at compile time** (boundary.md section 12).
  It is the compile-time callback
  (`ta_compile_options.resolve`) for every static `src`, and an invoked
  chart it fetches is compiled into the same image. **A resolver refuses
  by raising `tinyactors.ResolveError(message, line=None,
  column=None)`**; a `SyntaxError` it raises is converted with its
  `lineno` and `offset`.
  The extension fills `ta_resolve_error` from it, the message's UTF-8
  copied into the compilation's scratch arena (`request->scratch`), and
  the compiler reports it as a diagnostic of the resolved file, at that
  line and column. Any other exception a resolver raises (an `OSError`, a
  bug) is raised from `compile_charts` after the result is freed (8.4;
  ROADMAP.md, "Decided in 8.4").
- **`TA_EFFECT_REQUEST` is a fetch at run time, answered in C, never by
  Python.** It is how a chart fetches what is not in its image (an
  `<invoke srcexpr>`, or a `src` the compiler did not match), and it stays (decided 2026-10-13; ADR 0012, decision
  8; boundary.md section 12). Core has already
  normalized the name and looked in the requesting segment's image
  (`tinyactors-core/src/system/route.c:439-497`), so until run-time
  fetching is built the extension answers every REQUEST with
  `ta_host_resume` and `TA_ERROR_INVALID`: the parent gets
  `error.execution` (`route.c:544-550`). It looks nothing up. How a binding
  will fetch is decided with the build-out (root `ROADMAP.md`, "Decided
  later"); not now. It is not the control plane
  (`ta_host_post`, `REPLY`, `NOTIFICATION`).
- **`.py` sources through `src`.** A chart writes `<script
  src="reader.py"/>`: a Python file, free of XML's whitespace and
  escaping, holding a script's statements (a function body, as an inline
  `<script>`), not definitions: a `def` is refused. The compiler stores
  the text in the image like an inline script's; the rewrite checks it
  with the chart's other code at `chart_attach`, so a refused construct
  refuses the chart when its image is added (`UnsupportedError`, naming
  the chart, its file, the script's line and the line in its text).
- **Portable modules are not a `"python"` chart's.** A chart-level
  `<script src="x.mjs">` is compiled into the image's module table and
  declared with `TA_EXPRESSION_MODULE`; the `"python"` datamodel refuses a
  chart that declares one at `chart_attach` ("a `.mjs` file is a portable
  module of an `"ecmascript"` chart; a `"python"` chart gets its modules
  from the host's `modules`"). QuickJS loads them for an `"ecmascript"`
  chart; the binding does nothing for them
  (`tests/test_modules.py`, the portable-modules fixture of
  `tinyactors-core/tests/run/`).
- **I/O processors are objects** (2026-11-19): `io_processors={type:
  processor}`, each with `receive(send)` (an `async def` allowed) and an
  optional `location` for its config entry; a plain function is refused
  with `TypeError` naming the type. `receive` is called once per
  `TA_EFFECT_SEND` whose `IO_PROCESSOR` is 1 + that type's index in the
  config's `ioProcessors`. Actor output to the application goes through
  them, and nothing else (ADR 0012, decision 6).
  - `send.traceparent`: the sending step's trace as W3C text, or `None`
    when the send is untraced. The effect holds the binary
    `ta_trace_context` (`tinyactors-core/include/tinyactors/trace.h:39-44`,
    `host.h:284`); `TA_EFFECT_FIELD_TRACEPARENT` formats it as text
    (`host.h:330`, empty when untraced), so the view formats it on first
    read, like every other field.
  - `send.answer(event, data=None, *, traceparent=send.traceparent,
    origin=None, raw=None)`:
    `ta_host_send` to the sending session (`SESSION`) with the send's
    `sendid`, `origintype` the processor's type, and the send's trace
    (decided 2026-10-13: an answer keeps the trace); passing
    `traceparent=None` starts a new trace. `origin` and `raw` are
    `ta_event_in`'s (2026-10-15, W3C's BasicHTTP: the location to reply
    to and the message as read). It returns `True` when delivered and
    `False` when the sender ended (`ta_host_locate` refuses its session,
    or `ta_host_send` gives `TA_ERROR_STALE`): the answer is dropped, as
    XState drops an event sent to a stopped actor, and nothing raises
    (the maintainer, 2026-11-18, the same rule as Node's); any other
    refusal raises.
  - `send.fail()`: `ta_host_send` with `TA_EVENT_IN_ERROR_COMMUNICATION`,
    the `sendid` and `send.traceparent`
    (`tinyactors-core/include/tinyactors/system.h:155-157`: core places
    `error.communication` in the sender's queue); the event name is not
    repeated. It returns `True` or `False` as `answer()` does.
  - An I/O processor that makes a request of its own carries the trace
    on:

    ```python
    def receive(self, send):
        headers = {"traceparent": send.traceparent} if send.traceparent else {}
        response = client.post(send.target, json=send.data, headers=headers)
        send.answer("http.response", response.json())   # keeps send.traceparent
    ```

    Not a proposal, a note: `answer()` formats the context as text and
    core parses it back. A binary context field on `ta_event_in` would
    avoid the round trip; nothing needs it now.
  - A plain function gets a **thin view** (below, "Thin views"); an
    **`async def`** handler is scheduled as a task and gets a
    **materialized record**, made before it is scheduled. A send's
    sender waits until the batch is acknowledged (`host.h`,
    `ta_host_run`), so a plain function's answer or `fail()` comes
    before the sender goes on; an `async def` handler answers after
    the ack, when the sender has gone on.
  - **An `async def` handler under the synchronous driver**, which runs
    no event loop: entering the `Host` with `with` raises `TypeError`
    naming the handler. The check is made at registration
    (`inspect.iscoroutinefunction`), and `async with` accepts it.
  - **A handler that raises before answering** (a plain function, or an
    `async def` task): the binding calls `send.fail()` for it, as ADR
    0009 has a runtime that cannot do what an effect asks answer with a
    failed completion, so the sender gets `error.communication`
    (`system.h:155-157`); the exception is raised from the driver after
    the turn, as any handler's is ("The loop").
- **`telemetry=handler(signal, data)`** is the application's
  exporter (bindings.md section 4, "What reaches the application"): at a
  `TA_HOST_EFFECT_TRACES` or `_LOGS` the extension takes the request
  (`ta_host_traces`, `ta_host_logs`), copies the view once into `bytes`
  (boundary.md section 7) and calls the handler with `"traces"` or
  `"logs"`; without a handler the request is taken and dropped, so the
  encoder goes on. An `async def` handler runs as a task (and, like an
  `async def` processor's, is refused under `with`); a handler's
  exception is raised after the turn and its request is lost (retrying is
  the application's I/O). **`host.metrics() -> bytes`** pulls
  `ta_host_metrics` the same way: outside a drain its batch of one output
  is acknowledged at once, from a handler it joins the open batch. At the
  stop, `trace.end` and the last takes go to the handler; an exception
  there is raised by `close()` once the host is freed, or by the driver
  whose call ran a close a handler asked for (2026-10-14). The last take
  counts as a call on the stack (a handler's `close()` is deferred, its
  `metrics()` joins the batch) and is bounded (64 batches of at most 64
  takes per signal), since a handler may make inputs there; `async with`
  awaits the tasks of an `async def` handler's last take. A take the
  allocator refuses is reported and retried at the next turn: core gives
  no second effect until a take.
- **Hibernation with a store** (2026-11-19, replacing `wake=`):
  **`store=`** is an object with `save(session, blob)`, `load(session) ->
  bytes` and `delete(session)`; the module ships **`MemoryStore()`** and
  **`SQLiteStore(path)`** (support.py, sqlite3, one table).
  **`resident=`** (with a store) is the most actors kept in memory: after
  a turn whose run went idle with more (`ta_system_stats_get` of each
  segment), the binding sweeps (`ta_host_sweep`, at most three
  revolutions and a slice of 1024 sessions in the arena at a time),
  hibernates (`ta_host_hibernate`) and saves each; an actor not at rest
  or holding a value outside the table stays; a `save` that raises wakes
  the actor back from the view (still valid before the ack), the
  exception fetched first since the wake runs the datamodel's Python
  code. A `TA_EFFECT_WAKE` loads, wakes (`ta_host_wake`) and deletes the
  blob; one a migration asks for (`TA_EFFECT_FIELD_MIGRATION`) while the
  bound is reached is kept in a dict on the host and loaded after a turn
  with room (room made by hibernating the actors at rest), so a migration
  of a mostly hibernated population moves the bound at a time. A
  terminated hibernated actor's blob is deleted. Without a store a WAKE
  is dropped: the actor stays hibernated until the application calls
  `host.wake`. **`host.sweep(max_scan, limit) -> list[int]`**
  (`ta_host_sweep`), **`host.hibernate(session) -> bytes`**
  (`ta_host_hibernate`, its blob copied once; outside a drain the batch
  of that output is acknowledged at once, from a handler it joins the
  open one, as `metrics()`; `TA_ERROR_STATE` when the actor is not at a
  stable point) and **`host.wake(session, blob)`** (`ta_host_wake`) stay,
  operator calls for an application with a policy of its own. A blob
  wakes only in the host that made it: `Host(...)` fills
  `ta_host_environment.nonce` with `os.urandom(8)`, so `wake` refuses
  another host's blob with `TA_ERROR_INVALID`; `Host.restore` draws none,
  keeping the snapshot's identity. An output taken with no batch open
  opens a batch of its own, which the binding acknowledges at once; with
  one open (a handler's call) it joins it. The binding tracks this with
  a flag set from a take to its ack, never by guessing from the call
  depth; and a drain stops at its bound before a take, so no batch stays
  open between turns. A blob the copy into `bytes` fails on is woken
  back from the view before the ack. `tools/stress.py` is the pattern at
  scale, with SQLite.
- **Migration** (bindings.md section 4, 2026-10-14; the handler made the
  host's, and "migration" renamed migration, 2026-10-15): **`host.migrate(*,
  chart=None, session=None, wake=False, timeout=0) -> migration`** is
  `ta_host_migrate` (every chart, a chart's name, or one session;
  `TA_HOST_MIGRATE_WAKE`; a timeout in seconds, converted to host ticks
  rounded up and counted from the clock advanced at the call) and returns core's migration id; the migration
  moves actors in later runs, so the call schedules a turn. Its
  `MIGRATION_DONE` goes to the host's **`migration_done=handler(result)`** with `{"migration", "migrated", "failed", "pending"}`, the
  pending sessions read with `ta_host_migration_pending` at the dispatch
  (valid until the next run) into a `bytes` the list is made from;
  without the handler nothing is read. A handler of the host, not of the
  call: nothing waits in a table of ours, and a restored host's
  migrations reach the handler `Host.restore` was given.
  **`migrated=handler(migrated)`** gets each
  `TA_HOST_EFFECT_MIGRATED` as a thin `Migrated` view (`session`,
  `segment`, `chart`, `migration`); without it nothing is read.
  `SEGMENT_FREED` is dropped: the host keeps the images. With `store=` and
  `resident=` a migration's WAKEs are loaded as room allows (above);
  `tools/migration.py` is the pattern.
- **Snapshots** (2026-10-14): **`host.snapshot() -> bytes`** is
  `ta_host_snapshot_pack` with one datamodel state, labelled
  `tinyactors-cpython`: a CBOR map of the `"python"` datamodel's state
  (below, "The "python" datamodel") and quickjs's
  (`ta_datamodel_ecmascript_snapshot`), copied once into `bytes` (no
  arena: a snapshot's size is no call's scratch). **`Host.restore(snapshot,
  charts, **Host's keywords)`** is a class method that runs
  `Host(...)`'s creation with `ta_host_snapshot_unpack`,
  `ta_host_snapshot_image` and `ta_host_restore` in place of
  `ta_host_create`, then restores both datamodels before anything runs,
  then adds each image of `charts` the pack does not hold (bytes
  compared with `ta_host_snapshot_image`'s: a new version);
  a pack another program labelled is refused, an unaligned buffer copied.
  The restored host's clock reads its ticks plus an offset (mod 2^64)
  that puts it at the snapshot's time when it is restored (bindings.md
  section 7), whatever the clock reads. The effective config's system id
  must be the pack's. Quiescent only, which core checks first, before the
  datamodels' state is built: from a handler (a batch is open), with an
  effect or a reply pending, or during a migration, `TA_ERROR_STATE`.
  The services the application runs are not in it: the restored host's
  first run announces each external invocation again (below, "Invoked
  services").
  The ECMAScript state is written into room for the last one's length,
  so it is written once in the usual case.
- **Invoked services** (bindings.md section 4, 2026-10-14):
  **`services={type: handler(invocation)}`**. At a
  `TA_EFFECT_INVOKE` the handler of its type (`EVENT`) gets a record,
  `tinyactors.Invocation` (made before the ack: a service outlives it),
  of `session`, `invokeid` (`SENDID`), `type`, `src` (`TARGET`), `data`
  (the payload's value), `traceparent`; the type, src and invokeid are
  interned, shared by a population. What the handler returns is the
  service, kept in a dict on the host keyed by core's `INVOCATION`
  id, as bindings.md says: no table of invoke ids.
  **`invocation.send_back(event, data=None)`** is `ta_host_send` with
  `TA_EVENT_IN_FROM_INVOKE` and the id, **`invocation.done(data=None)`**
  with `TA_EVENT_IN_INVOKE_DONE` (the service is dropped then); both
  refuse with `TA_ERROR_STALE` once it ended. A `TA_EFFECT_SEND` with
  `IO_PROCESSOR` `TA_NIL` goes to the service's **`receive(send)`**
  (a thin `Send` view, `type` `None`), a `TA_EFFECT_UNINVOKE` to its
  **`stop()`** (then it is dropped); both optional. No handler, or a
  handler that raises: `ta_host_send` with
  `TA_EVENT_IN_ERROR_COMMUNICATION` to the invoker, and a handler's
  exception is raised after the turn (no handler raises nothing: a chart
  picks the type); none when an UNINVOKE of the same invocation follows
  in the open batch (cancelled in the run that started it). A failed
  start stays as an entry marked failed, so each send to it gets
  `ERROR_COMMUNICATION` with its sendid, until the UNINVOKE (no `stop`).
  A handler that calls `done` leaves nothing kept. A `receive` that
  raises is a crash: the invoker gets `ERROR_COMMUNICATION` with the
  send's sendid, the entry stays as failed without the service (dropped,
  not stopped). **`invocation.restored`** is `TA_EFFECT_FLAG_RESTORED`:
  a restored host's first run announces each invocation that was
  running (core keeps its type, src and params), the handler
  `Host.restore`'s `services=` names starts it again (or a stand-in), and
  a type with no handler gives `ERROR_COMMUNICATION` without raising.
  At the stop the services are dropped, not
  stopped, as pending handlers are. `tools/services.py` is the pattern.
- **Other systems** (ADR 0014, 2026-10-15; ADR 0017, 2026-10-16): the
  host's **`transport=handler(send)`** gets every send to another
  system's address (core decides local or not), a `TA_EFFECT_SEND` with
  `IO_PROCESSOR` 0 (the SCXML processor), as a `Send` view (`type` `None`;
  an `async def` handler is refused under `with`); it needs no config,
  and without a handler the binding fails each such send. Its
  `send.origin` is `TA_EFFECT_FIELD_ORIGIN`, the sender's address. A send
  between systems is one message in two halves (ADR 0017, decision 4,
  2026-10-16): **`send.message`** is the outgoing half, a dict of the
  fields of `ta_event_in` (`target`, `event`, `data`, `sendid`, `origin`,
  `traceparent`), and the other side's **`host.send(message)`** the
  incoming half, which ignores keys it does not know; `host.send(target,
  event, data, *, sendid, traceparent, origin)` is the same call with the
  fields spelled out, `target` a session or a local address core resolves
  (`ta_host_resolve`) before the payload is made in the target session's
  datamodel. A failure is never a key of a message: **`host.fail(target,
  sendid)`** (`TA_EVENT_IN_ERROR_COMMUNICATION`) is the application's
  explicit call, when it believes the other side; `send.fail()` does it
  inside the handler. `send.origin`, and the transport's `send.target`,
  are `Address` values, whose **`.system`, `.session`, `.name`** core's
  parser reads (`ta_address_parse`; decision 5), so neither the binding
  nor the application parses the grammar. No peers, envelopes or routes:
  the transport, the wire encoding and trust are the application's.
- **`tinyactors.read_snapshot(data) -> Snapshot`** (`src/snapshot.c`) reads
  a pack of this build without a host, over core's snapshot reader
  (`tinyactors-core/docs/snapshot-requests.md`): the reader made in a
  `bytearray` of its size (`ta_host_snapshot_reader_size`, `_open`: the
  pack copied and each live segment's region read into it), private to
  the `Snapshot` and never resized. **`snapshot.request(method,
  params=None)`** is `ta_host_snapshot_reader_request` in core's shapes,
  its working memory through the binding's allocator for the call
  (`ta_python_snapshot_answer` in `src/host.c`, beside
  `ta_python_trace_history`); the MCP server's snapshot tools forward to
  it. The other methods mirror core's readers a segment at a time over
  it, in Python's shapes (snake_case keys and names): `actors`, `actor`,
  `configuration`, `mailbox`, `timers`, `stats`, `charts`, `trace_kept`,
  `traces`. Test: `tests/test_read_snapshot.py`.
- **The MCP server, `tinyactors_mcp`** (`mcp/`, a package of its own,
  opt-in, with no native code): the same server as Node's `@tinyactors/mcp`
  (docs/adr/0021 in the repository root), over this module's public API
  and the MCP SDK (`mcp`, pinned in `mcp/uv.lock`) only. Its tools are
  core's catalog, which the build embeds (`build/generated/mcp_tools.inc`)
  and the module's public **`tinyactors.mcp_tools()`** returns as JSON
  text (Node's `@tinyactors/node/mcp-tools.json`), so the server and the
  module come from one release; it is data, not a core call, so it has no
  row in `docs/api-map.md`, as Node's export has none; it forwards a `snapshot` tool to
  `snapshot.request` and a `host` tool to the typed method of its request,
  and writes the binding operations (`tinyactors-core/mcp/README.md`): the
  tap over the host's keywords, copies restored with stand-ins and driven
  synchronously on a simulated clock, compile, deploy, send, `ask`,
  terminate. `mise run test` syncs its environment (`uv sync --frozen`),
  runs `mcp/tests/` and the MCP suite (`tinyactors-test/docs/mcp.md`)
  against `mcp/tests/fixture.py`. Not packed or published yet.
- **`log=handler(entry)`** gets this host's `<log>` lines
  (`TA_EFFECT_LOG`) as thin views of `(session, label, text)`, no chart
  (decided 2026-10-13). Without a handler, the lines are discarded.
- **Typed methods over post**: `actor_state`, `actor_context`,
  `actor_list`, `actor_get`, `host_stats`, `host_config` and `trace_*`
  (one per method of `tinyactors-core/docs/requests.md` that Python has
  no direct call for: `actor.send` is `host.send`, so it has none;
  2026-10-15, the API review), each
  `(handler, on_error=None, /, **params)`, returning `None`, with
  `on_error` also taken by keyword (never passed to core as a param): the
  method's other params are keywords, passed to core as given, so core checks them and
  answers in the reply (8.4; ROADMAP.md, "Decided in 8.4"). The handler `(result)` runs when the method's
  `REPLY` is dispatched, in a later drain; `on_error(error)` gets a
  `TinyactorsError(code, reason, path, message)`; an error with no
  `on_error` is raised by the driver after the turn. A refusal at the
  call (`ta_host_post`: `TA_ERROR_NO_MEMORY`, `TA_ERROR_STATE`) raises at
  once. **Given no handler** (the maintainer, 2026-11-19, Node's shape;
  root ROADMAP.md, step 8.6, item 20), under asyncio a method returns a
  future of the host's loop that its reply settles, the error raised as
  its class; still pending at close it never completes; under the
  synchronous driver it raises `TypeError`. No synchronous request, no
  raw `post`, no reply object.
- **The message id is the handle of a row in the pending table**
  (`ta_table`) holding `(handler, on_error)`: the drain reads the
  `REPLY`'s `id` in C, finds the row with `ta_table_get` (O(1); the
  generation refuses a stale id), removes it and calls the handler. At
  `ta_host_free` the remaining rows are dropped and their handlers never
  called.
- **`DONE` and `ERROR` go to `on_done` and `on_error`** (above; the
  datamodel's rows of the session went with `destroy`); no notification is
  defined (`actor.subscribe` and `actor.changed` are removed, ADR 0012
  decision 4), and the extension drops a
  `TA_HOST_EFFECT_NOTIFICATION` whose method it does not know.

## The loop

The extension runs embedding.md's loop (section 2) in C: the guide's two
functions (bindings.md section 3) with our names. The comments carry the
rules:

```c
static void ta_python_drain(ta_python_host *host) {         /* one batch at a time */
    const ta_host_effect *e; uint32_t n;
    while ((n = ta_host_effects(host->h, &e)) > 0) {
        for (uint32_t i = 0; i < n; i++) ta_python_dispatch(host, i);
                                                            /* handlers may call the host:
                                                               inputs apply now, effects come next take */
        ta_host_effects_ack(host->h);                       /* everything handed out for it ends */
        host->acks++;                                       /* this batch's thin views are stale from
                                                               here: core keeps no batch counter */
    }
}

/* one turn: returns what the driver does next */
static ta_python_next ta_python_turn(ta_python_host *host) {
    ta_python_drain(host);                                  /* what inputs and posts appended:
                                                               a pending reply needs no run */
    ta_host_advance_time(host->h, ta_python_now(host));     /* ta_system_time: ticks at host.config's
                                                               rate, wall ns */
    for (;;) {
        ta_run run = ta_host_run(host->h, TA_PYTHON_BUDGET); /* bounded: fuel per call */
        ta_python_drain(host);
        switch (run.status) {
        case TA_RUN_EFFECTS:                                /* senders waited for the batch the drain
                                                               acked: they go on now */
        case TA_RUN_EFFECTS_FULL: continue;                 /* run again now */
        case TA_RUN_YIELDED:      return TA_PYTHON_NEXT_YIELD; /* budget spent, actors still runnable */
        case TA_RUN_IDLE:         host->deadline = run.next_deadline; /* UINT64_MAX: none */
                                  return TA_PYTHON_NEXT_IDLE;
        case TA_RUN_EXHAUSTED:    host->pool = run.detail;  /* a TA_POOL_* */
                                  return TA_PYTHON_NEXT_EXHAUSTED;
        case TA_RUN_FAULT:        host->fault = (ta_status)run.detail; /* negative: ta_status_name */
                                  return TA_PYTHON_NEXT_FAULT;
        default:                  host->fault = TA_ERROR_UNSUPPORTED;  /* a status unknown here */
                                  return TA_PYTHON_NEXT_FAULT;
        }
    }
}
```

`ta_run` and the statuses are `tinyactors-core/include/tinyactors/system.h:196-218`,
`ta_system_time` is `system.h`'s. `ta_host_run` refuses while a batch
is open (`TA_RUN_FAULT`, detail `TA_ERROR_STATE`), which the drain before each run rules out. There is no nested
drain: Python code a handler runs may call the `Host` to add inputs, post
or read views; it never takes or acks.

| `ta_python_turn` returns | Synchronous driver (`run_until_idle()`, `SimulatedClock.increment(seconds)`) | asyncio (`await host.idle()`) |
|---|---|---|
| `TA_PYTHON_NEXT_YIELD` | check signals (`PyErr_CheckSignals`; a `KeyboardInterrupt` is raised between turns), then turn again | yield to the loop: `loop.call_soon(turn)` |
| `TA_PYTHON_NEXT_IDLE` | `run_until_idle()` returns; `increment(seconds)` advances the simulated clock (`ta_host_advance_time`, the simulated time as the wall clock) and turns until idle, arming nothing | one `loop.call_at` timer at `deadline` (none at `UINT64_MAX`), replacing the last; `idle()` completes; an input from outside a turn schedules one turn with `loop.call_soon` |
| `TA_PYTHON_NEXT_EXHAUSTED` | raise `MemoryError` naming the pool; the host stays usable and the next turn goes on where the run stopped | the same, from the turn |
| `TA_PYTHON_NEXT_FAULT` | raise `TinyactorsError` with `ta_status_name(fault)` (the detail); not retried | the same |
| a handler raised, or a reply's error had no `on_error` | finish the turn (the ack comes anyway), then raise the first | the same |

- **Time in the API is seconds** (an `int` or a `float`), converted
  with the config's `ticksPerSecond`: `next_deadline`, `migrate`'s
  `timeout`, `SimulatedClock.increment` and `.now` (2026-10-15, the API
  review), and **`host.now()`**, the host's clock as it reads now (a
  `SimulatedClock`'s time or `ta_runtime_now_ns`, with a restored host's
  offset), advancing nothing, as Node's `host.now()` in seconds (the
  maintainer, 2026-11-28: an oversight here; a journal replayed on a
  restored host needs it). Ticks stay inside the extension.
- **Both clocks before every run**, and at creation and before an input
  that depends on them (spawn, deliver, every typed method: a
  `trace.watch` ends at a time of the host's clock), and with an encoder
  after every run too (the run's span records are stamped between the
  clocks around it; else they stretch over the handlers of the drain
  after it, to the next advance), one timer (an asyncio `TimerHandle`) at
  `next_deadline`; the synchronous driver arms none (`host.run()`, which
  slept to it, was removed on 2026-11-19: asyncio serves a program that
  waits for timers). A host created with a
  `SimulatedClock` arms no timer.

## Lifetimes and thin views

ADR 0012: **everything the host hands out about a batch lives until the
ack** (effect fields, `TRACEPARENT`, traces, logs, metrics,
hibernation blobs), across any later call into the host. A
datamodel's outputs live until its next call. Snapshots and the refused
config's error fill a `ta_buffer` the extension lends.

**Thin views.** Wherever C values are exposed to Python, the extension
hands out a thin view where it can, not an eager conversion, as the
datamodel does with `_event.data` (the row's value, not a copy). A view
is a small object holding the `Host`, the ack count when it was made, and
the effect's index; it converts a field when Python reads it, with the
accessors (`ta_host_effect_number`, `_text`), and caches it. A handler
pays nothing for a field it does not read.

- **Staleness:** the `Host` counts acks (`host->acks`, bumped after
  `ta_host_effects_ack` in `ta_python_drain`). Reading a view's field
  when the count differs, or after the host was freed, raises
  `TinyactorsError` with status `TA_ERROR_STALE` (`ta_status_name`, the
  status core gives a stale handle, `types.h:108`), and so do a stale
  send view's `answer()` and `fail()`. Core has no batch counter and needs
  none: only the extension acks. What a handler already read out of a
  view is a Python object and outlives the ack.
- **`send.data`:** for a payload of the `"python"` datamodel, the row's
  value itself (the payload is retained by core until the ack,
  `host.c:1187-1191`, `:1044-1048`): no conversion. Capture copied it for
  this send, so no actor holds it any more. For a quickjs payload,
  converted on first read: `ta_datamodel_ecmascript_payload_to_cbor`
  (a view valid until quickjs's next call) read at once with
  `ta_cbor_reader` into Python objects.
- **Materialized, and when:** an `async def` processor's body runs after
  the ack (the task starts when the loop next runs it, after the drain
  returns), so before scheduling it the extension builds a record:
  `session` (`int`), `sendid` (`str`), the processor's type (the `str`
  the extension holds from the config), `event`, `target`, `data`,
  `traceparent` (`str` or `None`). Its `answer()` and `fail()` work any time while the host lives
  (`ta_host_send`'s refusal, a session that ended, raises). Not chosen:
  materializing every live view at the ack (a list of views per batch,
  and conversions of fields nobody may read); copying `session` and
  `sendid` into every view (a `str` per send, read or not). A plain
  function that wants to answer later reads the fields it needs and is
  written as `async def`, or answers before it returns.
- **Converted once, not viewed:** a reply's `result` is decoded with
  `ta_cbor_reader` when its `REPLY` is dispatched, and the handler gets
  Python objects. The trace: its `WIRE` lives until the ack; its one
  reader is the handler, which reads it whole and often keeps it
  (`host_stats` stored for a dashboard); a view of a nested CBOR map
  would need random access into bytes that end at the ack. The `id` is
  read in C only.

| Object Python sees | Owner | Created | Converts | Valid until | Thread |
|---|---|---|---|---|---|
| `Host` | the application | `Host(...)` | the config, into the arena, for `ta_host_create` | `with` exit, `close`, or the collector (a fallback) | the creating one; others refused |
| `send` (thin view) | the handler, borrowed | dispatch of a `TA_EFFECT_SEND` to a plain function | `session`, `sendid`, `event`, `target`, `data`, `traceparent` on first read | the ack; then stale | the host's |
| send record | the task | dispatch, before scheduling an `async def` processor | every field, at once | the collector | the host's |
| log `entry` (thin view) | the handler, borrowed | dispatch of a `TA_EFFECT_LOG` | `session`, `label` (`AUXILIARY`), `text` (`EVENT`) on first read | the ack; then stale | the host's |
| `Compiled` | the application | `compile_charts` | — | `with` exit, `close()` (`ta_compile_free`), or the collector (a fallback) | the creating one |
| `compiled.image` | the `Compiled`, then the application | first read | `ta_compile_image`'s bytes, copied once | the collector | the creating one |
| `compiled.diagnostics`, a `CompileError`'s diagnostics | the application | `compile_charts` | every diagnostic, once (their strings live in the result's arena until `ta_compile_free`) | the collector | — |
| a reply's `result` | the handler | dispatch of a `TA_HOST_EFFECT_REPLY` | the whole result, once | the collector | the host's |
| `TinyactorsError` from a reply | `on_error`, or the driver | the same dispatch | `code`, `reason`, `path`, `message` | the collector | the host's |
| `Actor` | the application | `spawn`, `actor()`, `send.sender`, `on_done` | — (`host` and `id`, an `int` of 64 bits) | — (an ended actor's calls raise `StaleError`) | the host's |
| `_event` (in a chart) | the session's instance | `bind_event` | the strings during the call (`datamodel.h:35-37`); `data` is the row's value, the Event holds a reference on the row | the next `bind_event`, `detach_event` or `destroy` | the host's |
| system variables (in a chart) | the session's instance | `create` | once, during the call (`datamodel.h:62-63`); immutable, shared by reference | the session's end | the host's |

## The host's allocator

The host allocates through the `ta_allocator` its environment gives it
(`tinyactors-core/include/tinyactors/allocator.h`), and this binding gives
it `PyMem_RawMalloc` and `PyMem_RawFree`, which are in the limited API
from 3.13 (CPython's `Include/pymem.h`, 3.13: lines 90-98), the wheel's
floor. The raw domain needs no GIL ("Memory allocator which doesn't
require the GIL to be held", the same file, line 91), which a
free-threaded build has none of anyway. Python's own objects stay outside
the host's allocator; the README says so (bindings.md, section 8). The
two functions take core's parameter lists (`void *context, size_t size,
size_t align` and `void *context, void *ptr, size_t size`), which the
lint exempts by that signature. `malloc`, `calloc`, `realloc` and `free`
stay refused by the layer lint.

**Alignment: `align` is at most 8, and `PyMem_RawMalloc` gives 16.** The
host passes 8 on every allocation it makes
(`tinyactors-core/src/host/host.c`, `host_alloc`), the largest alignment
a region object needs is 8 (`src/base/config.h`, `TA_ALIGN_MAX`), and the
allocator's contract says "a power of two, at most 8 from this library"
(`include/tinyactors/allocator.h:9`). A spike on CPython 3.13.16 (macOS
arm64) called `PyMem_RawMalloc` 800 times, sizes 1 to 100000, under
`PYTHONMALLOC` default, `debug`, `malloc` and `pymalloc`: the smallest
alignment seen was 16 in every mode. So the binding's `alloc` need not
align by hand (an `assert(align <= 8)` states the contract). A raw
allocator an application installs with `PyMem_SetAllocator` is not
covered by the spike (unverified).

## The binding's memory

The extension allocates almost nothing (bindings.md, section 6), and
what it allocates comes from the host's allocator through core's base
APIs:

- **One `ta_growable_arena` per host** (`tinyactors/arena.h`, ADR 0012
  decision 5), created with the `Host` and freed with
  it; its chunks are kept. Each API call takes a mark at entry
  (`ta_growable_arena_position`) and releases to it at exit
  (`ta_growable_arena_release`), on every path, exceptions included. A
  call made while another is running on the same thread (a `__iter__`,
  a getter, a `__del__` that calls the `Host`) allocates above the outer
  mark and releases to its own: nothing moves and the outer call's
  memory is untouched. It holds the call's CBOR (the config, a typed
  method's params, a payload for quickjs, `tinyactors.encode`), written
  by a `ta_cbor_writer` whose allocator is the arena's `ta_allocator`
  view; converted text; and the `ta_event_in` structs of a `send_many`.
- **Strings go to core as the `str`'s own UTF-8**, a view for the call
  (`PyUnicode_AsUTF8AndSize`; CPython keeps the UTF-8 in the `str` object
  once made, so a non-ASCII `str` pays that once), bytes through the
  buffer protocol. A `traceparent` is such a view too: core parses the
  W3C text itself ("The API").
- **The value table accepts exact built-in types** (`PyDict_CheckExact`,
  `PyList_CheckExact`, ...), so a conversion runs no user code: a `dict`
  or `list` subclass is refused (decided 2026-10-13).
- **Tables** (`ta_table`, `tinyactors/table.h`), grown through the host's
  allocator, freed with the host; keep handles, never row pointers
  across a `ta_table_add`:

  | Table | Row | Added | Removed |
  |---|---|---|---|
  | charts | the chart's class, its compiled functions, its slot names | `chart_attach` | `chart_detach` |
  | sessions | `{instance, chart, extra}`: the instance, its chart's row, the params until the first event or the old bindings after a `deserialize` | `create`, `deserialize` | `destroy` (after `serialize` too: a hibernated session is its blob) |
  | payloads | `{value, refcount}` | `capture`, `from_wire`, an input (`send`, `spawn`'s params, `answer`'s data), `migrate`'s bindings | refcount 0: the last reference is dropped after the outer call into core returns (deferred: dropping it can run Python code) |
  | pending | `{handler, on_error}` of a typed method | the method's call | its `REPLY`'s dispatch; `ta_host_free` (dropped, not called) |
  | asks | `{future}` of an `ask` | `ask` | its reply's dispatch; its future's cancel; `ta_host_free` (dropped, never settled) |

- **The datamodel's last output.** `to_wire`, `serialize` and
  `payload_serialize` write with a writer the datamodel keeps, overwritten
  by its next call; strings handed back to core (`eval_string`, `log`)
  are the UTF-8 of a `str` the datamodel holds until its next call.
- **Payloads are copied, not encoded,** between the API and the
  `"python"` datamodel; CBOR only toward quickjs. A
  value the application passes in becomes a payload of the target
  session's datamodel (its chart's `datamodel`, `ta_image_chart_datamodel`).
- **Statuses are named by core:** a bare status in a message is
  `ta_status_name(status)` (`"TA_ERROR_STATE"`), never a table of ours.
- **The binding's own blocks are counted** apart from core's: a host's
  tables, its arena and the `"python"` datamodel's kept writer grow
  through the host's `allocator`, a counting allocator over the raw one
  (`ta_python_counted` in the host: the bytes held, the peak and the
  blocks; nothing per event: the allocator is called at growth and
  close); core's host gets the raw allocator uncounted, since core counts
  its own (`host_stats`' `allocatedBytes`). The module's private
  `_binding_memory(host)` reads the count for the binding's tests; it is
  in no document, `docs/api-map.md` or the stubs: no public API
  (docs/proposals/memory-accounting.md, O1). Test:
  `tests/test_memory.py`, 0 bytes after close.
- **Where the allocator is called:** in the host's create, free and
  allocator, and through core (`ta_table`, `ta_growable_arena` while it
  grows, the compiler's options); nowhere else, nothing per event or per
  evaluation. The lint rule `allocation-in-tables-and-host` checks it.
- **Images are bytes:** `ta_host_add_image` copies them, so a `Compiled`
  can be closed once `add_image` returns. No image rows, no
  `SEGMENT_FREED` bookkeeping. The compiler allocates through
  `ta_compile_options.alloc`, which the extension sets to
  `PyMem_RawMalloc` and `PyMem_RawFree` as for the host; a resolver's
  text and messages go into the compilation's scratch arena
  (`request->scratch`, from the start of `ta_compile_charts` to its
  return), so the extension keeps nothing per `src` past the call.
- **A `Compiled` holds a compile result** until its `close()`;
  `compiled.image` is a copy of the image as `bytes`, made at its first
  read, so no buffer refers to the result once it is freed.

## The "python" datamodel

Registered when `datamodels` names `"python"` (in its order); matched by
the chart's `datamodel="python"`.

- **Per chart, once, at `chart_attach`:** a class whose `__slots__` are
  the chart's `<data>` ids and `_event`, with read-only properties
  `_sessionid`, `_name` and `_ioprocessors` (reading the session's system
  variables object). The chart has no methods: its logic is in the
  host's modules ("The API", `modules`). Every expression is compiled
  once, by a restrictive
  rewrite of its AST, into a function of the session: `tries < 3` becomes
  `s.tries < 3`. A name the chart does not declare, or a construct the
  rewrite does not allow, is a compile error, reported when the
  expression is evaluated as `error.execution`, as SCXML requires
  (W3C test 312: an illegal expression in `<assign>` raises
  `error.execution`). `In(state)` calls `ta_datamodel_environment_in`
  with the evaluation's environment. A `<script>` is a function body
  (decided 2026-12-03): compiled at `chart_attach`, inline or from a
  `.py` file, its statements run at each execution; a name it assigns
  that the chart declares is the session's, any other is a local, gone
  when it returns. A script the rewrite refuses refuses the chart
  (`ChartRefusal` in support.py, written into `ta_datamodel_chart.error`
  with `TA_ERROR_UNSUPPORTED`: `UnsupportedError` from `add_image` and
  `Host(...)`), and so do a `.mjs` declaration (`TA_EXPRESSION_MODULE`)
  and a `<data>` id that is a module's name.
- **The rewrite's allow-list** (decided 2026-10-13), held in
  `src/datamodel/support.py` (Python, embedded by the build: the AST is
  not in the limited C API, so the rewrite walks it with Python's `ast`,
  once per chart; `expressions.c` is its C side) and the README:
  - *expressions:* literals, arithmetic, comparisons, boolean operations,
    conditional expressions, indexing and slicing, comprehensions and
    generator expressions, f-strings, calls to the host's modules
    (`module.function(...)`) and to the allowed builtins, attribute
    access except dunder names;
  - *statements*, in `<script>` and `.py`: assignment, plain or
    augmented, to a variable, a name of the script's own, or the items
    or attributes of either (the variables: the `<data>` ids, then the
    names a `<foreach>`'s `item` or `index` (core's
    `TA_EXPRESSION_ITEM`) binds, declared by the chart, `None` until
    set; 2026-10-15, for W3C tests 150, 151 and 525); `if`, `for`,
    `while`, `pass` and expression statements;
  - *refused:* `def` and `return` (the logic is the host's modules'),
    `import`, `global`, `nonlocal`, `lambda`, `await`,
    `yield`, the walrus (`:=`), `del`, `try` and `raise`, `with`,
    `class`;
  - *builtins:* `len`, `min`, `max`, `sum`, `abs`, `round`, `sorted`,
    `reversed`, `enumerate`, `zip`, `range`, `any`, `all`,
    `isinstance`, `hasattr` (2026-10-15: whether an `_event` field is
    bound, W3C test 330), `str`, `int`, `float`, `bool`, `list`, `dict`,
    `tuple`, `set`, `frozenset`, `map`, `filter`; and not `open`,
    `eval`, `exec`, `getattr`, `setattr`, `vars`, `globals`,
    `__import__`.
  - **It is not a sandbox.** It keeps a chart inside SCXML's scope rules;
    charts in Python are trusted code (bindings.md section 8), and the
    README says so.
- **Per session, one instance.** The system variables are made into
  Python objects once, at `create` (core's views are valid only during
  that call, `datamodel.h:62-63`), immutable, and shared by reference.
  Assigning to an undeclared name or to a system variable raises
  (`__slots__`, read-only properties), and the evaluation is
  `error.execution`.
- **`_event`:** one immutable Event per event, built at `bind_event`
  (its strings converted during the call, `datamodel.h:35-37`), holding
  its data's payload value (the row's value itself, a reference on the
  Python object rather than on the row, so core's release of the row
  frees the row and the Event keeps the value); `_event.data` is that
  value. The datamodel sets `TA_DATAMODEL_EVENT_DETACHABLE`, so core calls
  `detach_event` at the stable point after the event's macrostep
  (`src/core/core.c:468-478`, `:1870`) and frees its own copy of the
  event. The datamodel keeps the Event and its value until the
  next `bind_event` or `destroy`: SCXML keeps `_event` bound to the last
  event until another is processed (5.10), so the `<onexit>` handlers of
  an actor terminated at rest read it (`core.c:1876-1878`) and
  `serialize` writes it. `detach_event` has nothing to drop.
  Its strings are shared, by core's ids for them and with the lifetime
  of their owner, never through a table of strings: the name by
  `name_id` in the chart row's `names`, the invoke id and the origin by
  `invoke_slot` in the chart row's `invokeids` and `origins` (the text is
  checked: an id generated per execution gets a `str` of its own), the
  origintype by `origintype_id` in the I/O processor types the datamodel
  keeps from the system variables, the type among the module's three.
  A blob or a snapshot keeps the three ids with the Event, so a woken or
  restored session shares them again.
- **Capture** (`<send>` data, `<donedata>`, invoke params) copies mutable
  values crossing to another actor and shares immutable ones; actors
  share no mutable value.
- **Hibernation writes the session out.** `serialize` writes the
  session's declared variables and its `_event` as CBOR through the value
  table (`{"vars": {id: value}, "event": [its eight fields and core's ids of
  its name, invoke and origintype] | null, "chart": [segment, index]}`),
  with the writer the datamodel keeps until its next call; core puts the
  bytes in the blob and calls `destroy`, which removes the row: a
  hibernated `"python"` session's instance, variables and `_event` are
  gone, and the blob the application stores holds them. The payloads of
  its pending delayed sends and of the events waiting in its mailbox stay
  in the payload table: those stay in the host, and the blob does not
  carry them. `deserialize` reads it back into a new instance
  of the chart's class (a new row, so a new handle), and keeps the old
  bindings in the row for `migrate`. A blob of the same chart (its
  `"chart"`), or one without the key, that holds a name the chart does
  not declare is refused (the datamodel keeps why in `refused`; `wake`
  and a store's load raise `InvalidError`, a snapshot's restore too): a
  migration's blob names another chart and keeps only what both
  declare. A variable holding a value outside
  the table (a `set`, a `tuple`, an object) makes `serialize` refuse with
  `TA_ERROR_UNSUPPORTED`: `Host.hibernate` raises and the session stays
  resident. Decided 2026-10-14, replacing "hibernation keeps the handle"
  (2026-10-13): with the handle, a hibernated session kept its instance
  on the Python heap, so hibernation freed the region but not the
  memory a population of millions needs to leave. The same `serialize`
  serves a migration's export (`ta_host_migrate`), which reaches
  it with no reason (`tinyactors-core/src/system/hibernate.c:329`), with
  `payload_serialize` for the payloads of pending delayed sends: an actor
  that holds a value outside the table, or has such a payload pending,
  refuses that too (its migration fails and it stays on the old
  version). Migration within the host (`tests/test_migration.py`, the
  suite's `migrate` scenario): `deserialize` with the new chart makes an
  instance of the new class and sets the variables both declare;
  `migrate` returns the old bindings as a payload, exactly the old
  chart's variables (quickjs's also names the new chart's new variables,
  undefined).
- **Snapshots of the datamodel** write, as one CBOR document through the
  value table, the session, payload and loop tables' handle namespaces
  (`ta_table_snapshot`) and every row: a session's variables, `_event`,
  `extra` and system variables, each value as CBOR of its own (so it
  nests as deep as in a send), with its chart named by its attachment's
  segment and the chart's index (`ta_datamodel_chart.segment`: two
  segments may run one image, and the restore attached the charts again,
  under new handles); a payload's value and references; a loop's items.
  The restore puts the namespaces back (`ta_table_restore`) and fills the
  rows at their handles, refusing a row twice or rows that do not match
  the tables. A value outside the table refuses the snapshot
  (`TA_ERROR_UNSUPPORTED`, a `MemoryError` stays one); values shared
  between variables are copied apart.
- **What a session costs** is the memory example's to say
  (`examples/memory/`, run by `mise run test`): per actor, message,
  delayed send and hibernated actor, the core's reservation and use from
  its definitions and counters, the host's other allocations, quickjs's
  heap with its blocks, and the process's memory beside them,
  informational (docs/proposals/memory-accounting.md). A `"python"`
  session's instance and values are Python objects, which no column of
  ours sees (no `tracemalloc`: it also saw the region and the binding's
  tables); its row in the binding's session table is the binding's,
  counted apart ("The binding's memory"). Compiled code belongs to the
  chart, never to a session.

## C rules

- **At most three parameters** for every C function this binding defines
  or declares, static helpers and callback types included (root
  `AGENTS.md`, "At most three parameters"). A function whose signature a
  typedef fixes is exempt by that typedef, not by name: `PyCMethod`
  (`METH_METHOD | METH_FASTCALL | METH_KEYWORDS`, five parameters),
  `PyCFunctionFastWithKeywords` (`METH_FASTCALL | METH_KEYWORDS`, four),
  `ta_allocator`'s two. `tools/lint/utils/fixed-signature.yml` lists them
  by their parameter types; add a typedef there, with its header and line,
  before a function it fixes fails the rule.
- **Bytes are `ta_bytes` in and `ta_buffer *` out**, never a pointer and a
  length, in every function (`buffers-are-ta-buffer`).
- **No serialization on the hot path** (root `AGENTS.md`): spawn, send,
  send_many, terminate, deliver, advance_time, resume, run, the effects
  and their ack take and give C structs. CBOR is for `ta_host_post`, the
  config and bytes that leave the process.
- **Acronyms** are all capitals or all lowercase (root `AGENTS.md`,
  "Acronyms"): `ta_python_otlp_writer`, `TA_PYTHON_IO_...`.
- **Layers**, each an ast-grep rule:
  - `extension-calls-core-and-python`: `src/` calls core (`ta_*`, `TA_*`),
    CPython's API (`Py*`, never a private `_Py*`) and a short list of C
    library functions (memory and strings), nothing else. A C library
    function the binding needs joins the list with its reason, in the
    commit that first calls it.
  - `datamodel-calls-environment-and-python`: `src/datamodel/` calls of
    core only `ta_datamodel_environment_*`, `ta_image_*` (the chart's
    expressions, read at `chart_attach`), `ta_cbor_*` (`to_wire`,
    `from_wire`) and `ta_table_*`, and our own `ta_python_*`; never the
    host or the system (`datamodel.h`: "they must never call ta_system_*
    functions").
  - `one-timer-in-loop`: the loop's timer and wakes (`call_at`,
    `call_later`, `call_soon`, `sleep`) appear in `src/loop.c` only.
- **No mutable globals** (`no-mutable-globals`): no global and no static
  local the extension writes. The module is imported once per
  interpreter, and a host may be driven from any thread of the
  free-threaded build, so state lives in the module's state
  (`PyModule_GetState`) or on the `Host`. A constant is a `const` object
  (`static const char *const names[]`; `static const char *p` is a
  mutable pointer). CPython's tables, which its API takes by non-const
  pointer, are exempt by type: `PyMethodDef`, `PyMemberDef`,
  `PyGetSetDef`, `PyType_Slot`, `PyType_Spec`, `PyModuleDef`,
  `PyModuleDef_Slot`, `PyStructSequence_Desc`, `PyStructSequence_Field`.
- **One thread per host.** Record the creating thread and refuse calls
  from others (bindings.md section 5); the GIL is not a substitute.
- **The wheel is abi3 from 3.13** (`Py_LIMITED_API 0x030D0000`;
  `pyproject.toml`, `mise.toml`). A spike compiled `PyMem_RawMalloc`,
  `PyMem_RawFree`, `PyType_GetModuleByDef`, `PyType_GetModule`,
  `PyModule_GetState`, `PyType_FromModuleAndSpec`, `PyErr_SetInterruptEx`,
  `PyStructSequence_NewType`, `Py_CompileString`, `PyEval_EvalCode`,
  `PyDict_GetItemRef`, `PyList_GetItemRef`, `PyErr_GetRaisedException`,
  `PyErr_SetRaisedException`, `PyUnicode_AsUTF8AndSize`,
  `PyObject_GetAttrString`, `PyObject_CallMethod`, `PyErr_SetString`, the
  slots `Py_mod_exec`, `Py_mod_gil` (with `Py_MOD_GIL_NOT_USED`),
  `Py_tp_traverse`, `Py_tp_clear`, the flags `METH_METHOD | METH_FASTCALL
  | METH_KEYWORDS` and the typedefs `PyCMethod` and
  `PyCFunctionFastWithKeywords` with clang 22 against CPython 3.13.16's
  headers and `Py_LIMITED_API 0x030D0000`, with no error; at `0x030C0000`
  (3.12), `PyMem_Raw*`, `PyDict_GetItemRef`, `PyList_GetItemRef`,
  `PyType_GetModuleByDef` and `Py_mod_gil` are undeclared. Module state
  comes from `PyType_GetModuleByDef` (it searches the type's MRO, so a
  method called on a subclass finds the module) and `METH_METHOD`.
- **The free-threaded build is for tests only.** The limited API cannot
  be compiled for a free-threaded interpreter before 3.15 (`Python.h`
  refuses `Py_LIMITED_API` with `Py_GIL_DISABLED`: 3.13, line 51), so the
  test task builds the same sources again without `Py_LIMITED_API` for
  the free-threaded interpreter (`TA_PYTHON_FREE_THREADED` in
  `mise.toml`, installed by uv). The functions above are in the limited
  API from 3.13 and in the full API of 3.14t alike, so the sources need no
  compatibility macros. A free-threaded wheel waits for abi3t (3.15).

## Values

- **The value table** is `tinyactors-core/docs/protocol.md`, "Values",
  with Python's side in `docs/values.md`: `int` to 64 bits (exact),
  `float`, `str` (valid UTF-8: a lone surrogate is refused, never
  replaced), `bytes`, `list`, `dict` with `str` keys, `True`, `False`,
  `None`, the singleton `UNDEFINED`, and `Address` for tag 32 (the "not
  ECMAScript" vectors of `values.txt` hold it). Test `bool` before `int`.
- **`tinyactors.encode(value) -> bytes`** and **`tinyactors.decode(data)
  -> object`** expose the one conversion the API uses (`src/values.c`,
  streaming with `ta_cbor_writer` and `ta_cbor_reader`), each with its row
  in `docs/api-map.md`. What they cannot read or write is refused with an
  exception, never turned into a value. The adapter frames the driver's
  calls with them and imports nothing else; since the vectors then cross
  this codec both ways, the binding's own value tests (against
  `values.txt`'s `python` lines) catch a value mapped wrong both ways.
- **Nesting is limited to 64**, which stops cycles but not a value that
  shares subtrees; the README says charts are trusted code.

## Rules the suite cannot see, each with a test of its own

- **Dropping a payload's last reference can run Python code** (a
  finalizer, a weakref callback), and core calls `release` outside a run
  too (the ack, `ta_host_free`, posts, deliver), where it holds the run's
  rules. Defer the last drop to a list emptied after the outer call into
  core returns (bindings.md, section 8).
- **Handles are `ta_table` handles** with a generation: a stale one is
  refused, never a pointer; a reply whose id names no pending row is
  dropped.
- **A thin view read after its ack raises** `TA_ERROR_STALE`, and a
  record made for an `async def` processor answers after the ack.
- **Marks nest:** a conversion that runs Python code which calls the
  `Host` again leaves the outer call's arena memory intact, and an
  exception releases to the mark.
- **The session scope refuses** an assignment to an undeclared name or to
  a system variable (`error.execution`), and generator expressions and
  comprehensions in an expression see session variables (through the
  rewrite).
- **A script is a function body, checked at attach:** a `def`, a
  `return` or another refused construct in a script (inline or a `.py`
  file) refuses the chart with `UnsupportedError` at its line, a name it
  assigns that the chart does not declare is its own, and a `.mjs`
  declaration refuses a `"python"` chart (`tests/test_datamodel.py`,
  `tests/test_compile.py`, `tests/test_modules.py`).
- **A module call:** the function gets a `SessionView` that is stale
  after it returns, values cross by copy both ways, the host refuses
  every call meanwhile, an `async def` or a generator is refused at
  `Host(...)`, and a `<data>` id that is a module's name refuses the
  chart (`tests/test_modules.py`).
- **A `BaseException` that is not an `Exception`** (`KeyboardInterrupt`,
  `SystemExit`) still gives `error.execution` to the chart, and the
  binding raises the same object again after the run.
- **Handler closures make cycles:** fill the CPython slots
  `Py_tp_traverse` and `Py_tp_clear` with our functions.
- **One drain at a time and an ack before every run:** a test that a
  handler's typed method is answered in the next take, and that a view's
  fields read in a handler stay valid after later calls in the same batch.
- **Pending handlers are dropped at `ta_host_free`**, never called.
- **An `async def` I/O processor under `with`** raises `TypeError` naming
  it; **a processor that raises before answering** has its send failed
  (the sender gets `error.communication`) and the exception raised after
  the turn, for a plain function and an `async def` task alike.
- **`compile_charts` raises `CompileError` with every diagnostic**, a
  `ResolveError` at the line and column it names; `compiled.image` is `bytes` copied
  once, and its first read after `close()` raises `TA_ERROR_STALE`.
- **`TA_EFFECT_REQUEST` is answered in C with `TA_ERROR_INVALID`** (the
  parent's `error.execution`) until run-time fetching is built; no Python
  code runs.
- **Traces cross:** a `traceparent` passed to `send` or `spawn` is the
  trace of the step it starts, `send.traceparent` is the sending step's,
  `send.answer()` keeps it and `send.answer(..., traceparent=None)` does
  not.
- **The README says** that `"python"` charts are trusted code and the
  rewrite is not a sandbox, that a host for untrusted charts runs
  `"ecmascript"` alone (QuickJS and its limits, the `datamodels`
  options), and that Python values lie outside the host's allocator
  (bindings.md, section 8).

## What not to build

- No synchronous request, no raw `post`, no request facade, no reply
  object: typed methods take response handlers, or under asyncio return a
  future their reply settles.
- No re-reading `ta_host_effects` until stable, no consumed marks, no
  nested drain, no ack inside a handler.
- No eager conversion of an effect: a thin view, and a record only where
  a value must outlive the ack.
- No copy of a host output before the next call (it lives until the ack).
- No allocation of our own per call: the host's arena with a mark.
- No handle table, status table, arena or image rows of our own
  (`ta_table`, `ta_status_name`, `ta_growable_arena`,
  `ta_host_add_image` copies).
- No global configuration: handlers, logging and the clock are per host.
- No resolver on the `Host` and no Python callback for
  `TA_EFFECT_REQUEST` now: the compile call's resolver lives only at
  compile time, and a REQUEST is answered in C with `TA_ERROR_INVALID`
  until run-time fetching is built (root `ROADMAP.md`, "Decided
  later").
- No subscription; no handler of `DONE` or `ERROR` per chart (core
  gives no chart on them).
- No defaults, limits, methods, events or messages of our own; nothing C
  does done again in Python (bindings.md section 2).
- No chart builder yet ("Layers"); no table of actors (an `Actor` is
  made where the API returns one).
- No serialization on the hot path, no struct layout read from Python.

## Tasks

`mise.toml` pins python (3.13, and the free-threaded interpreter the tests
build for) and uv; the C toolchain is the root's.

- `mise run build`: core's amalgamation into `build/core`
  (`mise run //tinyactors-core:amalgamate -- --out build/core`), the only
  core task this project's tasks run, never core's build; the extension
  compiles against it with `Toolchain::Target` (root
  `mise/lib/toolchain.rb`; never a compiler from `PATH`, never `$CC`).
  The build also compiles one source file of core's,
  `tools/layout/layout.c`, against the same amalgamation into
  `build/ta-layout` (`Target#program`, with the core objects the
  extension links but quickjs): the region `ta_system_layout` carves for
  an image and a config, which the memory example's test checks its core
  columns with.
- `mise run lint`: the rules' tests, the rules over `src/`, the adapters'
  lint (`mise run //tinyactors-test:lint -- conform`: the adapter imports
  only `tinyactors` and the standard library), `docs/api-map.md` against
  core (`mise/lib/api_map.rb`), and the root's checks on this project's
  files: the build scripts' portability and acronyms (`.py` files
  included).
- `mise run conform [-- runner options]`: the suite against
  `python -m conform`, with `--kind binding`, on the native datamodel and
  on quickjs (both must pass); `-- --milestone <M>` runs one of the
  suite's sets (`tinyactors-test/suites/milestones.txt`).
- `mise run test`: lint, build, both interpreters (`tests/`, then each
  example's `test_*.py` from its own directory), and the suite's set
  named by `MILESTONE` in `mise/cpython.rb` once the adapter exists. Its
  `#MISE sources` list this project's files, core's and the suite's. An
  exhaustive test goes behind `--full` (root `AGENTS.md`).
- `mise run wheel [target...]`: one abi3 wheel per native release target
  (`mise/wheel.rb`; root `docs/adr/0001`, decisions 21 to 24), built with
  the root's zig against the target's own CPython 3.13 headers, checked
  by its symbols (exports `PyInit_tinyactors` only, loads no library,
  leaves undefined only the C API and `Wheel::LIBC`), zipped
  reproducibly into `build/wheels/`; this machine's is installed into
  fresh 3.13 and 3.14 environments and smoke-tested (`tools/smoke.py`).
- `mise run release -- <version> [--publish] | --dev [--publish]`: the
  checks (a clean tree, the version, the changelog, PyPI, the test task),
  the version committed and tagged `tinyactors-cpython/v<version>`, every
  wheel, the smoke tests here (with `tests/` against the installed
  wheel) and in glibc and musl containers of each Linux architecture,
  `SHA256SUMS`; with `--publish`, `uv publish` with fnox's `PYPI_TOKEN`,
  then the push and the GitHub release; a publish that stopped after its
  upload began keeps its commit, tag and files, and `--resume` uploads
  exactly those (PyPI refuses new bytes under a name it has) and pushes.
  The smoke tests load the extension with `LD_BIND_NOW=1`. A new C
  library function the extension calls fails the build until
  `Wheel::LIBC` lists it.

Put the built extension on the adapter's import path in the conform task
(`PYTHONPATH`), never in the adapter: its lint refuses `sys.path`.

## Commits and the changelog

Commit subjects are the changelog's input (root `AGENTS.md`, "Releases
and changelogs"): scope `cpython` (`feat(cpython): ...`), `!` for a
breaking change with a body that says what a caller does.

## Code search, static checks and design claims

- **ast-grep for code search and rewrites** (`ast-grep run -p ... -r
  ...`), `rg` only for plain text. Invoke `ast-grep`, never `sg`. A new
  static check is an ast-grep rule in `tools/lint/rules/` with its test in
  `tools/lint/tests/`.
- **Design claims are checked** with the reasoned-analysis skill: a
  scenario in this design, evidence (`path:line`, a primary source or a
  spike) or the word unverified, and a refutation by a fresh agent before
  a finding changes the design, the guide or a request to core.

## Gaps in core

This project never patches `tinyactors-core` or the suite
(`tinyactors-test`), and works around nothing in them. A gap is a request
to core in [ROADMAP.md](ROADMAP.md): what is missing, why, and which
suite case or test shows it. The binding waits for the change.

## Layout

The Node binding has the same files on purpose, and the two are compared
file by file.

```
README.md, CHANGELOG.md, mise.toml, pyproject.toml, sgconfig.yml
ROADMAP.md           the work in progress: plan, progress, how it runs, requests to core
docs/api-map.md      each API item → ta_* function, method or effect (checked)
docs/values.md       the Python side of the value table
docs/guide/          guides the README links: missing-actors.md (a send to an actor that is not there)
src/                 extension.h, docs.h (every public docstring: when and how to use an item,
                     where it fits; tests/test_docs.py checks each item has one),
                     module.c, host.c (Host, inputs, the arena's marks),
                     loop.c (drain, turn, both drivers), effects.c (dispatch, thin views,
                     records), methods.c (typed methods, the pending table), values.c,
                     compile.c (compile_charts, compile_system, Compiled, the resolver, ResolveError),
                     datamodel/{datamodel.h, datamodel.c, rows.c, expressions.c,
                     support.py (the rewrite, the exceptions, Actor, the stores, Host's
                     config; embedded, not shipped)}
mcp/                 tinyactors_mcp, opt-in: an MCP server over the module and the MCP SDK (its own
                     pyproject.toml, uv.lock, README and tests; tests/fixture.py for the MCP suite)
conform/             the suite's adapter, python -m conform; not in the wheel
tests/               what the suite cannot see: threads, GC, asyncio, refusals, stale views
examples/            applications over the package, each with a README and test_*.py (mise run test);
                     chat/: workspaces, rooms and connections, their logic in host modules
                     (*_rules.py), a processor per external system, a store, and the three
                     ways of a send to an actor that is not there;
                     chat-tutorial/: the chat in five steps, workspace.py a host module;
                     memory/: what an actor, a message, a delayed send and a hibernated actor cost,
                     part by part
tools/lint/          rules/, tests/, utils/ (ast-grep)
mise/cpython.rb      what the tasks share
mise/wheel.rb        the wheel: the release build per target, its checks, the zip, the smoke tests
mise/tasks/          build, test, conform, lint, wheel, release
build/               core's amalgamation, the extension and ta-layout (not in git)
```
