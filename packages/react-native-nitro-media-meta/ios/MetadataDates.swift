import Foundation

enum MetadataDates {
  private static let exifPattern = "yyyy:MM:dd HH:mm:ss"
  private static let posixLocale = Locale(identifier: "en_US_POSIX")
  private static let secondsPerHour = 3600
  private static let secondsPerMinute = 60

  /// Containers without a date store 1904-01-01 or 1970-01-01; anything before this is a placeholder.
  private static let earliestRealDate = Date(timeIntervalSince1970: 365 * 24 * 3600)

  /// Parses EXIF `DateTimeOriginal` (`yyyy:MM:dd HH:mm:ss`) with its optional
  /// `OffsetTimeOriginal` (`+02:00`). Without an offset the wall-clock time is
  /// read in the device's time zone, which is what the camera most likely used.
  static func parseExif(_ value: String, offset: String?) -> Date? {
    let formatter = DateFormatter()
    formatter.locale = posixLocale
    formatter.calendar = Calendar(identifier: .gregorian)
    formatter.timeZone = offset.flatMap(timeZone(fromOffset:)) ?? .current
    formatter.dateFormat = exifPattern
    return formatter.date(from: value.trimmingCharacters(in: .whitespaces))
  }

  /// Whether a container date is a real capture time rather than a placeholder.
  static func isRealDate(_ date: Date) -> Bool {
    date > earliestRealDate
  }

  private static func timeZone(fromOffset offset: String) -> TimeZone? {
    let parts = offset.dropFirst().split(separator: ":")
    guard let sign = offset.first, sign == "+" || sign == "-",
          parts.count == 2, let hours = Int(parts[0]), let minutes = Int(parts[1]) else {
      return nil
    }
    let seconds = (hours * secondsPerHour + minutes * secondsPerMinute) * (sign == "-" ? -1 : 1)
    return TimeZone(secondsFromGMT: seconds)
  }
}
