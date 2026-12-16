import type { AudioCodec } from './AudioCodec'

/**
 * The first audio track of a media file.
 *
 * @see `MediaInfo.audio`
 */
export interface AudioTrackInfo {
  readonly sampleRate?: number
  readonly channelCount?: number
  readonly codec: AudioCodec
  /** The platform's raw codec identifier, when the track's format could be read: a FourCC on iOS (`aac `), a MIME type on Android (`audio/mp4a-latm`). */
  readonly codecTag?: string
}
