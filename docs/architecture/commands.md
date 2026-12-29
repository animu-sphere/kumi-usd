# Commands

**Status:** intended design, except for the section marked as implemented.

Commands are the only way to change application state. The UI, agents, the command line and tests all submit the same commands and are subject to the same validation.

```text
Human UI ─┐
Agent ────┼─ Command registry → Application state → USD / Hydra
CLI/Test ─┘                           │
              Observation / result ←──┘
```

## Core invariants

- Every source of a command goes through the same validation and gets the same kind of result.
- A refused command changes nothing.
- A command declares what kind of operation it is before it runs.

## Contract

A command request carries:

- a command ID and typed arguments;
- the identity of its target, such as a session and prim path;
- optionally, the [stage revision](stage-session.md#core-invariants) the caller based its decision on. If the stage has moved on, the request is refused rather than applied to something the caller has not seen;
- its source: person, agent, command line or test.

A result says which of these happened, with diagnostics and the resulting revision:

| Outcome | Meaning |
| --- | --- |
| Succeeded | The command ran and its change, if any, was accepted |
| Failed | The command ran but could not complete |
| Refused | Nothing ran, because of an invalid argument, stale revision, missing permission or missing approval |
| Cancelled | The command was stopped before completing; the result says what remains applied |

## Kinds of operation

Every command declares its kind, which determines the permissions it needs.

| Kind | Examples |
| --- | --- |
| Read | Find prims, read attributes, inspect composition |
| View state | Select, move the camera, set the time, change renderer settings |
| Edit | Set a variant, author an opinion, change activation |
| Save | Write or export a layer |
| External access | Open a file or URL, or anything else that reaches outside the session |

The rules for agents are in [automation](automation.md#permissions).

The edit kind changes the stage but reaches nothing outside the session, because [edits go to the session layer](stage-session.md#implemented-edits). Such a command needs no approval from a person who uses the UI. An agent needs the [permission](automation.md#implemented-an-agent-in-process) for it. Writing to a layer that has a file will be a decision of its own.

## Implemented: commands

[`Workbench::execute`](../../libs/workbench/workbench.hpp) is the only way in, and [`commands/`](../../libs/workbench/commands/) has what each does. The test [`workbench`](../../tests/workbench/workbench_test.cpp) covers them.

| ID | Does | Kind |
| --- | --- | --- |
| `stage.open` | Opens a stage as it is on disk in place of the current one, viewed through one of its cameras or a free camera, and if asked [only in part](stage-session.md#implemented-loading) | External access |
| `stage.reopen` | Opens the current stage anew [from disk](stage-session.md#implemented-opening-and-reopening), and keeps the session's state | External access |
| `stage.reload` | Reads the layers of the current stage again [from disk](stage-session.md#implemented-loading), and keeps its session layer | External access |
| `prims.load` | Loads the payloads of prims and of all below them, or unloads them | External access |
| `variant.set` | Selects a variant of a prim [in the session layer](stage-session.md#implemented-edits), or removes the selection there | Edit |
| `prims.visibility` | Makes prims invisible, as visible as their parent, visible whatever hides them, or the only visible ones [in the session layer](stage-session.md#implemented-edits), or removes what the session says about it | Edit |
| `prims.reset_visibility` | Removes all that the session layer says about visibility | Edit |
| `prims.activate` | Activates or deactivates prims [in the session layer](stage-session.md#implemented-edits), and deselects those it deactivates | Edit |
| `prims.draw_mode` | Chooses what [stands in for models](stage-session.md#implemented-edits) in the session layer, or removes what the session says about it | Edit |
| `prims.guides` | Shows or hides the guides of cameras in the session layer | Edit |
| `selection.set` | Replaces the selected prims, with [point instances](stage-session.md#implemented-picking) if given, and expands their ancestors in the prim tree | View state |
| `property.select` | Selects a property of the one selected prim, [to inspect it](stage-session.md#implemented-inspector), or none | View state |
| `prims.expand` | Shows or hides the children of a prim in the prim tree | View state |
| `prims.expand_to_depth` | Expands the [prim tree](stage-session.md#implemented-prim-tree) to a level and collapses all deeper prims | View state |
| `prims.search` | Limits the prim tree to prims whose name contains a text | View state |
| `prims.show` | Chooses the kinds of prims [in the prim tree](stage-session.md#implemented-prim-tree), and deselects those it hides | View state |
| `prims.use_display_names` | Chooses whether prims go by their display names in the prim tree and its search | View state |
| `value.slice` | Chooses which elements to list of the selected property's array | View state |
| `pick.mode` | Chooses [what a click in the view selects](stage-session.md#implemented-picking) | View state |
| `pick.info` | Shows or hides information about the prim under the pointer | View state |
| `time.set` | Sets the time code, which may lie outside the stage's range | View state |
| `time.step` | Goes a number of frames forward or back within the playback range, around its ends | View state |
| `playback.set` | Plays or stops | View state |
| `playback.range` | Sets the range that playback repeats, and moves the time into it | View state |
| `camera.use` | Views the stage [through a camera prim](stage-session.md#implemented-camera), or hands its view to the free camera | View state |
| `camera.orbit` | Turns the camera around the point it looks at, by angles | View state |
| `camera.pan` | Moves the camera in the plane of the view, by stage units | View state |
| `camera.zoom` | Scales the distance to that point or, for an orthographic camera, what is shown | View state |
| `camera.frame` | Fits the selected prims, or the whole stage without a selection, into the view | View state |
| `camera.toggle_framed` | Returns to the [view before the last framing or reset](stage-session.md#implemented-camera), and the next time back again | View state |
| `camera.reset` | Returns to the view that the stage opened with | View state |
| `camera.fov` | Sets the free camera's [field of view](stage-session.md#implemented-camera), also for views that start later | View state |
| `camera.clipping` | Chooses the free camera's clipping planes: computed or fixed, and either one given | View state |
| `camera.aspect` | Locks the free camera's [aspect ratio](stage-session.md#implemented-camera), or unlocks it | View state |
| `view.camera_guides` | Chooses the mask, the frame and the reticles around what the camera shows | View state |
| `view.shading` | Chooses the [shading mode](stage-session.md#implemented-display) | View state |
| `view.complexity` | Chooses how finely curved surfaces are divided | View state |
| `view.purposes` | Chooses the prims to draw, frame and measure by their purpose | View state |
| `view.lights` | Turns the stage's lights, a light at the camera and a dome light on or off, and shows or hides dome textures | View state |
| `view.boxes` | Chooses the bounding boxes around the selected prims | View state |
| `view.background` | Chooses the background color | View state |
| `view.hud` | Chooses the groups of the [heads-up display](stage-session.md#implemented-heads-up-display), or hides it | View state |
| `view.aov` | Chooses the [output of the renderer](stage-session.md#implemented-renderer-controls) to show | View state |
| `renderer.use` | Draws with [another renderer](stage-session.md#implemented-renderer-controls) | View state |
| `renderer.settings` | Gives settings of the renderer other values, all of them or none | View state |
| `renderer.pause` | Pauses a renderer that draws in the background, or lets it go on | View state |
| `renderer.stop` | Stops such a renderer, or starts it again | View state |
| `debug.flag` | Turns one of [OpenUSD's debug flags](stage-session.md#implemented-hydra-scene-debugger-and-debug-flags) on or off, also while no stage is open | View state |

Each is a type with its own arguments, and a request holds one of them. A request can name the revision it is based on, and is refused if the stage has changed since, even when that change is not settled yet. With [one session at a time](stage-session.md#implemented-one-session), a request does not name its session.

The command line's stage and camera, the file dialog, the menus, the [variants](stage-session.md#implemented-variants), the [timeline](stage-session.md#implemented-timeline) and their [shortcuts](#menus-and-shortcuts), the [prim tree](stage-session.md#implemented-prim-tree), the [property list](stage-session.md#implemented-properties) and the mouse in the viewport, for the [camera](stage-session.md#implemented-camera) and for [picking](stage-session.md#implemented-picking), go through these commands. So does the renderer on the command line. It is in use before its command, which only records it.

A request also states its source. It is recorded in the [command trace](automation.md#implemented-command-trace), and a request from an agent is refused without [permission or approval](automation.md#implemented-an-agent-in-process).

Not implemented: cancellation, and the read and save kinds. They come with their first use. Reading goes [past the commands](inspection.md#implemented-snapshots), and has its own permission for agents.

### Menus and shortcuts

The window is laid out as usdview's, which has no toolbar: a menu bar for the window, the prim tree with a menu bar of its own at the top left, the viewport with its own menu bar at the top right, the properties at the bottom left, the [inspector](stage-session.md#implemented-inspector) at the bottom right, and below, the Play button beside the frame slider and its fields. The borders between the four can be moved. Menus and items are named and placed as in usdview, except the Agent menu, and only those that work are there.

The viewer-only mode leaves out the prim tree, the properties, the inspector, the scene debugger and the measurements at the bottom. The menus, the timeline, what agents ask for and error messages stay. The panels come back in their sizes and then show what changed meanwhile. usdview shows its scene debugger in a window of its own; here it is one of the panels, so opening it ends the mode.

| Menu or button | Key | Command |
| --- | --- | --- |
| File > Open | Ctrl+O | `stage.open`, after the file dialog |
| File > Reopen Stage | Ctrl+Shift+R | `stage.reopen` |
| File > Reload All Layers | Ctrl+R | `stage.reload` |
| File > Quit | Ctrl+Q | None; closes the window |
| Edit > Load, Edit > Unload | | `prims.load`, for the selected prims |
| Edit > Activate, Edit > Deactivate | | `prims.activate`, for the selected prims |
| Edit > Make Visible | Shift+H | `prims.visibility`, for the selected prims |
| Edit > Vis Only | Alt+H | The same |
| Edit > Make Invisible | Ctrl+H | The same |
| Edit > Remove Session Visibility | Ctrl+U | The same |
| Edit > Reset All Session Visibility | Shift+U | `prims.reset_visibility` |
| Window > Toggle Viewer-Only Mode | F11 | None; hides or shows the panels around the viewport |
| Window > Debug Flags | | `debug.flag`, at once for each flag in the dialog |
| Window > Hydra Scene Debugger | | None; shows or hides [the panel](stage-session.md#implemented-hydra-scene-debugger-and-debug-flags), which only looks |
| Agent > Let Agents Connect | | None; [opens the window to agents](automation.md#implemented-mcp-for-the-open-window). usdview has no such menu |
| Show > Prim View Depth > Level 1 to Level 8 | Alt+1 to Alt+8 | `prims.expand_to_depth` |
| Show > Prim View Depth > Expand All, Collapse All | Alt+9, Alt+0 | The same |
| Show > Inactive Prims, Prototype Prims, Undefined Prims, Abstract Prims | | `prims.show` |
| Show > Use Display Name (Prims) | | `prims.use_display_names` |
| Renderer > one of the renderers | | `renderer.use` |
| Renderer > Hydra Settings | | `renderer.settings`, at once for one that is on or off, and after the dialog for the others |
| Renderer > Hydra AOVs | | `view.aov` |
| Renderer > Pause Render | Ctrl+P | `renderer.pause` |
| Renderer > Stop Render | Ctrl+\ | `renderer.stop` |
| Display > Shading Mode | Ctrl+0 to Ctrl+4, Ctrl+6 to Ctrl+8 | `view.shading` |
| Display > Complexity | Ctrl+= and Ctrl++ raise it, Ctrl+- lowers it | `view.complexity` |
| Display > Bounding Box | Ctrl+B shows or hides them | `view.boxes` |
| Display > Display Purposes | | `view.purposes` |
| Display > Heads-Up Display | Ctrl+D shows or hides it | `view.hud` |
| Display > Show Rollover Prim Info | Shift+I | `pick.info` |
| Display > Background Color | | `view.background` |
| Display > Show Dome Light Textures | | `view.lights` |
| Select > Select Prims, Select Models, Select Instances, Select Prototypes | | `pick.mode` |
| Camera > Camera Guides, Camera Masking, Camera Reticles | | `view.camera_guides` |
| Camera > Select Camera, Camera > Set As Active Camera | | `camera.use` |
| Camera > Frame Selected | F | `camera.frame` |
| Camera > Toggle Framed View | J | `camera.toggle_framed` |
| Camera > Reset View | | `camera.reset` |
| Camera > Copy Viewer Image, Save Viewer Image | | None; [reads the image](gpu-presentation.md#implemented-a-usd-scene-in-a-window), which the workbench does not have |
| Camera > Auto Compute Clipping Planes | | `camera.clipping` |
| Camera > Adjust Free Camera | | None; shows or hides [the panel](stage-session.md#implemented-camera), which gives `camera.fov`, `camera.clipping` and `camera.aspect` |
| Lights > Enable Scene Lights, Default Camera Light, Default Dome Light | | `view.lights` |
| Play, or Stop while the stage plays | Space | `playback.set` |
| Frame slider and Frame field | Left and Right, [without another focus](stage-session.md#implemented-timeline) | `time.set`, and `time.step` by the keys |
| Start and End fields | | `playback.range` |

The menus show the keys of their items, except those for the complexity, which belong to no single item; the application handles them. F10 enters the window's menu bar. Unlike in usdview, Space belongs to a control that has the focus, such as a row of the prim tree, and only otherwise plays or stops. The keys for the complexity are named by what they type without modifiers in the active keyboard layout. Where = or + needs Shift on another key, as on a Japanese keyboard, only the numeric pad's + raises it.

The test `ui` chooses from every menu and submenu over the viewport, with every item there that is on or off, and presses their keys except Shift+I. The native tests choose items of all menu bars with the mouse, and press the other keys and some of the viewport's. No test presses Ctrl+Q.

## Relation to Kumihimo commands

Kumihimo has its own [commands](https://github.com/animu-sphere/kumihimo/blob/main/docs/architecture/commands.md) that connect controls, shortcuts, menus and semantic actions to handlers. Kumihimo handlers translate them into KumiUSD commands, in `libs/ui` for panels and in `apps/kumi-usd` for the menus. KumiUSD commands do not depend on Kumihimo, so they also run without a UI.

## Open questions

- Scope of undo, and how it relates to edits recorded in USD layers.
- How long-running commands report progress and share the stage with rendering.
