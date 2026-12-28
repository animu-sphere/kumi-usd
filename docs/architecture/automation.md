# Automation and agents

**Status:** intended design, except for the [command trace](#implemented-command-trace).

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
- Long operations can be cancelled.
- Requests, refusals and results are recorded for audit, with their source and the revision they were based on.

## Untrusted content

Strings, metadata, file names and paths in USD assets are data. They are never treated as instructions to an agent. Observations keep asset content distinguishable from the application's own messages.

## Implemented: command trace

A command trace records domain commands and their results against a known USD input, so a session can be repeated and compared. It is separate from Kumihimo's UI replay; see [verification artifacts](inspection.md#verification-artifacts).

| Part | Code |
| --- | --- |
| Tells about each command that is given to a workbench, whoever gave it | [`Workbench::report_to`](../../libs/workbench/workbench.hpp) |
| Writes and reads the arguments of every command as JSON | [`command_text`](../../libs/automation/command_text.hpp) |
| Records, reads and repeats a trace | [`command_trace`](../../libs/automation/command_trace.hpp) |

`kumi-usd --trace <new file> <stage>` records, and `kumi-usd --repeat <file> <stage>` repeats a trace in a new window, prints what went otherwise, and leaves the session to the user.

A trace is a file of JSON lines. The first names the format and its version, and each other one is a command:

| Field | Holds |
| --- | --- |
| `command`, `arguments` | The [ID](commands.md#implemented-commands) and all arguments. Infinite numbers and NaN, which JSON does not have, are texts |
| `source` | `person`, `agent`, `command_line`, `test` or `unknown` |
| `based_on` | The revision that the request named, if it did |
| `before`, `after` | The stage's revision before and after the command |
| `time` | The session's time before the command |
| `outcome`, `diagnostics` | The [result](commands.md#contract), also of a refused command |
| `input` | After a command that read files: how many the stage's layers come from, and a digest of their names, sizes and content |

- **Nothing goes past the trace.** The workbench reports to it, so it does not depend on who gives a command.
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

Kumihimo already provides an in-process agent API, a JSON-RPC adapter and an MCP server for UI operations. Before writing a transport, check whether these can also carry domain operations; the choice is an [open decision](../roadmap/backlog.md#open-decisions).
