# Let an agent connect

An AI client that speaks the [Model Context Protocol](https://modelcontextprotocol.io/) can inspect and operate the stage in an open KumiUSD window. [MCP for the open window](../architecture/automation.md#implemented-mcp-for-the-open-window) describes how this works, and the [support matrix](../reference/support-matrix.md#agents) which clients were tried.

## Set up the client

[Build](build.md) the project. Then register `kumi-usd-mcp` as a server that the client starts. Many clients take this form:

```json
{
  "mcpServers": {
    "kumi-usd": {
      "command": "<repository>/build/windows-release/adapters/agent/kumi-usd-mcp.exe"
    }
  }
}
```

In the [package](build.md#package), the program is `bin/kumi-usd-mcp.exe`.

With Claude Code, save this as a file and pass it with `--mcp-config <file>`. This client [was tried](../reference/support-matrix.md#a-language-model-as-the-agent).

The client need not be started after the window, but KumiUSD's tools, `observe_*` and `command_*`, are listed only once a window allows agents, as below. Until then the list is empty. Within seconds of that, the client is told to list the tools again. If they are still missing, the client may not follow this: have it list them again, or restart it.

## Allow it in the window

1. Choose Agent > Let Agents Connect, or start with `kumi-usd --agent default <stage>`.
2. In the row that appears above the status, choose what agents may do. At first they may do nothing.

| Choice | Lets agents |
| --- | --- |
| Read | Read everything about the session and the stage, with the names and paths of files |
| Change the view | Select, set the time, move the camera, change display and renderer settings |
| Edit the stage | Choose variants, in the session only. No file is written |
| Open and load files | Open another stage, reload layers, load and unload payloads. This can read any file that you can |

**Ask** shows each request with Approve and Refuse. Read all of it before you approve. **Yes** runs requests at once.

To use two windows, give each another name with `--agent <name>`, and pass that name to `kumi-usd-mcp` as its argument.

## Keep in mind

- What an agent reads goes to its client, and usually on to a model provider.
- A stage can contain text that is written to mislead a model. Replies mark such text as the asset's, but a model may still follow it. Grant only what you accept being done.
- Every program that runs as you can connect while this is on. Choose the menu item again to end it.
- `--trace` records what agents ask for.
