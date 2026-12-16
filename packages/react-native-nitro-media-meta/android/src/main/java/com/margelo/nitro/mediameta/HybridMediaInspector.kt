package com.margelo.nitro.mediameta

import android.content.Context
import com.margelo.nitro.NitroModules
import com.margelo.nitro.core.Promise
import java.util.concurrent.Executors

class HybridMediaInspector : HybridMediaInspectorSpec() {
  override fun inspect(uri: String): Promise<MediaInfo> = Promise.onExecutor(ioExecutor) {
    val source = MediaSource.parse(uri, requireContext())
    val attributes = source.attributes()
    val details = MediaDetails.read(source, attributes.mimeType)
    MediaInfo(
      uri = uri,
      name = attributes.name,
      mimeType = attributes.mimeType,
      byteSize = attributes.byteSize?.toDouble(),
      modifiedAt = attributes.modifiedAt,
      kind = details.kind,
      capturedAt = details.capturedAt,
      location = details.location,
      durationMs = details.durationMs,
      bitRate = details.bitRate,
      image = details.image,
      video = details.video,
      audio = details.audio,
      tags = details.tags,
    )
  }

  override fun inspectLibraryAsset(id: String): Promise<LibraryAssetInfo?> = Promise.onExecutor(ioExecutor) {
    LibraryAssetReader.read(id, requireContext())
  }

  private fun requireContext(): Context = NitroModules.applicationContext
    ?: throw MediaMetaException.unavailable("React application context is not ready")

  private companion object {
    // ponytail: fixed pool bounds threads and open descriptors for `Promise.all` over a gallery;
    // raise it if a batch is I/O-bound on fast storage.
    const val MAX_CONCURRENT_READS = 4
    val ioExecutor = Executors.newFixedThreadPool(MAX_CONCURRENT_READS)
  }
}
