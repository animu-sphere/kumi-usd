# KumiUSD

A GPU-native, inspectable, agent-ready OpenUSD workbench powered by [Kumihimo](https://github.com/animu-sphere/kumihimo).

KumiUSD reimplements the main workflows of OpenUSD's `usdview` as a native desktop application. It aims to keep rendered frames on the GPU from the Hydra renderer to the window, to make the state of the stage, renderer and UI observable, and to give people, tests and AI agents the same operations.

> **Status: early spike.** The application opens a USD stage from the command line or a file dialog and shows it in its UI, rendered by OpenUSD's Storm or, optionally, Hydra Merlin. Prims can be browsed, searched and inspected, and the camera can be moved. It cannot edit a stage, and it has only a first [performance baseline](docs/performance/baselines.md) on one machine. The [support matrix](docs/reference/support-matrix.md) states what is implemented and validated.

## Learn more

- [Vision](docs/product/vision.md), [principles](docs/product/principles.md) and [non-goals](docs/product/non-goals.md)
- [Architecture overview](docs/architecture/overview.md) and [GPU presentation](docs/architecture/gpu-presentation.md)
- [Build and run](docs/guides/build.md)
- [Current work](docs/roadmap/current.md) and [later milestones](docs/roadmap/backlog.md)
- [Documentation index](docs/README.md), including which page owns each kind of information
- [Contributing](CONTRIBUTING.md)

## License

KumiUSD is licensed under the [Apache License 2.0](LICENSE). See [licensing](docs/reference/dependencies.md#licensing) for third-party material.
