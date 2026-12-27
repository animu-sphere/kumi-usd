# Current: M1 — Viewer foundation

**Objective:** open a stage, find a prim, read its properties and look at it from any side, with every action going through commands that tests share.

M1 is read-only: nothing in it authors to a layer. Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The [stage session](../architecture/stage-session.md#implemented-one-session), its [commands](../architecture/commands.md#implemented-commands), the [prim tree](../architecture/stage-session.md#implemented-prim-tree), the [inspector](../architecture/stage-session.md#implemented-properties), the [camera](../architecture/stage-session.md#implemented-camera), and [opening and reopening](../architecture/stage-session.md#implemented-opening-and-reopening) are done. What remains builds on them:

1. **The whole workflow.** One scenario test that opens, searches, selects, inspects and frames, and the first statuses in the [parity table](../requirements/usdview-parity.md).

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M1 works, and links its test.
- The projections, the camera and every command are tested without a window, GPU or Kumihimo.
- People's actions in the UI and the tests submit the same commands. No panel changes application state directly.
- The tree and the inspector are tried on a stage with many prims, and what was measured is recorded in the [baselines](../performance/baselines.md).
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).
