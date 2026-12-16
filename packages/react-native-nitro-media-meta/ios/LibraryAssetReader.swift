import Photos
import UniformTypeIdentifiers

/// Reads a `PHAsset` row from the Photos database; the asset's file is never opened.
enum LibraryAssetReader {
  private static let millisPerSecond = 1000.0

  /// The rendered file of an edited asset first, then the original: the asset's
  /// dimensions and duration describe the current (edited) version.
  private static let resourcePriority: [PHAssetResourceType] = [
    .fullSizePhoto, .fullSizeVideo, .photo, .video, .audio,
  ]

  static func read(localIdentifier: String) throws -> LibraryAssetInfo? {
    let status = PHPhotoLibrary.authorizationStatus(for: .readWrite)
    guard status == .authorized || status == .limited else {
      throw MediaMetaError.permission("photo library access is not granted")
    }
    guard let asset = PHAsset.fetchAssets(withLocalIdentifiers: [localIdentifier], options: nil).firstObject else {
      return nil
    }
    let resource = primaryResource(of: asset)
    let hasDuration = asset.mediaType == .video || asset.mediaType == .audio
    return LibraryAssetInfo(
      id: localIdentifier,
      kind: MediaKind.fromPHAssetMediaType(asset.mediaType),
      name: resource?.originalFilename,
      mimeType: resource.flatMap { UTType($0.uniformTypeIdentifier)?.preferredMIMEType },
      byteSize: resource?.fileSize,
      displayWidth: Double(asset.pixelWidth),
      displayHeight: Double(asset.pixelHeight),
      durationMs: hasDuration ? asset.duration * millisPerSecond : nil,
      capturedAt: asset.creationDate,
      modifiedAt: asset.modificationDate,
      location: asset.location.map(GeoLocation.fromCLLocation),
      isFavorite: asset.isFavorite
    )
  }

  private static func primaryResource(of asset: PHAsset) -> PHAssetResource? {
    let resources = PHAssetResource.assetResources(for: asset)
    for type in resourcePriority {
      if let resource = resources.first(where: { $0.type == type }) {
        return resource
      }
    }
    return resources.first
  }
}
