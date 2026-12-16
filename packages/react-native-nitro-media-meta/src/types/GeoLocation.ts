/**
 * Where a photo or video was captured, in WGS 84 degrees.
 *
 * @see `MediaInfo.location`
 */
export interface GeoLocation {
  readonly latitude: number
  readonly longitude: number
  /** Metres above sea level, when recorded. */
  readonly altitude?: number
}
