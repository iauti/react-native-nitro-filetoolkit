#!/usr/bin/env bash

set -euo pipefail

ensure_github_token() {
  if [[ -n "${GITHUB_TOKEN:-}" ]]; then
    export GITHUB_TOKEN
    return
  fi
  if [[ -n "${GH_TOKEN:-}" ]]; then
    export GITHUB_TOKEN="$GH_TOKEN"
    return
  fi
  if command -v gh >/dev/null 2>&1; then
    if GITHUB_TOKEN="$(gh auth token 2>/dev/null)" && [[ -n "$GITHUB_TOKEN" ]]; then
      export GITHUB_TOKEN
      return
    fi
  fi
  echo "GitHub authentication required: set GITHUB_TOKEN or GH_TOKEN, or run gh auth login." >&2
  exit 1
}

ensure_github_token

echo "Running release quality checks..."
bun run check:ci

for pkg in packages/*; do
  # A package opts in to publication with its own .release-it.json.
  [[ -f "$pkg/.release-it.json" ]] || continue
  # A second run after a partial failure skips the packages that npm already has.
  name="$(sed -n 's/^  "name": "\(.*\)",$/\1/p' "$pkg/package.json")"
  if [[ "${1:-}" =~ ^[0-9]+\. ]] && npm view "$name@$1" version 2>/dev/null | grep -q .; then
    echo "$name@$1 is already on npm."
    continue
  fi
  echo "Releasing $pkg..."
  (cd "$pkg" && bun release "$@")
done

echo "Creating workspace release..."
bun run release-it "$@"
