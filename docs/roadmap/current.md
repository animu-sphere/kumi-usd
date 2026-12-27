# Current: M2 — Performance and parity

**Objective:** inspect a real scene as in usdview: move through its time, see how it is composed, switch its variants and pick in the view, at a cost that is measured against usdview.

M2 authors only to the session layer and saves nothing. Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The [timeline](../architecture/stage-session.md#implemented-timeline) is done. What remains, in this order:

1. **Cost of a stage change.** Everything below changes the stage, and [every change reads all rows and the bounds again](../performance/baselines.md#2026-12-27-prim-tree-and-properties). Find what a notice allows to keep, and measure it on the same stages.
2. **Loading.** Reload all layers, load and unload payloads, open with payloads unloaded, and open with a population mask.
3. **Variants.** Show the variant sets of the selected prim and switch them. This is the first command that edits, so it settles where edits go and what the edit kind needs.
4. **Composition.** Show the metadata, layer stack and composition of the selection, and large array and spline values. Show or hide inactive, prototype, undefined and abstract prims in the tree.
5. **Picking.** Pick prims, models, instances and prototypes in the view, highlight the selection, and show what is under the pointer. Decide [how picking reads the GPU](backlog.md#open-decisions) first, with its latency measured.
6. **View.** Look through a scene camera, choose the shading mode, complexity, purposes, lights, bounding boxes and background, and save or copy the image.
7. **Real scenes.** Choose public production-like scenes for the [workloads](../performance/workloads.md), repeat the usdview comparison on them, and publish the results.

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M2 works, and links its test.
- The usdview comparison is published in the [baselines](../performance/baselines.md) with real scenes, including where KumiUSD is slower.
- The [open decisions](backlog.md#open-decisions) needed by M2 are made and recorded in their owning pages.
- Commands and projections are tested without a window, GPU or Kumihimo, and no panel changes application state directly.
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).
