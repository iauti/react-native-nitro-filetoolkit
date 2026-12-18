# React Native Nitro Toolkit

[![CI](https://github.com/iauti/react-native-nitro-toolkit/actions/workflows/ci.yml/badge.svg)](https://github.com/iauti/react-native-nitro-toolkit/actions/workflows/ci.yml)
[![MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

Native packages for working with files and media in React Native on **iOS and
Android**, built with [Nitro Modules](https://nitro.margelo.com/). Each package
installs on its own, so an app links only the native code that it uses.

## Packages

| Package | Use it to | npm |
| --- | --- | --- |
| [react-native-nitro-filetoolkit](packages/react-native-nitro-filetoolkit/README.md) | Read, write, stream, hash, copy and import local files, with explicit overwrite and failure policies | [![npm](https://img.shields.io/npm/v/react-native-nitro-filetoolkit.svg)](https://www.npmjs.com/package/react-native-nitro-filetoolkit) |
| [react-native-nitro-media-meta](packages/react-native-nitro-media-meta/README.md) | Read the metadata of photos, videos and audio: size, duration, codecs, rotation, capture date and location | [![npm](https://img.shields.io/npm/v/react-native-nitro-media-meta.svg)](https://www.npmjs.com/package/react-native-nitro-media-meta) |

### Files

```ts
import { FileToolkit } from 'react-native-nitro-filetoolkit'

const files = FileToolkit.getFileSystem()
const note = files.location('documents', 'notes/hello.txt')

await files.writeText({
  destination: note,
  text: 'Hello from Nitro',
  encoding: 'utf-8',
  mode: 'replace',
  atomicity: 'required',
  createParentDirectories: true,
})
```

[Install and first steps](packages/react-native-nitro-filetoolkit/README.md#install) ·
[Recipes](docs/RECIPES.md) ·
[API](docs/API.md) ·
[Alternatives](docs/ALTERNATIVES.md) ·
[All guides](docs/README.md)

### Media metadata

```ts
import { MediaMeta } from 'react-native-nitro-media-meta'

const info = await MediaMeta.inspect('file:///path/to/clip.mov')
info.durationMs // 12480
info.video // { width: 1920, height: 1080, rotationDegrees: 90, codec: 'hevc', … }
```

It reads the file header and does not decode the media.

[Quick start](packages/react-native-nitro-media-meta/README.md) ·
[Recipes](packages/react-native-nitro-media-meta/docs/RECIPES.md) ·
[API](packages/react-native-nitro-media-meta/docs/API.md) ·
[Performance](packages/react-native-nitro-media-meta/docs/PERFORMANCE.md) ·
[All guides](packages/react-native-nitro-media-meta/docs/README.md)

## Requirements

- React Native with the New Architecture. Expo apps need a development build;
  Expo Go and web are not supported.
- `react-native-nitro-modules >=0.37.1 <0.38.0`.
- The repository is tested with React Native **0.86.3**, Expo **57.0.20** and
  Nitro Modules **0.37.1**. Other versions can work, but are not tested here.

Rebuild the native app after you install a package. A Metro reload cannot add
native code.

## Repository

| Path | Contents |
| --- | --- |
| `packages/` | The two packages |
| `docs/` | Guides for the file toolkit, and the [release process](docs/RELEASING.md) |
| [`apps/example`](apps/example/README.md) | Expo app with a filesystem playground, native tests and benchmarks for both packages |

```bash
bun install --frozen-lockfile
bun run specs
bun run --cwd apps/example ios
# Or: bun run --cwd apps/example android
```

A change to a package ships with a changeset (`bun run changeset`). The packages
share one version and are published to npm with trusted publishing; see
[Releasing](docs/RELEASING.md).

Missing compared with `rn-file-toolkit`, the library that this project started
from: downloads, uploads, ZIP, sharing, saving to Photos and cookies. See the
[full list](docs/MIGRATION.md#what-rn-file-toolkit-has-that-this-toolkit-does-not).

Read [Contributing](CONTRIBUTING.md) before you open a pull request. Report
security problems as described in [Security](SECURITY.md), not in a public issue.

This repository was named `react-native-nitro-filetoolkit` before it held more
than one package. The npm package of that name did not change.

## License

MIT © IAUTI Labs
