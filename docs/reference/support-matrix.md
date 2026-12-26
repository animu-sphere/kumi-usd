# Support matrix

This page is the answer to "what works now?". Plans are in the [roadmap](../roadmap/current.md).

| Status | Meaning |
| --- | --- |
| Validated | Implemented, and exercised in the stated configuration with linked evidence |
| Implemented | The code exists, but the stated configuration has not been exercised |
| Unvalidated | Intended or possible. Not implemented or tried; no claim is made |
| Out of scope | Not planned |

**KumiUSD has no implementation yet, so nothing is Implemented or Validated.**

## Platforms

| Configuration | Status | Notes |
| --- | --- | --- |
| Windows x64, Vulkan | Unvalidated | Provisional first target |
| macOS, Metal | Unvalidated | Considered later |
| Linux, Vulkan | Unvalidated | Considered later |

## Presentation paths

| Path | Status |
| --- | --- |
| Standard Hydra | Unvalidated |
| CPU fallback | Unvalidated |
| Native GPU copy | Unvalidated |
| Direct shared resource | Unvalidated. Not supported until its [conditions](../architecture/gpu-presentation.md#transfer-paths) are verified |
| External interop | Unvalidated |

## Renderers and plugins

All are Unvalidated. The candidates, and what must be checked before claiming support, are in [OpenUSD plugins and renderers](../integrations/openusd-plugins.md).

usdview workflows are tracked in [usdview parity](../requirements/usdview-parity.md).
