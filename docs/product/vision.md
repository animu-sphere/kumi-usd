# Vision

> Measure rendering performance, make state observable, and make operations verifiable.

KumiUSD reimplements OpenUSD's official `usdview` as a native desktop application built on Kumihimo. It has two purposes: to be a practical OpenUSD viewer and inspector, and to derive Kumihimo's desktop requirements from real application work so they can be fixed upstream.

The features of usdview are the baseline. Beyond them, KumiUSD aims to:

- remove unnecessary GPU–CPU transfers and waits from the host and presentation path, for faster rendering and better responsiveness;
- offer deeper inspection that connects USD, Hydra, presentation, application and UI state;
- let AI agents work through the same operations and observations as people;
- serve as the shared workbench for using and testing animu-sphere's OpenUSD plugins and Hydra renderers.

## Goals and priorities

| Priority | Goal | Success looks like |
| --- | --- | --- |
| P0 | Validate Kumihimo in a real application | Reproducible requirements, issues and improvement pull requests reach upstream |
| P0 | GPU-native Hydra presentation | In supported configurations, ordinary frames need no unnecessary CPU readback or upload, and performance is measured |
| P1 | Main usdview workflows | People can browse and operate the stage, prims, attributes, composition, camera and timeline |
| P1 | Advanced inspection | USD, Hydra, presentation, application and UI state can be observed in relation to each other |
| P1 | AI agent integration | People and agents use the same operation and observation contracts |
| P2 | Wider ecosystem integration | Compatibility grows through standard plugin mechanisms and a minimum of adapters |

Priorities set the order in which features are completed. The operation and observation contracts needed for inspection and agents are part of the P0 design, even though the features built on them are P1.

See also the [principles](principles.md) that guide design choices and the [non-goals](non-goals.md) that bound the scope.
