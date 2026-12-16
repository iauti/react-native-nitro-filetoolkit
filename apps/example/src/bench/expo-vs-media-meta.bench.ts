/**
 * Expo SDK modules vs react-native-nitro-media-meta, for each metadata read an
 * app does with Expo today:
 * - video file: `expo-video` player until `sourceLoad` vs `MediaMeta.inspect`
 * - image file: `expo-image` `Image.loadAsync` and react-native-compressor `getImageMetaData`
 *   vs `MediaMeta.inspect`
 * - library asset: `expo-media-library` `Asset` getters vs `MediaMeta.inspectLibraryAsset`
 * Writes results to documents/bench-expo-results.json.
 *
 * Run with `bun run bench -- --harnessRunner <ios|android> src/bench/expo-vs-media-meta.bench.ts`.
 * Grant library access first (iOS: `xcrun simctl privacy <udid> grant photos <bundle id>`;
 * Android: `adb shell pm grant <package> android.permission.READ_MEDIA_IMAGES` and `…READ_MEDIA_VIDEO`).
 *
 * The added library assets stay: both platforms ask the user before a delete, which
 * would block the run. Use a throwaway simulator or emulator.
 *
 * Optional large inputs: push `large.mp4` and `large.jpg` to `<temporary>/bench-input/`
 * (iOS `tmp/`, Android `cache/Temporary/` in the app container); their rows are skipped
 * when absent.
 */
import { File, Paths } from 'expo-file-system';
import { Image } from 'expo-image';
import { Asset, getPermissionsAsync } from 'expo-media-library';
import { createVideoPlayer, type SourceLoadEventPayload } from 'expo-video';
import { Platform } from 'react-native';
import { getImageMetaData } from 'react-native-compressor';
import { afterAll, beforeAll, describe, expect, it } from 'react-native-harness';
import { FileToolkit } from 'react-native-nitro-filetoolkit';
import { MediaMeta } from 'react-native-nitro-media-meta';

import { clipMp4Base64, photoJpegBase64 } from '../fixtures/media-fixtures';
import { bench, type BenchResult } from './benchmark';

const RUNS = 30;
const COLD_RUNS = 10;
/** expo-image keeps decoded images in memory and on disk; each timed run starts cold. */
const clearExpoImageCache = () => Promise.all([Image.clearMemoryCache(), Image.clearDiskCache()]);

const files = FileToolkit.getFileSystem();
const root = files.location('temporary', 'bench-expo');
const clip = files.location('temporary', 'bench-expo/clip.mp4');
const photo = files.location('temporary', 'bench-expo/photo.jpg');
const largeVideo = files.location('temporary', 'bench-input/large.mp4');
const largePhoto = files.location('temporary', 'bench-input/large.jpg');
const toPath = (uri: string) => decodeURIComponent(uri.replace('file://', ''));

const results: BenchResult[] = [];
const record = async (result: Promise<BenchResult>) => {
  results.push(await result);
};

async function writeBase64(destination: typeof clip, base64: string) {
  const bytes = Uint8Array.from(atob(base64), (c) => c.charCodeAt(0));
  const writer = await files.openWriter({
    destination,
    mode: 'replace',
    atomicity: 'preferred',
    createParentDirectories: true,
  });
  await writer.write(bytes.buffer);
  await writer.commit();
  writer.close();
}

/** What an Expo app does to learn a video file's duration and track sizes: load it into a player. */
async function expoVideoInfo(uri: string): Promise<SourceLoadEventPayload> {
  const player = createVideoPlayer(null);
  try {
    return await new Promise<SourceLoadEventPayload>((resolve, reject) => {
      player.addListener('sourceLoad', resolve);
      player.addListener('statusChange', ({ status, error }) => {
        if (status === 'error') reject(new Error(error?.message ?? 'expo-video failed to load'));
      });
      player.replaceAsync(uri).catch(reject);
    });
  } finally {
    player.release();
  }
}

/** What an Expo app does to learn an image file's size: load it. */
async function expoImageSize(uri: string) {
  const image = await Image.loadAsync(uri);
  const size = { width: image.width, height: image.height };
  image.release();
  return size;
}

/** The library fields `inspectLibraryAsset` returns, read through `expo-media-library`. */
async function expoAssetInfo(asset: Asset) {
  const [info, location] = await Promise.all([asset.getInfo(), asset.getLocation()]);
  return { ...info, location };
}

async function present(location: typeof clip) {
  return (await files.stat(location)) != null;
}

beforeAll(async () => {
  await writeBase64(clip, clipMp4Base64);
  await writeBase64(photo, photoJpegBase64);
});

