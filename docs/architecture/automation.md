# Automation and agents

**Status:** intended design, except for the [agent in process](#implemented-an-agent-in-process), [MCP](#implemented-mcp-for-the-open-window) and the [command trace](#implemented-command-trace).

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

Code in the application's process can work as an agent through [`Agent::call`](../../libs/automation/agent.hpp), with the name of an operation and JSON in and out. [MCP](#implemented-mcp-for-the-open-window) only carries these.

| Operation | Does |
| --- | --- |
| `observe.session`, `.stage`, `.prims`, `.properties`, `.value`, `.metadata`, `.layers`, `.composition`, `.presentation`, `.diagnostics`, `.hydra_scenes`, `.hydra_prims`, `.hydra_sources`, `.hydra_value`, `.debug_flags` | Gives an [observation](inspection.md#implemented-snapshots) |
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

- **The renderer is the recorded one,** unless `--renderer` names another, which then takes the place of the first. Commands that control a renderer can go otherwise with another one. If the recorded one is missing, that is told as a difference, and Storm draws. Traces from before `renderer.use` do not name theirs.

Not recorded: what the UI does without a command, such as moving panes, and images. Playback is not repeated as it looked, only its times at the commands.

The test [`automation`](../../tests/automation/automation_test.cpp) writes and reads every command, and repeats a session without a window or GPU. The native tests record one in the window by the mouse and by requests, repeat it in another window, and compare the state and every pixel.

## Implemented: MCP for the open window

An AI client can work with a window that a person has open, through the [Model Context Protocol](https://modelcontextprotocol.io/specification/2026-07-28) (MCP). [Let an agent connect](../guides/agents.md) shows the setup.

```text
MCP client ── standard streams ── kumi-usd-mcp ── named pipe ── kumi-usd ── Agent::call ── Workbench
```

| Part | Code |
| --- | --- |
| Offers the operations, with their schemas, for as long as agents can connect | [`Connection`](../../adapters/agent/connection.hpp) |
| The protocol, the named pipe and the queue between threads | Kumihimo's [`agent_rpc`](https://github.com/animu-sphere/kumihimo/blob/a823a80c4cc3028fe8329dc04befe78e3a82eeeb/docs/reference/agent-mcp.md) |
| The program that a client starts, which is Kumihimo's relay with instructions for this application | [`kumi-usd-mcp`](../../adapters/agent/main.cpp) |
| What agents may do, and the request that waits | [`AgentPanel`](../../libs/ui/agent_panel.hpp) |

- **Nobody can connect until a person allows it,** by Agent > Let Agents Connect or the option `--agent <name>`. The window then shows what agents may do, at first nothing, and a person changes that there.
- **A person approves in the window.** The oldest request that waits is shown with its command, what kind it is, and all of its arguments. Characters that would hide or reorder others are spelled out, and arguments of more than 1,000 bytes are refused. An approval in the first half second after a request appears is ignored, so that a click for one request does not approve the next. The rest of the window works meanwhile.
- **Each operation is one tool,** such as `observe_prims` for `observe.prims`. They are listed whatever agents may do, and a call that is not permitted says so. An error is marked with `isError`, and so is the result of a command that failed or was refused, which says so in its `outcome`. A request that was withdrawn is not, because that was asked for.
- **The user interface is hidden from agents.** Kumihimo's own `ui_*` tools are not listed once the window is reached. Called all the same, they find nothing and operate nothing. An agent that could operate the UI would approve its own requests, and one that could read it would need no permission to read.
- **The application does not know MCP.** It takes the operations of [`Agent::call`](#implemented-an-agent-in-process), one at a time and between frames, on the thread of the workbench. A waiting request wakes an idle window.
- **The window can come and go.** `kumi-usd-mcp` connects when it is called, and leaves after a second without a call. Without a window a call gives `not_running`, and the instructions say what a person has to do. The tools of KumiUSD are listed only once it has reached the window, and until then Kumihimo's `ui_*` tools are. A client that began with a handshake is told to list them again when a call reaches the window. `kumi-usd-mcp` therefore keeps the `ui_*` tools, which [it could leave out](https://github.com/animu-sphere/kumihimo/issues/706): the list would be empty, and nothing could be called. They can go when a client is told [without a call](https://github.com/animu-sphere/kumihimo/issues/712).
- **One client is served at a time.** Another one waits for up to 5 seconds, and is then told that the window is busy.
- **What still waits when a person ends the connection does not run,** and neither does a call that the window did not take within 10 seconds.
- **Only the same user can connect,** by the pipe's access list, and not from another computer. The program also refuses a pipe that somebody else made. Every program of the user can connect, so permissions are for all of them together, and they share the requests that wait.

The protocol versions are 2026-07-28, and 2025-11-25 and 2025-06-18 for clients that begin with a handshake. There are no resources, prompts, progress, images or announced changes of the scene, and a client has to ask for the result of a request that waited. While a dialog of the system is open in the window, calls wait, and give up after 10 seconds.

The test [`agent`](../../tests/agent/agent_test.cpp) covers the operations, the hidden UI, the connection and the program without a window. Kumihimo tests the protocol and the pipe. `ui` operates the panel, and the native tests connect to the window, grant and approve with the mouse.

### A person and an agent on the same scene

[`tests/scenes/run.py`](../../tests/scenes/run.py) opens a [published scene](../performance/workloads.md#published-scenes) in two windows, one after the other. In the first, input to the window does what a person would do. In the second, an agent that is connected from outside asks for the same, and a person approves by the mouse. The 17 steps open the stage, find and select a prim, frame it, move the camera, switch a variant, unload and load a payload, inspect a property, reload the layers, change the background, and ask for a variant that does not exist.

- **After each step both windows must agree:** in what `observe.session` and `observe.properties` give, and in the image, where less than 0.1% of the pixels may differ. A step that has to change the view must change more than 1% of it.
- **The traces must hold the same commands** with the same arguments, outcomes and messages. A person's search is one command for each letter, of which the last one counts.
- **The agent first asks for every step without permission,** and each is refused. Later a person declines one request, which then does not run.
- **An agent cannot pick.** It selects by its path the prim that the person clicked.

No control offers a missing variant, so the person's request for it goes in behind the controls. The agent is a script of the test and no language model.

### Decision: MCP through a program of its own

- **MCP, because AI clients speak it.** A protocol of our own would need an adapter for each.
- **A program between them, because clients start their servers.** They cannot connect to a window that is already open. If the client started KumiUSD itself, an agent could not work with what a person has open.
- **Kumihimo's server, not our own.** It can offer an application's operations [since 0.11.6](https://github.com/animu-sphere/kumihimo/issues/696), and replaced a protocol and a pipe written here. This leaves the security of the connection and new versions of MCP to one place, and uses that part of Kumihimo in a real application. It costs a list of tools that is complete before a window is open. Since 0.11.7 an operation can [say that it failed](https://github.com/animu-sphere/kumihimo/issues/705), and a hidden UI [has no tools](https://github.com/animu-sphere/kumihimo/issues/706).
- **A program of our own around its relay,** not `kumihimo_mcp`, because only the program can give a model instructions.
- **A pipe, not a network port,** because Windows then checks the user.

Other transports remain possible as adapters in `adapters/agent`.
