# Release

A release is made by pushing a tag. The [workflow](../../.github/workflows/release.yml) then builds the [package](build.md#package) on a GitHub-hosted runner, runs the tests that need no GPU, starts the programs in the package without drawing, and publishes a GitHub release with the zip and its SHA-256.

The runner has no GPU, so check on a computer with one that the package draws, before tagging.

## Steps

1. In a pull request:
   - set the version in [`VERSION`](../../VERSION) and [`openstrata.toml`](../../openstrata.toml), as `MAJOR.MINOR.PATCH`. CMake stops if they differ;
   - write the release notes, `docs/releases/v<version>.md`, with the known defects, and list the page in the [index](../README.md). They become the text of the GitHub release, so use full URLs in them.
2. After merging, run the workflow by hand on `main`. This is a dry run, which makes the package without publishing and takes about 20 minutes:

   ```powershell
   gh workflow run release.yml --ref main
   gh run download <run ID> --name package --dir <directory>
   ```

3. Check that package on a computer with a GPU and a build of the same commit, then record the result in the [support matrix](../reference/support-matrix.md#package):

   ```powershell
   python packaging/check.py <empty directory> <directory>/KumiUSD-<version>-windows-x64.zip
   ```

4. Tag the same commit. This publishes:

   ```powershell
   git tag -a v<version> -m "KumiUSD <version>" <commit>
   git push origin v<version>
   ```

The workflow refuses a tag that does not match `VERSION` or has no release notes. The published package is built again from the tagged commit, so it is not the same file as the one checked.

If a run fails before publishing, because of the network for example, run its failed jobs again. If the source has to change, use a new version once the release was published.

Pull requests do not run this workflow, only the [CI workflow](build.md#tests), which makes no package. After changing how the package is made, start a dry run on the branch: `gh workflow run release.yml --ref <branch>`.
