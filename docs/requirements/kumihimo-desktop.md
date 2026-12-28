# Kumihimo desktop requirements

KumiUSD is a real workload for Kumihimo as a desktop UI runtime. This page lists the areas it exercises. They are **areas to verify**, not a list of known defects.

The last column was read from Kumihimo's [support matrix](https://github.com/animu-sphere/kumihimo/blob/5b7dd783ca1ffc7f1a1567e680542d4dc6f1b384/docs/reference/support-matrix.md) at version 0.11.5, the [pinned revision](../reference/dependencies.md#reference-revisions). KumiUSD has exercised external textures in one Win32 window, with [its own host code](../architecture/gpu-presentation.md#implemented-a-usd-scene-in-a-window), a tree with virtual rows and a search box in its [prim tree](../architecture/stage-session.md#implemented-prim-tree), a line plot in its [inspector](../architecture/stage-session.md#implemented-inspector), a table with virtual rows and a sticky header in its [property list](../architecture/stage-session.md#implemented-properties), split panes around them, a slider and number fields in its [timeline](../architecture/stage-session.md#implemented-timeline), and input shared between the UI and the [camera](../architecture/stage-session.md#implemented-camera). Gaps found are linked in the table.

| Area | Workload in KumiUSD | Upstream state |
| --- | --- | --- |
| Windows and docking | DPI, resize, multiple windows, restoring a workspace | Docking works within one window. No floating windows, saved layouts, or closing and reopening of panels |
| Large data | Prim tree and property lists: virtualization, lazy expansion, stable selection | Virtual rows are implemented for list, tree and table widgets, and a tree branch can say that its children are not loaded ([kumihimo#635](https://github.com/animu-sphere/kumihimo/issues/635), fixed in 0.11.1). A change can replace the rows and scroll at once ([kumihimo#648](https://github.com/animu-sphere/kumihimo/issues/648), fixed in 0.11.2). Since 0.11.3 a Table in a view [takes shared rows](https://github.com/animu-sphere/kumihimo/issues/662), which the property list uses, and a tree shows [up to 256 levels](https://github.com/animu-sphere/kumihimo/issues/663). KumiUSD leaves out what lies deeper. Since 0.11.4 a plain tree can also [have striped rows](https://github.com/animu-sphere/kumihimo/issues/675), which KumiUSD does not need, because its tree has columns. Since 0.11.5 a change of some rows [leaves the others as they are](https://github.com/animu-sphere/kumihimo/issues/689), which the prim tree uses |
| Views | Panels written as `.kumihimo` files | Views have most widgets, now also [a tree and a search box](https://github.com/animu-sphere/kumihimo/issues/636), and can [place an element made in C++](https://github.com/animu-sphere/kumihimo/issues/637), both since 0.11.1. KumiUSD uses all three. Since 0.11.2 a placed view [brings its styles](https://github.com/animu-sphere/kumihimo/issues/649), and views have [a toolbar, a menu bar and menus](https://github.com/animu-sphere/kumihimo/issues/652). KumiUSD uses three menu bars. Since 0.11.3 F10 [enters the first of them](https://github.com/animu-sphere/kumihimo/issues/659), and menus [show shortcuts and separators](https://github.com/animu-sphere/kumihimo/issues/660). Since 0.11.4 a ComboBox can be [repeated over data](https://github.com/animu-sphere/kumihimo/issues/673), which the variants use, a view can write [a tree with columns](https://github.com/animu-sphere/kumihimo/issues/674), which the prim tree uses, and menu items [can be checked](https://github.com/animu-sphere/kumihimo/issues/676), as in the Show menu. Submenus, which the menus over the viewport use, need nothing more. In C++ KumiUSD still composes the curve of a spline |
| Number controls | Timeline: a slider without a caption, and fields for the time and the playback range | Implemented, also in views. Since 0.11.4 a slider without a caption [has a name](https://github.com/animu-sphere/kumihimo/issues/670), a number field can [accept its text when focus leaves it](https://github.com/animu-sphere/kumihimo/issues/671), and both [hold double precision](https://github.com/animu-sphere/kumihimo/issues/672). The timeline uses all three |
| GPU integration | External textures, synchronization, frames in flight, several viewports | External textures are implemented. Since 0.11.5 a view of fractional size [shows each pixel of its image as it is](https://github.com/animu-sphere/kumihimo/issues/688), which the native tests check. No Win32 Vulkan host viewport and no external semaphores or cross-API import |
| Input | Capture shared between UI and camera, focus, IME, clipboard, file dialogs | IME and clipboard are checked with injected services, not real sessions. The host supplies file dialogs. The runtime says which input it claims, and since 0.11.2 a view can [leave the input over an external texture to the host](https://github.com/animu-sphere/kumihimo/issues/650), which the camera uses. A command can [read the modifiers](https://github.com/animu-sphere/kumihimo/issues/653) held with its input since 0.11.2, which the prim tree uses to select several rows. Since 0.11.5 `Key` [has punctuation](https://github.com/animu-sphere/kumihimo/issues/687), which usdview's Ctrl+= and Ctrl+- for the complexity need |
| Updates | USD notices, incremental updates, asynchronous loading, cancellation, no re-entrancy | To be assessed |
| Observation | UI semantics, layout, focus, actions, performance, verification of external images | Semantics, snapshots and replay are implemented. Replay and snapshots omit external textures, which KumiUSD does not need, because it [verifies the scene apart from the UI](../architecture/inspection.md#decision-the-scene-is-verified-apart-from-ui-replay) |
| Operations | Saved settings, accessibility, diagnostics, agent operation | Agent API, JSON-RPC and MCP are implemented for the UI, but cannot offer [an application's own operations](https://github.com/animu-sphere/kumihimo/issues/696). No native accessibility adapters |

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
