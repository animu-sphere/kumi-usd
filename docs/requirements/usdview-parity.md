# usdview parity

This page tracks which usdview workflows KumiUSD supports. Parity means that a person can achieve the same result, not that the UI looks the same. Full parity is a [non-goal](../product/non-goals.md) for the first release.

The inventory comes from the usdview source in OpenUSD 26.05, and was rechecked against the changes up to the pinned 26.08, which add or remove no workflow listed here. On 2026-12-28 it was compared once more with every menu item of usdview 26.08, which added the rows that had been missed. Milestones are defined in [current work](../roadmap/current.md) and the [backlog](../roadmap/backlog.md); *Unscheduled* means the workflow is known but not selected.

**Status:** a row *works* when the linked tests exercise it. An empty status means not implemented. The [support matrix](../reference/support-matrix.md) says in which configuration, and what was not exercised.

The tests `workbench` and `ui` need no window or GPU. The native tests operate the window, with Storm and with Merlin. Their function `check_workflow` goes through a whole workflow by input alone: it opens a stage from the menu, searches, selects a match, reads its properties, frames it and resets the view.

| Area | usdview workflow | Milestone | Status |
| --- | --- | --- | --- |
| Stage | Open from the command line or a file dialog; reopen | M1 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [native](../../tests/native/stage.cpp) |
| Stage | Reload all layers | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [native](../../tests/native/stage.cpp) |
| Stage | Load and unload payloads; open with payloads unloaded; population mask | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [native](../../tests/native/stage.cpp) |
| Stage | Save overrides; save flattened | Unscheduled | |
| Prim tree | Browse, expand and collapse, select, search | M1 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/panels.cpp) |
| Prim tree | Show or hide inactive, prototype, undefined and abstract prims | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/window.cpp) |
| Prim tree | See visibility, guides and draw mode in columns; change visibility and guides there; remove session visibility | M4 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/stage.cpp) |
| Prim tree | Scroll sideways when the names need more room than the pane has | M4 | Works: [`ui`](../../tests/ui/ui_test.cpp) |
| Prim tree | Resize the columns | M4 | Works: [`ui`](../../tests/ui/ui_test.cpp) |
| Prim tree | Make Visible, Make Invisible and Vis Only; reset all session visibility | M4 | Works, [by the visibility at the current time](../architecture/stage-session.md#implemented-edits): [`workbench`](../../tests/workbench/workbench_test.cpp), [native](../../tests/native/stage.cpp) |
| Prim tree | Activate and deactivate | M4 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [native](../../tests/native/stage.cpp) |
| Prim tree | Change the draw mode | M4 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/stage.cpp) |
| Prim tree | Expand to a level, expand or collapse all | M4 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [native](../../tests/native/window.cpp) |
| Prim tree | Show display names | M4 | Works, [without the tooltip](../architecture/stage-session.md#implemented-prim-tree): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/window.cpp) |
| Prim tree | Select the stage root, the enclosing model, or a bound material or its binding | Unscheduled | |
| Properties | List attributes and relationships with values at the current time | M1 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/panels.cpp) |
| Properties | Metadata, layer stack and composition of the selection | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/panels.cpp) |
| Properties | Large array and spline values | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp) |
| Variants | See and switch variant selections | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/stage.cpp) |
| Viewport | Free camera; frame the selection; reset view | M1 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/camera.cpp) |
| Viewport | View through a scene camera | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/display.cpp) |
| Viewport | Adjust the free camera: field of view, near and far clipping planes; compute the planes or not | M4 | Works, with [other planes at first](../architecture/stage-session.md#implemented-camera): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/camera.cpp) |
| Viewport | Lock the free camera's aspect ratio; camera masks, outline and reticles | M4 | Works, but [not in saved images](../architecture/stage-session.md#implemented-camera): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/camera.cpp) |
| Viewport | Colors of the camera mask and the reticles; saved images with these | Unscheduled | |
| Viewport | Return to the view before framing (Toggle Framed View) | M4 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/window.cpp) |
| Viewport | Show camera guides (oracles) | Unscheduled | |
| Viewport | Picking by prim, model, instance and prototype; selection highlight; rollover info | M2 | Works, except that [all instances of a point instancer are highlighted](../architecture/gpu-presentation.md#decision-picking-reads-the-gpu-on-demand), as in usdview: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/picking.cpp) |
| Viewport | Shading modes, complexity, purposes, lights, bounding boxes, background | M2 | Works, except for the mode Hidden Surface Wireframe, and with bounding boxes [only in Storm](../architecture/stage-session.md#implemented-display): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/display.cpp) |
| Viewport | Hidden Surface Wireframe; scene materials on and off; backface culling; colors of the highlight and the default material | Unscheduled | |
| Viewport | Color correction, including OpenColorIO | Unscheduled | |
| Viewport | Save or copy the viewer image | M2 | Works: [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/display.cpp) |
| Timeline | Change the step size; held or linear interpolation of the stage | Unscheduled | |
| Timeline | Step, play and scrub; frame range | M2 | Works: [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/panels.cpp) |
| Rendering | Render through a standard renderer | M1 | Works: [native](../../tests/native/smoke.cpp) |
| Rendering | View AOVs; edit renderer settings; pause and stop | M3 | Works, with [limits of the renderers](../architecture/stage-session.md#implemented-renderer-controls): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/renderer.cpp) |
| Rendering | Switch renderer | M4 | [Works](../architecture/stage-session.md#implemented-renderer-controls): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/renderer.cpp) |
| Rendering | View an AOV by a name that is typed; run a renderer's own commands | Unscheduled | |
| Diagnostics | HUD, GPU statistics | M3 | Works, except that [no renderer here reports the primitives drawn](../architecture/gpu-presentation.md#what-the-heads-up-display-measures): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/window.cpp) |
| Diagnostics | Hydra scene debugger, debug flags | M3 | Works, [without the log of notices](../architecture/stage-session.md#implemented-hydra-scene-debugger-and-debug-flags): [`workbench`](../../tests/workbench/workbench_test.cpp), [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/window.cpp) |
| Diagnostics | USD validation | Unscheduled | |
| Extension | Python interpreter and usdview Python plugins | Unscheduled | |
| Application | Show only the viewport (Toggle Viewer Mode) | M4 | Works: [`ui`](../../tests/ui/ui_test.cpp), [native](../../tests/native/window.cpp) |
| Application | Saved preferences and layout | Unscheduled | |

## Rules

- Compare against the pinned OpenUSD version, and record where a behavior deliberately differs.
- Python plugins written for usdview depend on its Python and Qt objects. Running them unchanged is not planned.
