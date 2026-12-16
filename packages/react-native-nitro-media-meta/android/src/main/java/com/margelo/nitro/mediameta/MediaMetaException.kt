package com.margelo.nitro.mediameta

/** Error codes shared with iOS and the TS `MediaMetaErrorCode` type. */
internal enum class MediaMetaErrorCode(val wire: String) {
  INVALID_URI("invalid-uri"),
  NOT_FOUND("not-found"),
  PERMISSION("permission"),
  UNREADABLE("unreadable"),
  UNAVAILABLE("unavailable"),
}

internal class MediaMetaException(
  code: MediaMetaErrorCode,
  detail: String,
  cause: Throwable? = null,
) : RuntimeException("[$ERROR_PREFIX/${code.wire}] $detail", cause) {
  companion object {
    private const val ERROR_PREFIX = "media-meta"

    fun invalidUri(detail: String) = MediaMetaException(MediaMetaErrorCode.INVALID_URI, detail)

    fun notFound(detail: String, cause: Throwable? = null) =
      MediaMetaException(MediaMetaErrorCode.NOT_FOUND, detail, cause)

    fun permission(detail: String, cause: Throwable? = null) =
      MediaMetaException(MediaMetaErrorCode.PERMISSION, detail, cause)

    fun unreadable(detail: String, cause: Throwable? = null) =
      MediaMetaException(MediaMetaErrorCode.UNREADABLE, detail, cause)

    fun unavailable(detail: String) = MediaMetaException(MediaMetaErrorCode.UNAVAILABLE, detail)
  }
}
