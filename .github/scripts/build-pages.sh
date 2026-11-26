#!/bin/bash
# Copyright 2026 ETH Zurich and University of Bologna
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#
# SPDX-License-Identifier: Apache-2.0

set -euo pipefail

site_dir=$(realpath -m "${1:?Usage: build-pages.sh SITE_DIRECTORY}")
git show-ref --verify --quiet refs/remotes/origin/main
mkdir -- "$site_dir"

versions=(main)
if git show-ref --verify --quiet refs/remotes/origin/devel; then
  versions+=(devel)
fi
tags=$(git tag --list --sort=-version:refname)
while IFS= read -r tag; do
  if [[ $tag =~ ^v[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    versions+=("$tag")
  fi
done <<<"$tags"
export MXPLORE_DOCS_VERSIONS="${versions[*]}"

scratch=$(mktemp -d "${RUNNER_TEMP:-/tmp}/mxplore-docs.XXXXXXXX")
for version in "${versions[@]}"; do
  case "$version" in
  main)
    ref=refs/remotes/origin/main
    destination=$site_dir
    ;;
  devel)
    ref=refs/remotes/origin/devel
    destination=$site_dir/branch/devel
    ;;
  *)
    ref=refs/tags/$version
    destination=$site_dir/tag/$version
    ;;
  esac

  source=$scratch/$version
  mkdir -- "$source"
  git archive "$ref" | tar -x -C "$source"
  MXPLORE_DOCS_VERSION="$version" sphinx-build -W -d "$source/doctrees" "$source/docs" "$destination"
done
