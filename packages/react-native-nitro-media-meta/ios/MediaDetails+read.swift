import Foundation
import UniformTypeIdentifiers

extension MediaDetails {
  /// Picks the platform reader from the file type; unknown types try ImageIO, then AVFoundation.
  /// Callers try ``fromContainer(_:)`` first for anything that is not an image.
  /// ImageIO blocks, so it runs on `queue`; AVFoundation's `load` is already asynchronous.
  static func read(_ url: URL, contentType: UTType?, on queue: DispatchQueue) async throws -> MediaDetails {
    if contentType?.conforms(to: .image) == true {
      return try await queue.perform { ImageMetadataReader.read(url) } ?? .unknown
    }
    if contentType?.conforms(to: .audiovisualContent) == true {
      do {
        return try await AVMetadataReader.read(url)
      } catch {
        throw MediaMetaError.unreadable(error.localizedDescription)
      }
    }
    if let image = try await queue.perform({ ImageMetadataReader.read(url) }) {
      return image
    }
    return (try? await AVMetadataReader.read(url)) ?? .unknown
  }
}
