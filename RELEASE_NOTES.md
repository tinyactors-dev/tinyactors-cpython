# tinyactors-cpython 0.5.1

### Summary

This release adds QuickJS heap-limit configuration to the Python memory example and refreshes the published memory tables from `ta-bench`.

The memory example gains `--quickjs-memory-limit` so 1M- and 2M-actor QuickJS measurements can raise the heap above its 1 GiB default, matching the Node example (`86eb194`). The tables in `README.md` and `examples/memory/README.md` now carry the 2026-12-04 `ta-bench` sweeps across 10,000 to 2,000,000 actors on CPython 3.13.18 for both datamodels, including the 6 GiB QuickJS run at 1M and 2M actors (1687 B per actor after an event) (`3d3d205`, `6c5f2a3`, `d7edf86`).

### Changes

**Added**

- the memory example's --quickjs-memory-limit, as Node's (86eb194)

<details>
<summary>Internal (3)</summary>

- quickjs's rows at 1M and 2M actors with its heap at 6 GiB (d7edf86)
- memory numbers from ta-bench, 2026-12-04 (6c5f2a3)
- the memory sweep on ta-bench, 10,000 to 2,000,000 actors (3d3d205)

</details>
