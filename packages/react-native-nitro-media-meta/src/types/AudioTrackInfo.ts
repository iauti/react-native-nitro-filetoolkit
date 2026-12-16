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
  /**
   * The raw codec identifier, when the track's format could be read. For MP4,
   * MOV, M4A and 3GP files it is the sample-entry code on both platforms (`mp4a`).
   * Other files give a Core Audio FourCC on iOS (`.mp3`) and a MIME type on
   * Android (`audio/mpeg`).
   */
  readonly codecTag?: string
}
