# Documentation

New here? Read the [vision](product/vision.md), then the [architecture overview](architecture/overview.md), then [current work](roadmap/current.md).

## Canonical owners

Each fact has one owning page. Other pages link to it.

| Owner | Owns | Does not own |
| --- | --- | --- |
| [README](../README.md) | Product entry point, with a short summary of what works, how to start and the measured difference | Full capability lists, measurements, plans |
| [Third-party notices](../THIRD_PARTY_NOTICES.md) | Credits and licenses of third-party material in the repository | Dependencies that the build fetches |
| [Images](images/README.md) | How each image was made | |
| [AGENTS](../AGENTS.md) | Rules for coding agents | Technical contracts |
| [CONTRIBUTING](../CONTRIBUTING.md) | How to contribute and what review expects | Architecture |
| [Code of conduct](../CODE_OF_CONDUCT.md) | How people treat each other here, and how to report a problem with that | |
| [Security policy](../SECURITY.md) | How to report a vulnerability, and what counts as one | |
| [`VERSION`](../VERSION) | The version of KumiUSD, which `openstrata.toml` repeats | |
| [Product](product/vision.md) | Purpose, priorities, principles, non-goals | Implementation status |
| [Architecture](architecture/overview.md) | Responsibilities, boundaries, contracts | Task lists, measurements |
| [Requirements](requirements/usdview-parity.md) | What users and KumiUSD need, and why | How it is implemented |
| [Performance](performance/methodology.md) | How to measure, workloads, results | Design of the measured paths |
| [Reference](reference/support-matrix.md) | Support status, dependency versions, licensing | Future plans |
| [Guides](guides/build.md) | How to build, run, test, release and connect an agent | Version pins |
| [Integrations](integrations/openusd-plugins.md) | How plugins and renderers connect | Shared contracts |
| [Reports](reports/2026-12-27-storm-blank-viewport.md) | What an investigation of a defect saw, tried and left open, as of its date | Support status |
| [Releases](releases/v0.2.0.md) | What a release contains, and its known defects, as of its date. The page is also the text of the GitHub release | Support status |
| [Roadmap](roadmap/current.md) | Unfinished work, exit criteria, open decisions | Completed work |

Add `proposals/` when it has a first page, that is, when a design needs comparison before adoption.

## Status of the architecture pages

Architecture pages describe **intended design**, except for sections marked as implemented. When part of a design is implemented and tested, mark that section as implemented, link its code and tests, and update the [support matrix](reference/support-matrix.md) in the same change.

## Update the owner

| Change | Update |
| --- | --- |
| Boundary, contract or lifetime rule | The architecture page |
| usdview workflow added or changed | [usdview parity](requirements/usdview-parity.md), and the [README](../README.md) if its summary changes |
| Kumihimo gap found, reported or fixed | [Kumihimo desktop requirements](requirements/kumihimo-desktop.md) |
| Implemented or validated scope | [Support matrix](reference/support-matrix.md) |
| Dependency or pinned revision | [Dependencies](reference/dependencies.md) |
| Defect investigated but not solved | A dated page in `reports/`, linked from the [support matrix](reference/support-matrix.md) |
| Measurement taken | [Baselines](performance/baselines.md) |
| Milestone work finished or selected | [Current](roadmap/current.md) or [backlog](roadmap/backlog.md) |

## All pages

### Product

[Vision](product/vision.md) · [Principles](product/principles.md) · [Non-goals](product/non-goals.md)

### Architecture

[Overview](architecture/overview.md) · [Stage session](architecture/stage-session.md) · [Commands](architecture/commands.md) · [GPU presentation](architecture/gpu-presentation.md) · [Inspection](architecture/inspection.md) · [Automation](architecture/automation.md)

### Requirements

[usdview parity](requirements/usdview-parity.md) · [Kumihimo desktop](requirements/kumihimo-desktop.md)

### Performance

[Methodology](performance/methodology.md) · [Workloads](performance/workloads.md) · [Baselines](performance/baselines.md)

### Reference

[Support matrix](reference/support-matrix.md) · [Dependencies](reference/dependencies.md)

### Guides

[Build and run](guides/build.md) · [Release](guides/release.md) · [Let an agent connect](guides/agents.md)

### Integrations

[OpenUSD plugins and renderers](integrations/openusd-plugins.md)

### Reports

[2026-12-27: Storm sometimes shows an empty viewport](reports/2026-12-27-storm-blank-viewport.md) · [2026-12-28: Defects found in OpenUSD 26.08](reports/2026-12-28-openusd-defects.md) · [2026-12-28: Storm sometimes lights a scene wrongly](reports/2026-12-28-storm-wrong-lighting.md)

### Releases

[0.2.0](releases/v0.2.0.md) · [0.1.0](releases/v0.1.0.md)

### Roadmap

[Current](roadmap/current.md) · [Backlog](roadmap/backlog.md)
