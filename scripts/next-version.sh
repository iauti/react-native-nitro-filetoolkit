#!/usr/bin/env bash

# Prints the version to release, or nothing when there is nothing to release.
#
#   scripts/next-version.sh [auto|patch|minor|major] [none|alpha|beta|rc]
#
# "auto" reads the conventional commits since the last tag. Only feat, fix, perf
# and breaking changes start a release. A new major version needs "major".

set -euo pipefail

increment="${1:-auto}"
prerelease="${2:-none}"
release_it="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)/node_modules/.bin/release-it"

arguments=()
if [[ "$increment" == auto ]]; then
  last_tag="$(git describe --tags --abbrev=0 --match 'v*')"
  subjects="$(git log "$last_tag..HEAD" --format=%s)"
  bodies="$(git log "$last_tag..HEAD" --format=%b)"
  if grep -qE '^[a-z]+(\([^)]*\))?!:' <<<"$subjects" || grep -qE '^BREAKING[ -]CHANGE:' <<<"$bodies"; then
    echo "Breaking change since $last_tag: run the Release workflow by hand and choose the increment." >&2
    exit 0
  fi
  if ! grep -qE '^(feat|fix|perf)(\([^)]*\))?:' <<<"$subjects"; then
    echo "No feat, fix or perf commit since $last_tag." >&2
    exit 0
  fi
else
  arguments+=("$increment")
fi
if [[ "$prerelease" != none ]]; then
  arguments+=("--preRelease=$prerelease")
fi

version="$("$release_it" ${arguments[@]+"${arguments[@]}"} --release-version --ci --no-git.requireUpstream --no-github.release | tail -1)"
if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+(-[0-9a-z.]+)?$ ]]; then
  echo "release-it did not return a version: $version" >&2
  exit 1
fi
echo "$version"
