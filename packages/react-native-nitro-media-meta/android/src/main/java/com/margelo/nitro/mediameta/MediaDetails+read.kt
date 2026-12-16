package com.margelo.nitro.mediameta

/** Picks the reader from the MIME type; unknown types try the image reader, then the A/V reader. */
internal fun MediaDetails.Companion.read(source: MediaSource, mimeType: String?): MediaDetails =
  when (MediaKind.fromMime(mimeType)) {
    MediaKind.IMAGE -> ImageMetadataReader.read(source) ?: MediaDetails()
    MediaKind.VIDEO, MediaKind.AUDIO -> AvMetadataReader.read(source)
    MediaKind.UNKNOWN -> ImageMetadataReader.read(source)
      ?: try {
        AvMetadataReader.read(source)
      } catch (_: MediaMetaException) {
        MediaDetails()
      }
  }
