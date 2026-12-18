# Releasing

Both packages share one version. The [Release workflow](../.github/workflows/release.yml)
publishes them to npm, then creates the release commit, the tag and the GitHub
release. No npm token is stored in GitHub: npm trusts the workflow file.

| Start | Version |
| --- | --- |
| Merge to `main` | Read from the commits since the last tag: `fix:` and `perf:` make a patch, `feat:` makes a minor. With only other commit types, nothing is released |
| **Actions → Release → Run workflow** | `auto` (as above), `patch`, `minor` or `major`; optionally as an `alpha`, `beta` or `rc` prerelease under that npm tag |

A breaking change (`feat!:` or `BREAKING CHANGE:`) is never released by a merge.
Run the workflow by hand and choose the increment.

The workflow first runs all CI checks, with the native iOS and Android builds.
CI does not run the Harness tests: run them on iOS and Android before you merge a
native change. If you squash pull requests, the title decides the version.

## Set up npm once

The owner of the npm packages runs this in a terminal, from a clean checkout:

```bash
bun install --frozen-lockfile
./scripts/setup-npm-release.sh
```

It creates the `npm` environment on GitHub, publishes the first version of a
package that is not on npm yet, and tells npm to trust the workflow for each
package. npm asks for the second factor. Run it again after you add a package.

A package is released only if it has a `.release-it.json` file. Also add its
`package.json` to the root `.release-it.json`.

## Preview

```bash
bun run package:check
./scripts/next-version.sh
bun run release "$(./scripts/next-version.sh minor)" --ci --npm.skipChecks --dry-run
```

`next-version.sh` prints the version of the next automatic release, or the reason
why there is none.

## Verify

```bash
npm view react-native-nitro-filetoolkit dist-tags
npm view react-native-nitro-media-meta dist-tags
```

Install the published version in a new development build before you announce it.

## Failed releases

If only some packages were published, run the workflow again with the same
choice. It skips the packages that npm already has in that version.

Do not overwrite a published npm version. Fix the cause and publish a new patch
version. If npm publication did not occur, remove only a local/unpushed release
tag after verifying its exact target. If the tag or GitHub release was already
pushed, preserve history and publish a corrective patch instead.
