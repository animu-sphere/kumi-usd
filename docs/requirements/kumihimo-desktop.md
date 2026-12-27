# Kumihimo desktop requirements

KumiUSD is a real workload for Kumihimo as a desktop UI runtime. This page lists the areas it exercises. They are **areas to verify**, not a list of known defects.

The last column was read from Kumihimo's [support matrix](https://github.com/animu-sphere/kumihimo/blob/15d0950241bf3eff2394d033bac42f5d4200685d/docs/reference/support-matrix.md) at version 0.11.2, the [pinned revision](../reference/dependencies.md#reference-revisions). KumiUSD has exercised external textures in one Win32 window, with [its own host code](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window), a tree with virtual rows and a search box in its [prim tree](../architecture/stage-session.md#implemented-prim-tree), a table with virtual rows and a sticky header in its [property list](../architecture/stage-session.md#implemented-properties), split panes around them, and input shared between the UI and the [camera](../architecture/stage-session.md#implemented-camera). Gaps found are linked in the table.

| Area | Workload in KumiUSD | Upstream state |
| --- | --- | --- |
| Windows and docking | DPI, resize, multiple windows, restoring a workspace | Docking works within one window. No floating windows, saved layouts, or closing and reopening of panels |
| Large data | Prim tree and property lists: virtualization, lazy expansion, stable selection | Virtual rows are implemented for list, tree and table widgets, and a tree branch can say that its children are not loaded ([kumihimo#635](https://github.com/animu-sphere/kumihimo/issues/635), fixed in 0.11.1). A change can replace the rows and scroll at once ([kumihimo#648](https://github.com/animu-sphere/kumihimo/issues/648), fixed in 0.11.2). A Table in a view cannot take shared rows, so [one new value among thousands is slow](https://github.com/animu-sphere/kumihimo/issues/662). A tree is [rejected when an item is deeper than 64 levels](https://github.com/animu-sphere/kumihimo/issues/663), so KumiUSD leaves such items out until that is fixed |
| Views | Panels written as `.kumihimo` files | Views have most widgets, now also [a tree and a search box](https://github.com/animu-sphere/kumihimo/issues/636), and can [place an element made in C++](https://github.com/animu-sphere/kumihimo/issues/637), both since 0.11.1. KumiUSD uses all three. Since 0.11.2 a placed view [brings its styles](https://github.com/animu-sphere/kumihimo/issues/649), and views have [a toolbar, a menu bar and menus](https://github.com/animu-sphere/kumihimo/issues/652). KumiUSD uses two menu bars. With several, F10 [enters the one whose ID sorts last](https://github.com/animu-sphere/kumihimo/issues/659), so KumiUSD chooses the IDs accordingly until that is fixed. Menus [show no shortcuts or separators](https://github.com/animu-sphere/kumihimo/issues/660) |
| GPU integration | External textures, synchronization, frames in flight, several viewports | External textures are implemented. No Win32 Vulkan host viewport and no external semaphores or cross-API import |
| Input | Capture shared between UI and camera, focus, IME, clipboard, file dialogs | IME and clipboard are checked with injected services, not real sessions. The host supplies file dialogs. The runtime says which input it claims, and since 0.11.2 a view can [leave the input over an external texture to the host](https://github.com/animu-sphere/kumihimo/issues/650), which the camera uses. A command can [read the modifiers](https://github.com/animu-sphere/kumihimo/issues/653) held with its input since 0.11.2, which the prim tree uses to select several rows |
| Updates | USD notices, incremental updates, asynchronous loading, cancellation, no re-entrancy | To be assessed |
| Observation | UI semantics, layout, focus, actions, performance, verification of external images | Semantics, snapshots and replay are implemented. Replay and snapshots omit external textures |
| Operations | Saved settings, accessibility, diagnostics, agent operation | Agent API, JSON-RPC and MCP are implemented. No native accessibility adapters |

## Reporting upstream

An upstream issue records:

1. the real workflow that needs it;
2. expected and actual behavior;
3. a minimal reproduction;
4. the environment and commits;
5. observations and measurements;
6. any workaround;
7. acceptance criteria.

After the upstream fix, verify it with a KumiUSD scenario or regression test. A temporary workaround in KumiUSD links the issue and states when it can be removed.

Link issues from the table above as they are filed.
