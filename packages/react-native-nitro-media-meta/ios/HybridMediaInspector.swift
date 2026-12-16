import Foundation
import NitroModules
import UniformTypeIdentifiers

final class HybridMediaInspector: HybridMediaInspectorSpec {
  // ponytail: GCD caps a concurrent queue at ~64 threads; use an OperationQueue
  // with maxConcurrentOperationCount if a gallery-wide batch needs a lower bound.
  private static let ioQueue = DispatchQueue(
    label: "com.margelo.nitro.mediameta.io",
    qos: .utility,
    attributes: .concurrent
  )
  private static let libraryQueue = DispatchQueue(
    label: "com.margelo.nitro.mediameta.library",
    qos: .utility
  )

  func inspect(uri: String) throws -> Promise<MediaInfo> {
    Promise.async {
      let url = try URL.fromMediaUri(uri)
      let scoped = url.startAccessingSecurityScopedResource()
      defer { if scoped { url.stopAccessingSecurityScopedResource() } }

      // One hop for the attributes and the C++ MP4/MOV reader, the common case.
      let (file, container) = try await Self.ioQueue.perform {
        let file = try FileAttributes(url: url)
        let isImage = file.contentType?.conforms(to: .image) == true
        return (file, isImage ? nil : MediaDetails.fromContainer(url))
      }
      let details: MediaDetails
      if let container {
        details = container
      } else {
        details = try await MediaDetails.read(url, contentType: file.contentType, on: Self.ioQueue)
      }
      return MediaInfo(
        uri: uri,
        name: file.name,
        mimeType: file.contentType?.preferredMIMEType,
        byteSize: file.byteSize,
        modifiedAt: file.modifiedAt,
        kind: details.kind,
        capturedAt: details.capturedAt,
        location: details.location,
        durationMs: details.durationMs,
        bitRate: details.bitRate,
        image: details.image,
        video: details.video,
        audio: details.audio,
        tags: details.tags
      )
    }
  }

  func inspectLibraryAsset(id: String) throws -> Promise<LibraryAssetInfo?> {
    Promise.parallel(Self.libraryQueue) {
      try LibraryAssetReader.read(localIdentifier: id)
    }
  }
}
