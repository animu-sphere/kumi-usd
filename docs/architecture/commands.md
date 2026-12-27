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

## Implemented: commands

[`Workbench::execute`](../../libs/workbench/workbench.hpp) runs these, and the test [`workbench`](../../tests/workbench/workbench_test.cpp) covers them.

| ID | Does | Kind |
| --- | --- | --- |
| `stage.open` | Opens a stage as it is on disk in place of the current one, viewed through one of its cameras or a free camera | External access |
| `stage.reopen` | Opens the current stage anew [from disk](stage-session.md#implemented-opening-and-reopening), and keeps the session's state | External access |
| `selection.set` | Replaces the selected prims, and expands their ancestors in the prim tree | View state |
| `prims.expand` | Shows or hides the children of a prim in the prim tree | View state |
| `prims.search` | Limits the prim tree to prims whose name contains a text | View state |
| `time.set` | Sets the time code, which may lie outside the stage's range | View state |
| `playback.set` | Plays or stops | View state |
| `camera.orbit` | Turns the camera around the point it looks at, by angles | View state |
| `camera.pan` | Moves the camera in the plane of the view, by stage units | View state |
| `camera.zoom` | Scales the distance to that point or, for an orthographic camera, what is shown | View state |
| `camera.frame` | Fits the selected prims, or the whole stage without a selection, into the view | View state |
| `camera.reset` | Returns to the view that the stage opened with | View state |

Each is a type with its own arguments, and a request holds one of them. A request can name the revision it is based on, and is refused if the stage has changed since, even when that change is not settled yet. With [one session at a time](stage-session.md#implemented-one-session), a request does not name its session.

The command line's stage and camera, the file dialog, the UI's toolbar, the [prim tree](stage-session.md#implemented-prim-tree) and the [mouse in the viewport](stage-session.md#implemented-camera) go through these commands. The command line's renderer does not yet.

Not implemented: the source of a request, permissions and approval, cancellation, and the read, edit and save kinds. They come with their first use.

## Relation to Kumihimo commands

Kumihimo has its own [commands](https://github.com/animu-sphere/kumihimo/blob/main/docs/architecture/commands.md) that connect controls, shortcuts, menus and semantic actions to handlers. Kumihimo handlers translate them into KumiUSD commands, in `libs/ui` for panels and in `apps/kumi-usd` for the toolbar, whose view binds a state that follows the workbench. KumiUSD commands do not depend on Kumihimo, so they also run without a UI.

## Open questions

- Scope of undo, and how it relates to edits recorded in USD layers.
- How long-running commands report progress and share the stage with rendering.
