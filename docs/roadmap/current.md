# Current: M4 — Ecosystem and distribution

**Objective:** use KumiUSD with other renderers and file formats than those it was built with, starting with Gaussian splats, and give it to others as a package whose supported configurations are stated.

M4 authors only to the session layer and saves nothing, as before. Later work is in the [backlog](backlog.md). Milestones have no version numbers or dates yet.

M3, inspection and agents, is finished. Its exit criteria were checked on 2026-12-28 and are met, with the exceptions that the [parity](../requirements/usdview-parity.md) page names.

## Order of work

1. **Renderer switching.** Choose the renderer in the open window, as in usdview, among those that OpenUSD finds. Until now only the command line chooses it, past the [commands](../architecture/commands.md#implemented-commands), so the [command trace](../architecture/automation.md#implemented-command-trace) does not have it either.
2. **Gaussian splats.** Open splat files through [`usd-3dgs-plugins`](https://github.com/animu-sphere/usd-3dgs-plugins) and show them with Merlin, after the [checks for every plugin](../integrations/openusd-plugins.md#before-claiming-support). Find out what Storm does with them. This is the first compiled file format plugin in KumiUSD, so it also tests the [ABI](../reference/dependencies.md#decision-openusd-2608-and-its-abi).
3. **Role of OpenStrata.** Make the [open decision](backlog.md#open-decisions), before a package depends on it.
4. **Package.** Build one that runs on a computer without the development tools, by steps that can be repeated, and check the [licenses](../reference/dependencies.md#licensing) of all that it contains.

Two defects are still open: [Storm's empty viewport](../reports/2026-12-27-storm-blank-viewport.md), which makes the Storm test fail now and then, and [wrong lighting with Storm](../reports/2026-12-28-storm-wrong-lighting.md), which does the same to the test with the published scenes. Neither has a place in this order yet.

## Exit criteria

- Every [parity](../requirements/usdview-parity.md) row marked M4 works, and links its test.
- The [support matrix](../reference/support-matrix.md) states each supported configuration of renderers and plugins, with a test or a recorded run, and what happens when a plugin is missing or does not fit.
- A package can be built again from a clean checkout by documented steps, and was started on a computer or account without the development tools.
- The [open decisions](backlog.md#open-decisions) needed by M4 are made and recorded in their owning pages.
- Gaps found in Kumihimo, Merlin and the plugins are [reported upstream](../../CONTRIBUTING.md#problems-that-belong-upstream).
