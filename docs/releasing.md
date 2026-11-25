# Release Guide

This guide explains how to prepare and publish an MXplore release. Development happens on
`devel`; `main` holds releases, each tagged `vX.Y.Z`.

1. **Update the changelog.** In `CHANGELOG.md`, rename the `Unreleased` section to the new version
   and add the release date.
2. **Bump the version** in `project(mxplore VERSION X.Y.Z)` in `CMakeLists.txt` and in the
   `MXPLORE_VERSION_*` macros in `include/mxplore/common.h`. `test_format` fails if the two
   disagree.
3. **Add the version to the docs.** Append `['vX.Y.Z', docs_url + '/tag/vX.Y.Z']` to the
   `versions` list in `docs/conf.py`.
4. **Verify locally.**
   ```sh
   pre-commit run --all-files
   cmake -S . -B build && cmake --build build -j && ctest --test-dir build
   sphinx-build docs docs/_build
   ```
5. **Merge and tag.** Open a pull request from `devel` to `main`. Once it is merged, tag the merge
   commit and push the tag:
   ```sh
   git tag vX.Y.Z && git push origin vX.Y.Z
   ```
   CI runs the tests on the tag and publishes its documentation under `/tag/vX.Y.Z`.
