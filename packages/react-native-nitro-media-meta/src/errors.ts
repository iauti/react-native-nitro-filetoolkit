/** The code in brackets in every error message this package rejects with. */
export type MediaMetaErrorCode =
  | 'invalid-uri'
  | 'not-found'
  | 'permission'
  | 'unreadable'
  | 'unavailable'

// Not anchored: platforms may prefix the message with the native exception's type.
const ERROR_CODE_PATTERN =
  /\[media-meta\/(invalid-uri|not-found|permission|unreadable|unavailable)\]/

/** Returns the `MediaMetaErrorCode` of an error from this package, or `undefined` for any other value. */
export function getMediaMetaErrorCode(
  error: unknown
): MediaMetaErrorCode | undefined {
  const message = error instanceof Error ? error.message : undefined
  return message?.match(ERROR_CODE_PATTERN)?.[1] as
    | MediaMetaErrorCode
    | undefined
}
