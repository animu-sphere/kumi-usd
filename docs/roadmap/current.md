# Current: M4 — Ecosystem and distribution

**Objective:** use KumiUSD with other renderers and file formats than those it was built with, and give it to others as a package whose supported configurations are stated.

M4 authors only to the session layer and saves nothing, as before. Later work is in the [backlog](backlog.md). Milestones have no version numbers or dates. The first release is to be 0.1.0.

M3, inspection and agents, is finished. Its exit criteria were checked on 2026-12-28 and are met, with the exceptions that the [parity](../requirements/usdview-parity.md) page names.

## Order of work

1. **Package.** Build one, [not as a Formation](../architecture/overview.md#decision-the-role-of-openstrata), that runs on a computer without the development tools. It [can be built](../guides/build.md#package) and its [licenses](../reference/dependencies.md#licensing) are checked. It [was reported to work](../reference/support-matrix.md#package) in one trial, whose environment has still to be recorded. It has still to be published: the [release workflow](../guides/release.md) exists, but no release was made.

Beside these, workflows of usdview that are still missing are added one at a time. The [parity](../requirements/usdview-parity.md) page lists them.

Two defects are still open: [Storm's empty viewport](../reports/2026-12-27-storm-blank-viewport.md), which makes the Storm test fail now and then, and [wrong lighting with Storm](../reports/2026-12-28-storm-wrong-lighting.md), which does the same to the test with the published scenes. Neither has a place in this order yet.

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M4 works, and links its test.
- The [support matrix](../reference/support-matrix.md) states each supported configuration of renderers and plugins, with a test or a recorded run, and what happens when a plugin is missing or does not fit.
- A package can be built again from a clean checkout by documented steps, and was started on a computer or account without the development tools.
- The [open decisions](backlog.md#open-decisions) needed by M4 are made and recorded in their owning pages.
- Gaps found in Kumihimo, Merlin and the plugins are [reported upstream](../../CONTRIBUTING.md#problems-that-belong-upstream).
