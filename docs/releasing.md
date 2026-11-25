# Release guide

Prepare releases on `devel`. Merge them into `main` and tag them `vX.Y.Z`.

## Set up the GitHub repository

For the first publication, confirm the source and test fixtures are cleared for public
distribution, set the GitHub repository as `origin`, and publish `main` and `devel`.

In the repository's Pages settings, select **GitHub Actions** as the source. Allow `main`,
`devel`, and `v*` tags to deploy to the `github-pages` environment. Run the documentation
workflow from `main` after configuring Pages and open the published site to verify it.

## Cut a release

1. **Update the changelog.** Rename the `Unreleased` section in `CHANGELOG.md` to the new version
   and add the release date.
2. **Match the version** in `project(mxplore VERSION X.Y.Z)` in `CMakeLists.txt` and the
   `MXPLORE_VERSION_*` macros in `include/mxplore/common.h`. `test_format` checks that they agree.
3. **Verify locally.** Set up the virtual environment as described in [Contributing](contributing.md).
   ```sh
   .venv/bin/pre-commit run --all-files
   cmake -S . -B build
   cmake --build build -j
   (cd build && ctest --output-on-failure)
   .venv/bin/sphinx-build -W docs docs/_build
   ```
4. **Merge and tag.** Open a pull request from `devel` to `main`. Wait for CI, merge, and check
   that `main` is green. Tag the verified commit on `main` and push the tag.
   ```sh
   git tag -a vX.Y.Z -m "MXplore vX.Y.Z"
   git push origin vX.Y.Z
   ```
5. **Publish the GitHub release.** Check the tag's CI and docs at `/tag/vX.Y.Z`. The version
   selector includes published tags automatically. Use the changelog entry as the release notes.
