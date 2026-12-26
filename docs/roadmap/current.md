# Current: M1 — Viewer foundation

**Objective:** open a stage, find a prim, read its properties and look at it from any side, with every action going through commands that tests share.

M1 is read-only: nothing in it authors to a layer. Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The [stage session](../architecture/stage-session.md#implemented-one-session), its [commands](../architecture/commands.md#implemented-commands) and the [prim tree](../architecture/stage-session.md#implemented-prim-tree) are done. What remains builds on them, in this order:

1. **Inspector.** List the attributes and relationships of the selected prim, with values at the current time. Summarize large arrays instead of formatting them.
2. **Camera.** Move the camera into the session: orbit, pan and zoom, frame the selection, and reset the view. The window must pass on the other mouse buttons, and the viewport must share input with the UI.
3. **Open and reopen.** Open another stage from a file dialog, and reopen the current one from disk, while the window stays open. This replaces the renderer's stage. OpenUSD reuses layers that are still loaded, so reopening must reload them.
4. **The whole workflow.** One scenario test that opens, searches, selects, inspects and frames, and the first statuses in the [parity table](../requirements/usdview-parity.md).

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M1 works, and links its test.
- The projections, the camera and every command are tested without a window, GPU or Kumihimo.
- People's actions in the UI and the tests submit the same commands. No panel changes application state directly.
- The tree and the inspector are tried on a stage with many prims, and what was measured is recorded in the [baselines](../performance/baselines.md).
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).
