# Current: M3 — Inspection and agents

**Objective:** see what the application, the renderer and the stage are doing, in the view as in usdview and as structured data, and let an agent inspect and operate a real scene by the same commands as a person.

M3 authors only to the session layer and saves nothing, as before. Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

1. **Renderer controls.** Choose the AOV to view and name it in the [heads-up display](../architecture/stage-session.md#implemented-heads-up-display) unless it is color, edit the renderer's settings, and pause and stop it.
2. **Snapshots.** Read the session, the stage, the presentation and the diagnostics as [structured observations](../architecture/inspection.md), in pages where they are large, with the revision and frame that they describe.
3. **Command trace.** Record commands with their source and results, and [repeat them](../architecture/automation.md#command-trace) on a known stage.
4. **Agent adapter.** Add [permissions and approval](../architecture/automation.md#permissions), let an agent work in process, then make the [decision on the transport](backlog.md#open-decisions) and implement it.
5. **Hydra scene debugger and debug flags,** as in usdview.

The known defect with [Storm's empty viewport](../reports/2026-12-27-storm-blank-viewport.md) is still open, and makes the Storm test fail now and then. It has no place in this order yet.

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M3 works, and links its test.
- People and agents perform the same operations on real scenes, by the same commands and with the same validation.
- An agent can do only what its permissions allow, and its requests, refusals and results are in the trace.
- Observing adds no readback and no wait to ordinary frames, which a test confirms by counters.
- The [open decisions](backlog.md#open-decisions) needed by M3 are made and recorded in their owning pages.
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).
