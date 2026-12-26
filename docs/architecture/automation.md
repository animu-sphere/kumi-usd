# Automation and agents

**Status:** intended design. Nothing on this page is implemented yet.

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

## Command trace

A command trace records domain commands and their results against a known USD input, so a session can be repeated and compared. It is separate from Kumihimo's UI replay; see [verification artifacts](inspection.md#verification-artifacts).

## Transports

MCP, RPC and LLM providers are replaceable adapters in `adapters/agent`. Structured operations and observations are first validated locally, in process.

Kumihimo already provides an in-process agent API, a JSON-RPC adapter and an MCP server for UI operations. Before writing a transport, check whether these can also carry domain operations; the choice is an [open decision](../roadmap/backlog.md#open-decisions).
