import Foundation

extension DispatchQueue {
  /// Runs blocking work on this queue so it does not hold one of Swift concurrency's few threads.
  func perform<T>(_ work: @escaping () throws -> T) async throws -> T {
    try await withCheckedThrowingContinuation { continuation in
      self.async { continuation.resume(with: Result { try work() }) }
    }
  }
}
