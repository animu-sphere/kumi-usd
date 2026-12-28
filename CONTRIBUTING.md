# Contributing

KumiUSD is at an early stage. [Build and run](docs/guides/build.md) covers setup, tests and formatting. Read [current work](docs/roadmap/current.md) and the [architecture page](docs/README.md#architecture) nearest to your change first. The [code of conduct](CODE_OF_CONDUCT.md) applies. Report vulnerabilities as the [security policy](SECURITY.md) says, not in an issue.

## Changes

- Work on a branch and open a pull request against `main`.
- Deliver a feature whole: the code, its tests and the documentation that owns the changed behavior, in one pull request.
- Add a directory, library or abstraction when a working feature needs it, not in advance.
- Follow [documentation ownership](docs/README.md#update-the-owner): change the owning page and link to it elsewhere.

## Evidence

- A performance claim needs a measurement that follows the [methodology](docs/performance/methodology.md). Report regressions and results with no difference too.
- A support claim needs a test or recorded run in the stated configuration. Without one, the [support matrix](docs/reference/support-matrix.md) entry stays *Unvalidated*.
- A pull request states what was run, in which environment, and what was not run.

## Problems that belong upstream

Many dependencies are [animu-sphere](https://github.com/animu-sphere) projects. When KumiUSD finds a problem that belongs in one of them, file an issue in that project's repository instead of only working around it here:

- missing general UI or host features go to Kumihimo;
- renderer behavior goes to the renderer, such as Hydra Merlin;
- file format, schema and resolver behavior goes to the plugin.

Check for an existing issue first, confirm the problem at the pinned revision, and include the contents listed in [reporting upstream](docs/requirements/kumihimo-desktop.md#reporting-upstream). These repositories are public, so leave out private names and local paths. Behavior specific to KumiUSD stays here.
