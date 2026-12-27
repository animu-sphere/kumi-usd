# usdview parity

This page tracks which usdview workflows KumiUSD supports. Parity means that a person can achieve the same result, not that the UI looks the same. Full parity is a [non-goal](../product/non-goals.md) for the first release.

The inventory comes from the usdview source in OpenUSD 26.05, and was rechecked against the changes up to the pinned 26.08, which add or remove no workflow listed here. Milestones are defined in the [roadmap](../roadmap/backlog.md); *Unscheduled* means the workflow is known but not selected.

**Status:** the rows have no status yet. Rendering a stage with Storm [works](../reference/support-matrix.md#window-with-a-usd-scene), and so do [opening and reopening](../reference/support-matrix.md#opening-and-reopening), the [prim tree](../reference/support-matrix.md#prim-tree), the [properties](../reference/support-matrix.md#properties) of the selected prim and the [free camera](../reference/support-matrix.md#camera). The [current milestone](../roadmap/current.md) adds a status column with links to the scenario tests.

| Area | usdview workflow | Milestone |
| --- | --- | --- |
| Stage | Open from the command line or a file dialog; reopen | M1 |
| Stage | Reload all layers | M2 |
| Stage | Load and unload payloads; open with payloads unloaded; population mask | M2 |
| Stage | Save overrides; save flattened | Unscheduled |
| Prim tree | Browse, expand and collapse, select, search | M1 |
| Prim tree | Show or hide inactive, prototype, undefined and abstract prims | M2 |
| Prim tree | Activate and deactivate; visibility overrides in the session | Unscheduled |
| Properties | List attributes and relationships with values at the current time | M1 |
| Properties | Metadata, layer stack and composition of the selection | M2 |
| Properties | Large array and spline values | M2 |
| Variants | See and switch variant selections | M2 |
| Viewport | Free camera; frame the selection; reset view | M1 |
| Viewport | View through a scene camera | M2 |
| Viewport | Camera masks and reticles | Unscheduled |
| Viewport | Picking by prim, model, instance and prototype; selection highlight; rollover info | M2 |
| Viewport | Shading modes, complexity, purposes, lights, bounding boxes, background | M2 |
| Viewport | Color correction, including OpenColorIO | Unscheduled |
| Viewport | Save or copy the viewer image | M2 |
| Timeline | Step, play and scrub; frame range | M2 |
| Rendering | Render through a standard renderer | M1 |
| Rendering | Switch renderer; view AOVs; edit renderer settings; pause and stop | M4 for switching, M3 for the rest |
| Diagnostics | HUD, GPU statistics, Hydra scene debugger, debug flags | M3 |
| Diagnostics | USD validation | Unscheduled |
| Extension | Python interpreter and usdview Python plugins | Unscheduled |
| Application | Saved preferences and layout | Unscheduled |

## Rules

- Compare against the pinned OpenUSD version, and record where a behavior deliberately differs.
- Python plugins written for usdview depend on its Python and Qt objects. Running them unchanged is not planned.
