# Commands

**Status:** intended design. Nothing on this page is implemented yet.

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

## Relation to Kumihimo commands

Kumihimo has its own [commands](https://github.com/animu-sphere/kumihimo/blob/main/docs/architecture/commands.md) that connect controls, shortcuts, menus and semantic actions to handlers. Kumihimo handlers in `libs/ui` translate them into KumiUSD commands. KumiUSD commands do not depend on Kumihimo, so they also run without a UI.

## Open questions

- Scope of undo, and how it relates to edits recorded in USD layers.
- How long-running commands report progress and share the stage with rendering.