afterAll(async () => {
  await files.remove({ location: root, recursive: true, missing: 'ignore' });
  const output = new File(Paths.document, 'bench-expo-results.json');
  output.write(JSON.stringify({ platform: Platform.OS, version: Platform.Version, results }, null, 2));
});

describe('video file: expo-video vs media-meta', () => {
  it('0.5 s clip', async () => {
    const [expo, meta] = [await expoVideoInfo(clip.uri), await MediaMeta.inspect(clip.uri)];
    expect(Math.round(expo.duration * 10)).toBe(Math.round((meta.durationMs ?? 0) / 100));
    await record(bench('video clip · expo-video', RUNS, () => expoVideoInfo(clip.uri)));
    await record(bench('video clip · media-meta', RUNS, () => MediaMeta.inspect(clip.uri)));
  });

  it('pushed large video, when present', async () => {
    if (!(await present(largeVideo))) return;
    await record(bench('video large · expo-video', RUNS, () => expoVideoInfo(largeVideo.uri)));
    await record(bench('video large · media-meta', RUNS, () => MediaMeta.inspect(largeVideo.uri)));
  });
});

describe('image file: expo-image and compressor vs media-meta', () => {
  it('16×8 photo', async () => {
    const [expo, meta] = [await expoImageSize(photo.uri), await MediaMeta.inspect(photo.uri)];
    // expo-image applies the EXIF rotation; media-meta reports the stored size plus the rotation.
    expect([expo.width, expo.height].sort((a, b) => a - b)).toEqual([meta.image?.width ?? 0, meta.image?.height ?? 0].sort((a, b) => a - b));
    await record(bench('image small · expo-image', RUNS, () => expoImageSize(photo.uri), clearExpoImageCache));
    await record(bench('image small · compressor', RUNS, () => getImageMetaData(toPath(photo.uri))));
    await record(bench('image small · media-meta', RUNS, () => MediaMeta.inspect(photo.uri)));
  });

  it('pushed large photo, when present', async () => {
    if (!(await present(largePhoto))) return;
    // A new copy per run and per reader: no reader gets a cached decode or warm page cache.
    const copies = (reader: string) =>
      Promise.all(
        Array.from({ length: COLD_RUNS }, async (_, run) => {
          const copy = files.location('temporary', `bench-expo/cold-${reader}-${run}.jpg`);
          await files.copy({
            source: largePhoto,
            destination: copy,
            collision: 'replace',
            atomicity: 'preferred',
            followSymbolicLinks: false,
          });
          return copy.uri;
        }),
      );
    const [expoCopies, compressorCopies, metaCopies] = await Promise.all([copies('expo'), copies('compressor'), copies('meta')]);
    await record(bench('image large cold · expo-image', COLD_RUNS, (run) => expoImageSize(expoCopies[run]!), clearExpoImageCache));
    await record(bench('image large cold · compressor', COLD_RUNS, (run) => getImageMetaData(toPath(compressorCopies[run]!))));
    await record(bench('image large cold · media-meta', COLD_RUNS, (run) => MediaMeta.inspect(metaCopies[run]!)));
    await record(bench('image large · expo-image', RUNS, () => expoImageSize(largePhoto.uri), clearExpoImageCache));
    await record(bench('image large · compressor', RUNS, () => getImageMetaData(toPath(largePhoto.uri))));
    await record(bench('image large · media-meta', RUNS, () => MediaMeta.inspect(largePhoto.uri)));
  });
});

describe('library asset: expo-media-library vs media-meta', () => {
  it('assets added from the clip and the large inputs', async () => {
    // Access is granted before the run (see the header): a permission prompt would block it.
    // Without the list, Android also checks audio access.
    expect(await getPermissionsAsync(false, ['photo', 'video'])).toMatchObject({ granted: true });
    const sources = [clip, largeVideo, largePhoto];
    for (const source of sources) {
      if (!(await present(source))) continue;
      const asset = await Asset.create(source.uri);
      const label = source === clip ? 'clip' : source === largeVideo ? 'large video' : 'large photo';
      const [expo, meta] = [await expoAssetInfo(asset), await MediaMeta.inspectLibraryAsset(asset.id)];
      expect(meta?.displayWidth).toBe(expo.width);
      await record(bench(`asset ${label} · expo-media-library`, RUNS, () => expoAssetInfo(asset)));
      await record(bench(`asset ${label} · media-meta`, RUNS, () => MediaMeta.inspectLibraryAsset(asset.id)));
    }
  });
});
