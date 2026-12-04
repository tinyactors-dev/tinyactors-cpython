# tinyactors-cpython 0.5.0

### Summary

This release splits charts into two kinds, and it breaks hosts that run "python" charts (6bc6773, 96b6f45). A portable chart declares `datamodel="ecmascript"` and runs on QuickJS: sandboxed, with limits, and with `.mjs` modules the compiler stores in the image. A "python" chart is trusted code whose logic lives in the host's `modules`: plain functions the chart calls as `pricing.total(order)`, each given a view of the session as its first argument. A host registers the datamodels it needs with `datamodels=`; without it, QuickJS alone. A "python" `<script>` is now a function body, `def` is refused, and a script the rewrite refuses refuses its chart when the image is added.

QuickJS got cheaper: its sessions share one context, and a script that declares a name no longer costs a context per actor. Its default fuel stops a runaway evaluation after about 10^8 operations instead of holding the thread for minutes (a180547).

Services no longer pin an actor: a migration moves an actor whose service is running, and the service goes on (ff43f15); an actor hibernates with its services running. `read_snapshot` reads a snapshot without a host, `tinyactors_mcp` is an MCP server in Python, with the tool catalog public as `mcp_tools()`, and `host.now()` reads the host's clock in seconds. `snapshot()` now records the time of its call, as Node's does. A chart that cannot attach is refused with core's text saying why (317a5b9). The host also reports QuickJS's heap, in bytes and blocks (2cfb602).

### Upgrading

The upgrader in the tinyactors repository, run as mise run upgrade -- PATH (tools/upgrade/README.md), adds `datamodels=` to each `Host(...)` and `Host.restore(...)` and reports each chart that needs a hand.

- `Host(...)` registers only the datamodels its `datamodels` keyword names; without it, `{"ecmascript": {}}` alone, where it registered "python" and QuickJS before (6bc6773). A host that runs "python" charts: `Host(charts, system=..., datamodels={"python": {}})`; both kinds: `datamodels={"python": {}, "ecmascript": {}}`. QuickJS's limits go in its entry: `{"ecmascript": {"max_ops": N, "memory_limit": B, "stack_limit": B, "realm": "isolated"}}`. `Host.restore` takes the `datamodels=` of the host that took the snapshot, in the same order. A chart whose datamodel the host does not register is refused when its image is added.
- A "python" `<script>` is a function body (96b6f45): a script's top-level `def` becomes a function of a module given with `Host(..., modules={"name": module})`, its first parameter the session, and the chart calls `name.f(x)`; a `<script src="x.py">` of defs becomes such a module and the chart drops the `<script src>`; a name a script assigns and other code reads is declared with `<data>`. A `.py` file's errors raise `UnsupportedError` when the image is added, no longer a compile error at compile time. A "python" chart that declares a `.mjs` module is refused.
- QuickJS's default `max_ops` stops one evaluation after about 10^8 operations, with error.execution and reason "fuel" (a180547); raise it in the ecmascript entry if a chart needs more.
- Migrations move actors with running services (ff43f15): nothing to change in an application. The conformance driver's datamodels are "quickjs" and "python"; "native" is refused (8a8495d). Adding an image now raises core's text about a chart that cannot attach (317a5b9).
- Stored data: every hibernation blob and snapshot of 0.4.0 is refused, on the "python" datamodel too: blobs are format 5 and the region's layout changed (52f7f6b). So are QuickJS blobs and snapshot state of earlier releases are refused, and so are blobs and snapshots of "python" sessions whose scripts assigned undeclared names (`InvalidError`, naming the variable): wake or restore them with the binding that wrote them, or start the actors again. Snapshots of 0.4.0's region layout are refused too (ff43f15). Images still work, version 1 included.

### Breaking changes

- a "python" script is a function body; def is refused; .py is checked at attach (96b6f45)
- the driver's datamodels are quickjs and the runtime's (8a8495d)
- Host(..., datamodels=) registers the datamodels, with QuickJS's limits (6bc6773)
- ta_host_add_image says why a chart cannot attach (317a5b9)
- a migration carries an actor's services along, each under an id of its own (ff43f15)
- quickjs stops a busy evaluation after 10,000 checks, not 1,000,000 (a180547)

### Changes

**Added**

- the "python" datamodel refuses a .mjs declaration (b11c8cc)
- host modules, the logic "python" charts call (0ea1574)
- host.now(), the host's clock in seconds (8f59784)
- tinyactors.mcp_tools(), the MCP tool catalog, is public (66a8e00)
- tinyactors_mcp, the MCP server in Python, and an MCP suite every server passes (932a3dc)
- read_snapshot's stats carry wall_ns; its spans are on the wall clock (cf81d53)
- read_snapshot, a snapshot read with core's readers (5dd9c19)
- an actor hibernates with its services running (52f7f6b)
- the memory example accounts each part (2cfb602)

**Fixed**

- allow strspn and strcspn in the packages' symbol checks (fc13558)
- snapshot() holds the time of its call, as Node's does (e91573e)
- Snapshot.traces through ta_host_trace_history, its spans named as the Inspector names them (cdf5e2c)
- a bare MemoryError names the memory row's failure; the order example runs on 3.13 (40a579f)
- the memory examples' hibernated row holds hibernated actors only (120604b)
- the memory example counts the process's own pages, not mapped files (f34a063)

**Changed**

- read_snapshot over core's snapshot reader, with request(method, params) (3b0f41c)

<details>
<summary>Internal (20)</summary>

- run the --full gates at 200,000 actors (70fcfa4)
- scenarios for portable modules (a088837)
- the W3C suite runs on QuickJS only (cc1abea)
- two kinds of chart, logic in host modules (8a4754e)
- the portable-modules fixture runs on the binding (e07a2f1)
- compare a snapshot's time in whole milliseconds (a4a538f)
- memory tables from the accounted examples, 2026-11-25 (8879af6)
- the chat example builds payloads with <param>; a spawn reserves its name (74b9f23)
- the snapshot tables from runs alone, 2026-11-20 (088e99f)
- the scale tables from a run alone at 2,000,000 and 4,000,000, and the runs' files (becba96)
- the Performance section's 2,000,000-actor tables from runs alone, 2026-11-20 (7d09fc6)
- the README's memory numbers come from the memory program's run to 4,000,000 (73a8bd6)
- the memory sweep's data: quickjs, at its 1 GiB heap (7be6686)
- the memory programs keep a started row when the event after it fails (73b0507)
- the memory sweep's data: the python datamodel, 10,000 to 4,000,000 (9df1144)
- the memory programs record a failed row, and Node's takes a quickjs heap limit (6c0eff4)
- the memory programs measure a hibernated actor and sweep populations (a8708e6)
- examples/memory measures an actor, a message and a delayed send (ee8602f)
- a chat tutorial in five steps (701fd42)
- the READMEs no longer say no release of this API is out (4138b7a)

</details>
