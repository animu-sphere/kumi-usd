# Backlog

Milestones after [M0](current.md), in intended order. Each one also sends issues, reproductions and benchmarks to Kumihimo. Versions and dates are not fixed.

| Milestone | Scope | Exit criteria |
| --- | --- | --- |
| M1 — Viewer foundation | Open a stage, prim tree, inspector, selection, camera, standard renderer path | The basic read-only workflow works, and shared commands and observations are tested |
| M2 — Performance and parity | GPU copy and direct sharing validation, picking, timeline, layers and composition, variants | The usdview comparison and [parity table](../requirements/usdview-parity.md) are published with results |
| M3 — Inspection and agents | Structured diagnostics, snapshots, command trace, agent adapter | People and agents perform the same operations on real scenes |
| M4 — Ecosystem and distribution | Plugin compatibility including 3DGS, renderer switching, possible OpenStrata integration | Supported configurations are stated in the [support matrix](../reference/support-matrix.md), with reproducible packages and tests |

## Open decisions

Decisions needed for M0 are in [current](current.md#decisions-to-make).

| Decision | Needed by | How to decide |
| --- | --- | --- |
| GPU picking and AOV access | M2 | Depends on renderer capabilities. Test on-demand readback and its latency |
| Verifying external textures alongside UI replay | M2 | Design a scene verification contract separate from UI replay |
| Agent transport | M3 | Implement the shared operation contract first, then choose among MCP, RPC and others |
| Role of OpenStrata | M4 | Find out what is usable in practice for environments and distribution |
| macOS, Linux and Metal | Unscheduled | Validate after Windows with Vulkan works |

Open design questions about [stage sessions](../architecture/stage-session.md#open-questions) and [commands](../architecture/commands.md#open-questions) are kept on those pages.

## Planning rules

- Keep only unfinished work here and in current.
- When a milestone is finished, remove it and record its results in the owning pages.
- Move a milestone to current when work on it starts, with its order of work and exit criteria.
