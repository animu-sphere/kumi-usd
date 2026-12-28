# Current: M2 — Performance and parity

**Objective:** inspect a real scene as in usdview: move through its time, see how it is composed, switch its variants and pick in the view, at a cost that is measured against usdview.

M2 authors only to the session layer and saves nothing. Later milestones are in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

## Order of work

The [timeline](../architecture/stage-session.md#implemented-timeline) is done, and a change on the stage makes the session [read again only what it can affect](../architecture/stage-session.md#implemented-following-stage-changes). [Loading](../architecture/stage-session.md#implemented-loading), [variants](../architecture/stage-session.md#implemented-variants) and the [inspector](../architecture/stage-session.md#implemented-inspector) with values, metadata, layer stack and composition are done too, and so are [picking](../architecture/stage-session.md#implemented-picking), [how the view shows the stage](../architecture/stage-session.md#implemented-display) and the [comparison with usdview on real scenes](../performance/baselines.md#2026-12-28-usdview-and-kumiusd-with-real-scenes). The last open decision was [how to verify the scene](../architecture/inspection.md#decision-the-scene-is-verified-apart-from-ui-replay).

Nothing remains. The exit criteria below were checked on 2026-12-28 and are met, with the exceptions that the [parity](../requirements/usdview-parity.md) page names. The known defect with [Storm's empty viewport](../reports/2026-12-27-storm-blank-viewport.md) is still open. [M3](backlog.md) moves here when work on it starts.

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M2 works, and links its test.
- The usdview comparison is published in the [baselines](../performance/baselines.md) with real scenes, including where KumiUSD is slower.
- The [open decisions](backlog.md#open-decisions) needed by M2 are made and recorded in their owning pages.
- Commands and projections are tested without a window, GPU or Kumihimo, and no panel changes application state directly.
- Kumihimo gaps found on the way are [reported upstream](../requirements/kumihimo-desktop.md#reporting-upstream).
