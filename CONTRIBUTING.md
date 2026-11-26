# Contributing

## Open a pull request

- Rebase your work on `devel` and open your pull request against that branch.
- Open a draft pull request with a `DRAFT:` title prefix if you want early feedback.
- If a pull request addresses an issue, reference it in the description.
- Include a regression test for bug fixes.
- For a new [hardware model](docs/models.md), use the RTL or a written datapath specification.
  Document the RTL revision, supported behavior, and testbench. Check that the model matches the
  RTL vectors within that scope and add the vectors to `tests/data/` for regression testing.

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

## Formatting and checks

The [pre-commit](https://pre-commit.com) hooks format C and C++ with `clang-format` (Google style,
120 columns), Python with `yapf` and `isort`, and shell scripts with `shfmt`. They check YAML
with `yamllint`. Keep comments to one line and add a `///` comment to each public API declaration.

Use Python 3.11 or newer to install the tools in a virtual environment. The Git hook runs before
each push:

```sh
python3.11 -m venv .venv
.venv/bin/python -m pip install -r requirements-dev.txt
.venv/bin/pre-commit install --hook-type pre-push
```

You can also run all checks by hand:

```sh
.venv/bin/pre-commit run --all-files
```

## Documentation

Install Doxygen to generate the API reference, then build the HTML with Sphinx from the same
virtual environment:

```sh
.venv/bin/sphinx-build docs docs/_build
```

Open `docs/_build/index.html`. If Doxygen is outside your `PATH`, set `DOXYGEN` to its executable.

## Licensing

Contributions are accepted only under the Apache License 2.0. Every file starts with the license
header of the existing sources: a copyright line, the Apache License 2.0 notice and an
`SPDX-License-Identifier` line. Files that cannot carry a header, such as Markdown pages, test data
and images, are covered by `REUSE.toml`. The [reuse tool](https://github.com/fsfe/reuse-tool)
checks this.
