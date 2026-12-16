# Performance

[Documentation](README.md) · [Quick start](../README.md)

This page tells how a read works, what it costs, and how to measure it
yourself. For how other packages compare, see [Alternatives](ALTERNATIVES.md).

## How a read works

`inspect(uri)` does three things. It reads the file attributes (name, size,
modified date, type). It picks one reader from the type. It converts the
result to one `MediaInfo` struct. Nothing decodes pixels or audio samples.

| File type | Reader | When it returns nothing |
| --- | --- | --- |
| Image (JPEG, PNG, HEIC, WebP, …) | iOS: ImageIO header read. Android: `BitmapFactory` bounds plus `ExifInterface` | The image fields stay empty |
| Audio or video | Shared C++ reader: box headers and the `moov` box. It reads MP4, MOV, M4A and 3GP | iOS: AVFoundation. Android: `MediaMetadataRetriever` and `MediaExtractor`. MKV, WebM and MP3 always go here |
| Unknown | C++ reader, then the image reader, then the A/V reader | `kind: 'unknown'` |

### The C++ MP4/MOV reader

`cpp/IsoBmffReader.cpp` reads the top-level box headers until it finds
`moov`. Then it reads the `moov` box and nothing else. The `mdat` box (the
media samples) is skipped with one seek, so a 76 MB video costs the same as
a 0.5 s clip. The reader gets the duration, the track sizes and rotation,
the codec tags, the frame rate, the bit rate, the creation time and the
ISO 6709 location from `moov`.

The reader returns nothing when it is not sure. Examples are fragmented MP4
(`moof`), a damaged or truncated header, and a `moov` box larger than its
limit (256 MB). Then the platform reader runs, so the result is the same, only
slower. iOS and Android compile the same source, so both platforms return
the same values for the same file.

`tests/cpp/IsoBmffReaderTest.cpp` runs the reader with AddressSanitizer and
UndefinedBehaviorSanitizer on the fixtures and on damaged copies of them
(`bun run test:cpp`).

### Threads

- **iOS:** One hop to a concurrent queue (QoS `userInitiated`) reads the
  attributes and then the C++ reader or ImageIO. Only the fallback to
  AVFoundation makes a second hop, and AVFoundation loads asynchronously.
  Library reads (`inspectLibraryAsset`) run on one serial queue.
- **Android:** Every call runs on a pool of 4 threads.

`Promise.all` over a full gallery does not start one thread per file. The
reads queue on the pool.

## Measured times

All times are the median of 30 runs, in milliseconds, measured from
JavaScript. Each run waits for the Promise. "Cold" rows use a new copy of
the file for each run, so no reader gets a cached decode. These numbers
come from simulators and emulators on a shared development Mac, so treat
them as ratios, not as absolute device times.

- **iOS:** iPhone 16 Pro simulator, iOS 18.5, build with `-Os` for C++ and
  `-O` for Swift.
- **Android:** arm64 emulator, API 33, debug build.

### Video files

From `expo-vs-media-meta.bench.ts`:

| Read | iOS | Android |
| --- | ---: | ---: |
| `expo-video`: player until `sourceLoad`, 0.5 s clip | 17.6 | 15.6 |
| **media-meta `inspect`, 0.5 s clip** | **0.27** | **0.56** |
| `expo-video`, 76 MB video | 18.7 | 15.6 |
| **media-meta `inspect`, 76 MB video** | **0.27** | **0.42** |

From `fs-and-meta.bench.ts`, a separate run:

| Read | iOS | Android |
| --- | ---: | ---: |
| `react-native-compressor` `getVideoMetaData`, 0.5 s clip | 1.35 | 50.2 |
| **media-meta `inspect`, 0.5 s clip** | **0.67** | **2.61** |
| `react-native-compressor`, 76 MB video | 1.40 | 83.1 |
| **media-meta `inspect`, 76 MB video** | **0.88** | **5.97** |

Compare rows only within one table. The two runs had different load on the
machine.

### Image files

| Read | iOS | Android |
| --- | ---: | ---: |
| `expo-image` `Image.loadAsync`, 16×8 JPEG | 1.34 | 1.40 |
| `react-native-compressor` `getImageMetaData`, 16×8 JPEG | 1.11 | 1.91 |
| **media-meta `inspect`, 16×8 JPEG** | **0.70** | **2.63** |
| `expo-image`, 12 MP JPEG, cold | 73.6 | 82.8 |
| `react-native-compressor`, 12 MP JPEG, cold | 0.82 | 0.94 |
| **media-meta `inspect`, 12 MP JPEG, cold** | **0.51** | **0.39** |

`expo-image` decodes the full image to learn its size, so its cost grows
with the pixel count. The two header readers do not. On Android, the small
JPEG rows are within the emulator noise: media-meta measured between 1.3 and
3.1 ms over three runs.

### Library assets

| Read | iOS | Android |
| --- | ---: | ---: |
| `expo-media-library` `getInfo` + `getLocation`, clip | 5.05 | 3.03 |
| **media-meta `inspectLibraryAsset`, clip** | **4.91** | **5.10** |
| `expo-media-library`, 76 MB video | 7.22 | 3.89 |
| **media-meta, 76 MB video** | **4.53** | **4.46** |
| `expo-media-library`, 12 MP photo | 64.8 | 4.56 |
| **media-meta, 12 MP photo** | **4.35** | **4.52** |

Both packages query the same Photos or MediaStore row, so most rows are
level. On iOS, `getInfo` also returns a file URI. For a photo, it gets that
URI from `requestContentEditingInput` with network access allowed: Photos
prepares the full image, and downloads it first when it is in iCloud.
media-meta does not return a URI and reads only the library database.

## Run the benchmarks

The benchmarks are in `apps/example/src/bench/`. They write their results to
the app's documents folder (iOS `Documents/`, Android `files/`).

1. Build the example app. On iOS, measure an optimized build: a Debug build
   compiles the C++ reader without optimization.

   ```sh
   xcodebuild -workspace ios/NitroFileToolkitExample.xcworkspace \
     -scheme NitroFileToolkitExample -configuration Debug \
     -sdk iphonesimulator -destination 'generic/platform=iOS Simulator' \
     GCC_OPTIMIZATION_LEVEL=s SWIFT_OPTIMIZATION_LEVEL=-O \
     SWIFT_COMPILATION_MODE=wholemodule build
   ```

2. Optional: put a large video and a large photo at
   `<temporary>/bench-input/large.mp4` and `large.jpg` (iOS `tmp/`, Android
   `cache/Temporary/` in the app container). Their rows are skipped when the
   files are absent.
3. Give library access before the run, because a permission prompt blocks
   it. See the header of `expo-vs-media-meta.bench.ts`.
4. Run one file:

   ```sh
   cd apps/example
   bun run bench -- --harnessRunner ios src/bench/expo-vs-media-meta.bench.ts
   bun run bench -- --harnessRunner ios src/bench/fs-and-meta.bench.ts
   ```

The library benchmark adds assets to the Photos library or MediaStore and
does not delete them, because both platforms ask the user before a delete.
Use a simulator or emulator that you can erase.
