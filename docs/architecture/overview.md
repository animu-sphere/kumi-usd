# Architecture overview

**Status:** intended design. What exists is [one window that shows a USD scene rendered by Storm or Merlin](gpu-presentation.md#implemented-a-usd-scene-in-a-window), a [stage session](stage-session.md#implemented-one-session) with its first [commands](commands.md#implemented-commands), a [prim tree](stage-session.md#implemented-prim-tree), a [property list](stage-session.md#implemented-properties), an [inspector](stage-session.md#implemented-inspector), a [camera](stage-session.md#implemented-camera), [picking](stage-session.md#implemented-picking), [settings for the view](stage-session.md#implemented-display), a [heads-up display](stage-session.md#implemented-heads-up-display), [controls for the renderer](stage-session.md#implemented-renderer-controls), [snapshots](inspection.md#implemented-snapshots) for programs, a [command trace](automation.md#implemented-command-trace), an [agent interface](automation.md#implemented-an-agent-in-process) with [MCP](automation.md#implemented-mcp-for-the-open-window), a [timeline](stage-session.md#implemented-timeline), and [opening and reopening](stage-session.md#implemented-opening-and-reopening) stages in the window.

## Core invariants

- The application owns its state. UI, agents and tests change it only through [commands](commands.md).
- The USD scene tree is never the UI tree. The application projects the data a view needs into a view model.
- USD and workbench code does not depend on Kumihimo or OS types.
- Standard Hydra always works as a path. It is [the only one used now](gpu-presentation.md#decision-standard-hydra-only). Any native path is optional and selected by capability.
- Every GPU resource has one owner and is not destroyed or reused while a frame in flight uses it.

## Responsibilities

| Component | Responsibility |
| --- | --- |
| KumiUSD | Stage sessions, selection, commands, workspace, viewport, observation, host integration |
| Kumihimo | UI runtime, layout, input, UI drawing, semantics, UI inspection and replay |
| OpenUSD | Stage, layers, composition, schemas, plugin registration, asset resolution |
| Hydra | Delivering the scene to renderers; the renderer extension contract |
| Hydra renderers (Merlin, Toon, Lotus, Storm and others) | Rendering, and the render products and diagnostics they support |
| USD plugins | Reading external formats; extensions such as schemas and resolvers |
| OpenStrata | Candidate for building and distributing SDK and runtime environments |
| Graphics host (part of KumiUSD) | Window, OS input, use of the GPU device and queues, frame scheduling, presentation to the screen |

```text
KumiUSD application
  ├─ Workbench / Commands / Inspection / Automation
  ├─ Kumihimo UI ───────────────┐
  ├─ USD stage / plugins        │
  └─ Hydra / renderer           │
        └─ render products ─────┤
                                │
                       GPU presentation
                                │
                           OS / window
```

OpenUSD's HgiVulkan creates the GPU device, and the others [borrow it](gpu-presentation.md#constraints-to-satisfy).

## Dependency direction

```text
UI (Kumihimo panels, view models) → Workbench → USD / viewport
```

- `usd` and `workbench` build and run without Kumihimo, a window or a GPU, so most behavior can be tested headlessly.
- Backend-specific presentation code (Vulkan handles, barriers, renderer bridges) stays in `hosts/` and `adapters/`.
- The window and its panels are written as [`.kumihimo` views](../../apps/kumi-usd/views/), which the build checks. C++ supplies their data and commands.
- `apps/kumi-usd` is the composition root. CMake selects the implementations it links.
- Ordinary OpenUSD plugins are discovered at run time and do not get their own build options.

## Frame sequence

1. Normalize OS input and route it to the UI or the viewport.
2. Apply commands, and settle changes to the stage, camera and time.
3. Read the requested size and visibility of each external texture from the Kumihimo layout.
4. Render the required AOVs and obtain the matching GPU products.
5. Establish completion and resource state, then bind the image as an external texture.
6. Composite UI and scene, and present to the swapchain.
7. Retire resources as consumer completion is observed, and publish observations tagged with the frame ID.

Picking, screenshots and images for agents are produced on demand, asynchronously and for the needed region where possible. Observation must not add a full-frame readback to ordinary frames. [Picking](gpu-presentation.md#decision-picking-reads-the-gpu-on-demand) is on demand but waits for the GPU, and OpenUSD reads whole images back for it with renderers other than Storm.

## Repository layout

This is the layout to grow into. Create a directory when it has working content.

```text
kumi-usd/
├── apps/kumi-usd/      # composition root and entry point
├── libs/
│   ├── usd/            # stage, layers, composition, notices
│   ├── hydra/          # renderer discovery, Hydra session
│   ├── presentation/   # transfer modes, resource lifetime
│   ├── viewport/       # camera, picking, overlays
│   ├── workbench/      # documents, commands, selection, timeline
│   ├── inspection/     # domain observations, diagnostics
│   ├── automation/     # structured operations, command trace
│   └── ui/             # Kumihimo panels, view models
├── hosts/              # win32, headless; macos and linux later, once validated
├── adapters/
│   ├── rendering/      # Hgi backends; optional native renderer bridges, if needed
│   ├── agent/          # operations offered through Kumihimo's MCP server
│   └── openstrata/     # only if environment configuration is not enough
├── resources/          # icons, themes, localization
├── tests/              # unit, integration, compatibility, scenarios, native, replay, fixtures
├── benchmarks/         # presentation, rendering, stage_loading, interaction, bounds, usdview_comparison
├── tools/  cmake/  packaging/  docs/
└── .github/workflows/
```

The first implementation centers on `apps/kumi-usd`, `libs/usd`, `libs/workbench`, `libs/ui`, `libs/presentation`, `hosts/win32`, `tests`, `benchmarks` and `cmake`. `libs/hydra` already exists, because rendering a stage needs neither a graphics API nor a window library. Split out `viewport` once its responsibilities are clear. There is no generic `core` library until a need for one is shown.

The initial toolchain is C++20 and CMake, with the namespace `kumiusd`, on Windows x64 with Vulkan. [Dependencies](../reference/dependencies.md) has the versions.
