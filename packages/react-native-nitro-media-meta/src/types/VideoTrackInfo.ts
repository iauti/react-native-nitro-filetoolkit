import type { VideoCodec } from './VideoCodec'

/**
 * The first video track of a media file.
 *
 * @see `MediaInfo.video`
 */
export interface VideoTrackInfo {
  /** Encoded width in pixels, before {@linkcode VideoTrackInfo.rotationDegrees} is applied. */
  readonly width: number
  /** Encoded height in pixels, before {@linkcode VideoTrackInfo.rotationDegrees} is applied. */
  readonly height: number
  /** Clockwise rotation (0, 90, 180 or 270) the container asks for on display. */
  readonly rotationDegrees: number
  /** Nominal frames per second, when the container states or implies it. */
  readonly frameRate?: number
  readonly codec: VideoCodec
  /** The platform's raw codec identifier, when the track's format could be read: a FourCC on iOS (`hvc1`), a MIME type on Android (`video/hevc`). */
  readonly codecTag?: string
}
