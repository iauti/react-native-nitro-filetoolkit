/**
 * Descriptive text embedded in the file: music tags (ID3, iTunes, QuickTime
 * user data) and the capturing device from EXIF or QuickTime metadata.
 *
 * Every field is optional because most files carry only a few of them.
 *
 * @see `MediaInfo.tags`
 */
export interface MediaTags {
  readonly title?: string
  readonly artist?: string
  readonly album?: string
  /** Camera or phone manufacturer, such as `Apple`. */
  readonly make?: string
  /** Camera or phone model, such as `iPhone 15 Pro`. */
  readonly model?: string
  /** Software that wrote the file, such as an OS version or an editor. */
  readonly software?: string
}
