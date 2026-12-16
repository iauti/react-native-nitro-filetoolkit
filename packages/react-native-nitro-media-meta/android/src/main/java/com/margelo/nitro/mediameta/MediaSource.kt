package com.margelo.nitro.mediameta

import android.Manifest
import android.content.ContentResolver
import android.content.Context
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.ParcelFileDescriptor
import android.provider.DocumentsContract
import android.provider.MediaStore
import android.provider.OpenableColumns
import java.io.File
import java.io.FileNotFoundException
import java.time.Instant

/** A `file://` path or `content://` URI that metadata is read from. */
internal class MediaSource private constructor(
  private val context: Context,
  private val uri: Uri,
  private val file: File?,
) {
  private val resolver: ContentResolver = context.contentResolver

  fun attributes(): SourceAttributes = if (file != null) fileAttributes(file) else contentAttributes()

  /**
   * Opens a fresh read-only descriptor; each reader gets its own so offsets never clash.
   * ponytail: an unknown type can open the source up to four times (bounds, EXIF,
   * retriever, extractor); share one descriptor if a slow provider makes that costly.
   */
  fun open(): ParcelFileDescriptor = try {
    if (file != null) {
      ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY)
    } else {
      openContent()
    }
  } catch (error: FileNotFoundException) {
    throw MediaMetaException.notFound(uri.toString(), error)
  } catch (error: SecurityException) {
    throw MediaMetaException.permission("no read access to $uri", error)
  }

  private fun openContent(): ParcelFileDescriptor {
    originalUri()?.let { original ->
      try {
        resolver.openFileDescriptor(original, READ_ONLY_MODE)?.let { return it }
      } catch (_: SecurityException) {
        // Fall through to the redacted copy.
      } catch (_: UnsupportedOperationException) {
        // Fall through to the redacted copy.
      }
    }
    return resolver.openFileDescriptor(uri, READ_ONLY_MODE)
      ?: throw MediaMetaException.unreadable("provider returned no descriptor for $uri")
  }

  /**
   * MediaStore strips GPS from EXIF unless the app holds ACCESS_MEDIA_LOCATION
   * and asks for the original. Photo picker URIs do not support it.
   */
  private fun originalUri(): Uri? {
    if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q) return null
    if (uri.authority != MediaStore.AUTHORITY) return null
    if (uri.pathSegments.firstOrNull()?.startsWith(PICKER_PATH_PREFIX) == true) return null
    val granted = context.checkSelfPermission(Manifest.permission.ACCESS_MEDIA_LOCATION) ==
      PackageManager.PERMISSION_GRANTED
    return if (granted) MediaStore.setRequireOriginal(uri) else null
  }

  private fun fileAttributes(file: File): SourceAttributes {
    if (!file.exists()) throw MediaMetaException.notFound(file.path)
    if (!file.isFile) throw MediaMetaException.unreadable("not a regular file: ${file.path}")
    return SourceAttributes(
      name = file.name,
      byteSize = file.length(),
      // `lastModified()` returns 0 when the time cannot be read.
      modifiedAt = file.lastModified().takeIf { it > 0 }?.let(Instant::ofEpochMilli),
      mimeType = mimeTypeFromFileName(file.name),
    )
  }

  private fun contentAttributes(): SourceAttributes {
    val cursor = try {
      resolver.query(uri, null, null, null, null)
    } catch (error: SecurityException) {
      throw MediaMetaException.permission("no read access to $uri", error)
    } catch (error: IllegalArgumentException) {
      throw MediaMetaException.notFound(uri.toString(), error)
    }
    cursor?.use {
      if (!it.moveToFirst()) throw MediaMetaException.notFound(uri.toString())
      val name = it.optionalString(OpenableColumns.DISPLAY_NAME)
      val modifiedAt = it.optionalLong(DocumentsContract.Document.COLUMN_LAST_MODIFIED)?.let(Instant::ofEpochMilli)
        ?: it.optionalLong(MediaStore.MediaColumns.DATE_MODIFIED)?.let(Instant::ofEpochSecond)
      return SourceAttributes(
        name = name,
        byteSize = it.optionalLong(OpenableColumns.SIZE),
        modifiedAt = modifiedAt,
        mimeType = resolver.getType(uri) ?: name?.let(::mimeTypeFromFileName),
      )
    }
    // ponytail: provider without a metadata row; the readers still try the bytes.
    return SourceAttributes(name = uri.lastPathSegment, byteSize = null, modifiedAt = null, mimeType = resolver.getType(uri))
  }

  companion object {
    private const val READ_ONLY_MODE = "r"

    /** Photo picker URIs look like `content://media/picker/0/…` (or `picker_get_content`). */
    const val PICKER_PATH_PREFIX = "picker"

    fun parse(value: String, context: Context): MediaSource {
      if (value.startsWith("/")) return MediaSource(context, Uri.fromFile(File(value)), File(value))
      val uri = Uri.parse(value)
      return when (uri.scheme) {
        ContentResolver.SCHEME_FILE -> {
          val path = uri.path ?: throw MediaMetaException.invalidUri("file URI has no path: $value")
          MediaSource(context, uri, File(path))
        }
        ContentResolver.SCHEME_CONTENT -> MediaSource(context, uri, null)
        else -> throw MediaMetaException.invalidUri("only file://, content:// and absolute paths are accepted")
      }
    }
  }
}
