# Principles

- **Upstream first.** Gaps in general UI and host features are fixed in Kumihimo. KumiUSD owns what is specific to USD.
- **GPU-native.** Rendered results stay on the GPU where possible, without needless transfers or waits.
- **Performance-driven.** Optimizations rest on measurements and checks of correctness. Using C++ or a GPU UI is not itself evidence of speed.
- **OpenUSD-native.** Standard stage, schema, composition, asset resolver and Hydra plugin mechanisms are respected.
- **Renderer-independent.** The standard Hydra path always remains. Faster paths are selected by capability.
- **Inspection first, agent-native.** State, commands, diagnostics and results are structured, and people, agents and tests share them.
- **Explicit ownership.** Every piece of state, GPU device, queue, resource, synchronization point and frame generation has a clear owner.
- **Evidence before abstraction.** Real workflows decide where boundaries go. Extension points are not built before something uses them.
