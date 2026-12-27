# Kumihimo desktop requirements

KumiUSD is a real workload for Kumihimo as a desktop UI runtime. This page lists the areas it exercises. They are **areas to verify**, not a list of known defects.

The last column was read from Kumihimo's [support matrix](https://github.com/animu-sphere/kumihimo/blob/805a5c38524875868f3123df07d955080bd7e881/docs/reference/support-matrix.md) at version 0.11.1, the [pinned revision](../reference/dependencies.md#reference-revisions). KumiUSD has exercised external textures in one Win32 window, with [its own host code](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window), a tree with virtual rows and a search box in its [prim tree](../architecture/stage-session.md#implemented-prim-tree), a table with virtual rows and a sticky header in its [property list](../architecture/stage-session.md#implemented-properties), split panes around them, and input shared between the UI and the [camera](../architecture/stage-session.md#implemented-camera). Gaps found are linked in the table.

| Area | Workload in KumiUSD | Upstream state |
| --- | --- | --- |
| Windows and docking | DPI, resize, multiple windows, restoring a workspace | Docking works within one window. No floating windows, saved layouts, or closing and reopening of panels |
| Large data | Prim tree and property lists: virtualization, lazy expansion, stable selection | Virtual rows are implemented for list, tree and table widgets, and a tree branch can say that its children are not loaded ([kumihimo#635](https://github.com/animu-sphere/kumihimo/issues/635), fixed in 0.11.1). Scrolling in the change that replaces the rows [can be ignored](https://github.com/animu-sphere/kumihimo/issues/648); KumiUSD scrolls in a second update until that is fixed |
| Views | Panels written as `.kumihimo` files | Views have most widgets, now also [a tree and a search box](https://github.com/animu-sphere/kumihimo/issues/636), and can [place an element made in C++](https://github.com/animu-sphere/kumihimo/issues/637), both since 0.11.1. KumiUSD uses all three. The styles of a placed view [are dropped without a diagnostic](https://github.com/animu-sphere/kumihimo/issues/649); KumiUSD gives them to the runtime itself until they apply. Views [have no menu bar, toolbar or menus](https://github.com/animu-sphere/kumihimo/issues/652), so KumiUSD's toolbar is a row of buttons |
| GPU integration | External textures, synchronization, frames in flight, several viewports | External textures are implemented. No Win32 Vulkan host viewport and no external semaphores or cross-API import |
| Input | Capture shared between UI and camera, focus, IME, clipboard, file dialogs | IME and clipboard are checked with injected services, not real sessions. The host supplies file dialogs. The runtime says which input it claims, but a view [cannot leave the input over an external texture unclaimed](https://github.com/animu-sphere/kumihimo/issues/650); KumiUSD tests by itself what a press hits until it can. A command [cannot tell which modifiers were held](https://github.com/animu-sphere/kumihimo/issues/653); the prim tree looks at the events itself until it can |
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
