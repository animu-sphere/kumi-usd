# Security policy

## Supported versions

KumiUSD is at an early stage. Fixes go to `main` and into the next release. Older releases get none.

## Report a vulnerability

Report it privately through GitHub's [private vulnerability reporting](https://github.com/animu-sphere/kumi-usd/security/advisories/new), not in a public issue. Include, where you can:

- the version, from `kumi-usd --version`, or the commit;
- what the problem allows, and how to reproduce it, with the smallest stage or messages that show it;
- Windows version, GPU and driver, if they matter.

Leave out credentials and private data. Maintainers handle reports as their time allows, keep you informed while they work on a fix, and agree with you on when to publish it.

## Scope

In scope:

- KumiUSD's own code, for example how it handles a stage that was made to do harm;
- what agents can do through [MCP](docs/guides/agents.md), if it goes beyond the permissions that a person set;
- the published package, and the workflow that builds it.

Report problems in OpenUSD, Kumihimo, Hydra Merlin, the USD 3DGS plugins or a graphics driver to that project. If the KumiUSD package contains the affected version, tell us too, so that a new package can follow.

OpenUSD loads the plugins that the environment names, and they run with your permissions. That is not a vulnerability in KumiUSD.
