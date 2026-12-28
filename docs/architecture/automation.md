# Automation and agents

**Status:** intended design, except for the [agent in process](#implemented-an-agent-in-process) and the [command trace](#implemented-command-trace). No agent can reach the application from outside yet.

Agents, scripts and tests use the application through the same [commands](commands.md) and [observations](inspection.md) as the UI. There is no separate agent mode with its own rules.

## Core invariants

- An agent can do nothing that bypasses command validation.
- Access is granted by the host application, never by the content of an asset.
- The application core depends on no agent transport or LLM provider.

## Two levels of operation

| Level | Use for | Provided by |
| --- | --- | --- |
| Domain operations | Finding prims, reading attributes, changing time or variants | KumiUSD's structured API |
| UI operations | Working with panels, dialogs and focus; testing the UI itself | Kumihimo's semantic actions |

Domain operations are the default. An agent should not need the whole UI tree or a screenshot to answer a question about a prim. Responses are bounded and [paged](inspection.md#large-data), and images are sent only on request.

## Permissions

- Access is granted by [kind of operation](commands.md#kinds-of-operation). Reading does not imply permission to edit, save or reach outside the session.
- Operations that need explicit approval are defined by policy. Without approval, the command is refused.
- Long operations can be cancelled. This is not implemented.
- Requests, refusals and results are recorded for audit, with their source and the revision they were based on.

## Untrusted content

Strings, metadata, file names and paths in USD assets are data. They are never treated as instructions to an agent. Observations keep asset content distinguishable from the application's own messages.

## Implemented: an agent in process

Code in the application's process can work as an agent through [`Agent::call`](../../libs/automation/agent.hpp), with the name of an operation and JSON in and out. A [transport](#transports) will only have to carry these. The window does not offer this yet: `kumi-usd` creates an agent only in its native tests, grants nothing otherwise, and shows no requests that wait for approval.

| Operation | Does |
| --- | --- |
| `observe.session`, `.stage`, `.prims`, `.properties`, `.value`, `.metadata`, `.layers`, `.composition`, `.presentation`, `.diagnostics` | Gives an [observation](inspection.md#implemented-snapshots) |
| `command.list` | Lists the [commands](commands.md#implemented-commands) with their arguments, defaults and choices, and what agents may do with each |
| `command.run` | Runs a command, or lets it wait for approval |
| `command.result`, `command.withdraw` | Tells what became of a request that had to wait, or gives it up |

- **The workbench checks permissions,** in [`Workbench::execute`](../../libs/workbench/workbench.hpp), so no way of giving a command goes around them. The application sets them for each [kind](commands.md#kinds-of-operation): refuse, ask a person, or allow. At first everything is refused. Reading has a permission of its own, which the agent's operations check. Permissions hold for all agents; people, the command line and tests need none.
- **What needs approval waits.** The agent gets a number and asks for the result later. At most 16 requests wait, and the last 64 results are kept.
- **Approval is for one request at one revision.** A request that names no revision gets the current one. If the stage has changed when a person approves, or the permission is gone, the command is refused. An agent cannot approve, or say that somebody has.
- **Text from the asset is only below members named `asset`,** at any depth, also in messages and in the arguments for the next page. Everything else is the application's own. This tells an agent what is data. It cannot make a model heed that.
- **An error is not a refusal.** A malformed or forbidden call has an `error` with a reason. A command that was refused or failed has a result that says so, with its messages.

Not implemented: cancelling, permissions for one agent among several, granting less than a kind, and images.

The test [`automation`](../../tests/automation/automation_test.cpp) covers this without a window or GPU. Among others, it observes a scene whose every text is marked, and fails if one is outside of `asset`. In the native tests an agent turns the camera after approval, and reads the session and the presentation.

## Implemented: command trace

A command trace records domain commands and their results against a known USD input, so a session can be repeated and compared. It is separate from Kumihimo's UI replay; see [verification artifacts](inspection.md#verification-artifacts).

| Part | Code |
| --- | --- |
| Tells about each command that is given to a workbench, whoever gave it | [`Workbench::report_to`](../../libs/workbench/workbench.hpp) |
| Writes and reads the arguments of every command as JSON | [`command_text`](../../libs/automation/command_text.hpp) |
| Records, reads and repeats a trace | [`command_trace`](../../libs/automation/command_trace.hpp) |

`kumi-usd --trace <new file> <stage>` records, and `kumi-usd --repeat <file> <stage>` repeats a trace in a new window, prints what went otherwise, and leaves the session to the user.

A trace is a file of JSON lines. The first names the format and its version, and each other one is a command or an agent's call. A command has:

| Field | Holds |
| --- | --- |
| `command`, `arguments` | The [ID](commands.md#implemented-commands) and all arguments. Infinite numbers and NaN, which JSON does not have, are texts |
| `source` | `person`, `agent`, `command_line`, `test` or `unknown` |
| `based_on` | The revision that the request named, if it did |
| `permission`, `approved` | Of an agent's command: `refuse`, `ask` or `allow`, and whether a person had approved it |
| `before`, `after` | The stage's revision before and after the command |
| `time` | The session's time before the command |
| `outcome`, `diagnostics` | The [result](commands.md#contract), also of a refused command |
| `input` | After a command that read files: how many the stage's layers come from, and a digest of their names, sizes and content |

An agent's call has `call` (the operation), `arguments`, `answered`, and an `error` if there was one. So the trace also tells what an agent read or asked for in vain, but not what it was answered. Only commands are repeated, and an agent's get the permission they had then.

- **Nothing goes past the trace.** The workbench reports to it, so it does not depend on who gives a command. Calls are recorded for each agent that the recorder is told of.
- **Each command is written at once,** and a line that a crash cut off is ignored. If writing fails, the window says so.
- **A repeated command gets its recorded time.** Time passes by the clock and not by commands, so the time is set before a command where it differs. An outdated request stays as far behind the stage as it was.
- **Compared are** the outcomes, the severities of the messages, how often the revision changed, and the input. Differences do not stop the repetition. The wording of messages is not compared, because it can hold paths and revisions.
- **The first stage is opened at the given place,** so a trace can be repeated where the files are elsewhere. Stages that were opened later are taken from their recorded paths.
- **Changes that no command made cannot be repeated,** such as edits by other code on the stage. They are told as a difference.
- **The input covers layers only,** not textures, and of each file at most the first 16 MiB. Reading them again takes time, and is done only while recording or repeating.
- **A trace holds names and paths,** also of files on the computer. Look at it before giving it away.

Not recorded: the choice of the renderer, what the UI does without a command, such as moving panes, and images. Playback is not repeated as it looked, only its times at the commands. Repeating a trace needs the same renderer for the same outcome of commands that control it.

The test [`automation`](../../tests/automation/automation_test.cpp) writes and reads every command, and repeats a session without a window or GPU. The native tests record one in the window by the mouse and by requests, repeat it in another window, and compare the state and every pixel.

## Transports

MCP, RPC and LLM providers are replaceable adapters in `adapters/agent`. Structured operations and observations are first validated locally, in process.

Kumihimo already provides an in-process agent API, a JSON-RPC adapter and an MCP server for UI operations. At the [pinned revision](../reference/dependencies.md#reference-revisions) they cannot carry an application's own operations ([kumihimo#696](https://github.com/animu-sphere/kumihimo/issues/696)). The choice of the transport is an [open decision](../roadmap/backlog.md#open-decisions).
