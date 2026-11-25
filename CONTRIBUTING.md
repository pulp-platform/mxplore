# Contribution Guide

We encourage submitting issues and pull requests against the `devel` branch.

## Overview

- New features are accepted only through pull requests against `devel`. Please rebase your work
  on `devel` before you submit it.
- We encourage early draft pull requests, labelled "DRAFT:", to keep development transparent.
- If a pull request addresses an issue, reference it in the description.
- A bug fix comes with a regression test for the case it fixes.
- A new hardware model follows the rules in [Hardware Models](docs/models.md): semantics from the
  RTL, a page with the validation record, zero mismatches, and RTL vectors in `tests/data/`.

## Changelog

Every pull request adds a short entry to the `Unreleased` section of `CHANGELOG.md`, under Added,
Changed, Fixed or Removed, and its title and link to the list of pull requests:

```
## Unreleased (Planned Release Target: vX.Y.Z)

### List of Pull Requests
- Add the MXCore hardware model [#12](https://github.com/<org>/mxplore/pull/12)

### Added
- MXCore hardware model, validated against RTL simulation
```

## Style guide

We use [pre-commit](https://pre-commit.com) to keep the style consistent: `clang-format` (Google
style, 120 columns) for C and C++, `yapf` and `isort` for Python, `shfmt` for shell scripts and
`yamllint` for YAML. Comments are at most one line and only where needed. Every public API
declaration has a one-line `///` doc comment, which the API reference shows.

Install the tools and the git hook, which runs before each push:

```sh
pip install -r requirements-dev.txt
pre-commit install --hook-type pre-push
```

You can also run all checks by hand:

```sh
pre-commit run --all-files
```

## Documentation

The documentation in `docs/` is built with Sphinx. The API reference is generated from the
headers and needs doxygen; if it is not on your `PATH`, point `DOXYGEN` to it:

```sh
sphinx-build docs docs/_build
DOXYGEN=/path/to/doxygen sphinx-build docs docs/_build
```

## Licensing

Contributions are accepted only under the Apache License 2.0. Every file needs SPDX license
headers (`SPDX-FileCopyrightText` and `SPDX-License-Identifier`). Files that cannot carry a header,
such as Markdown pages, test data and images, are covered by `REUSE.toml`. The
[reuse tool](https://github.com/fsfe/reuse-tool) checks this, and `reuse annotate` adds headers.
