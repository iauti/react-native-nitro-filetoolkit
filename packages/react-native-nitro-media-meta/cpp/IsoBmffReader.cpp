#include "IsoBmffReader.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>

namespace margelo::nitro::mediameta::isobmff {

namespace {

constexpr uint32_t fourcc(const char (&code)[5]) {
  return (uint32_t(uint8_t(code[0])) << 24) | (uint32_t(uint8_t(code[1])) << 16) |
         (uint32_t(uint8_t(code[2])) << 8) | uint32_t(uint8_t(code[3]));
}

constexpr uint32_t kFtyp = fourcc("ftyp");
constexpr uint32_t kMoov = fourcc("moov");
constexpr uint32_t kMvhd = fourcc("mvhd");
constexpr uint32_t kMvex = fourcc("mvex");
constexpr uint32_t kTrak = fourcc("trak");
constexpr uint32_t kTkhd = fourcc("tkhd");
constexpr uint32_t kMdia = fourcc("mdia");
constexpr uint32_t kMdhd = fourcc("mdhd");
constexpr uint32_t kHdlr = fourcc("hdlr");
constexpr uint32_t kMinf = fourcc("minf");
constexpr uint32_t kStbl = fourcc("stbl");
constexpr uint32_t kStsd = fourcc("stsd");
constexpr uint32_t kStsz = fourcc("stsz");
constexpr uint32_t kStz2 = fourcc("stz2");
constexpr uint32_t kUdta = fourcc("udta");
constexpr uint32_t kMeta = fourcc("meta");
constexpr uint32_t kKeys = fourcc("keys");
constexpr uint32_t kIlst = fourcc("ilst");
constexpr uint32_t kData = fourcc("data");
constexpr uint32_t kWave = fourcc("wave");
constexpr uint32_t kEsds = fourcc("esds");
constexpr uint32_t kVide = fourcc("vide");
constexpr uint32_t kSoun = fourcc("soun");
constexpr uint32_t kMdta = fourcc("mdta");

// QuickTime / iTunes text items ('©' is 0xA9).
constexpr uint32_t kTitle = 0xA96E616D;    // ©nam
constexpr uint32_t kArtist = 0xA9415254;   // ©ART
constexpr uint32_t kAlbum = 0xA9616C62;    // ©alb
constexpr uint32_t kMake = 0xA96D616B;     // ©mak
constexpr uint32_t kModel = 0xA96D6F64;    // ©mod
constexpr uint32_t kSoftware = 0xA9737772; // ©swr
constexpr uint32_t kEncoder = 0xA9746F6F;  // ©too
constexpr uint32_t kLocation = 0xA978797A; // ©xyz
constexpr uint32_t kDay = 0xA9646179;      // ©day

/// Top-level boxes a QuickTime file without `ftyp` can start with.
constexpr uint32_t kQuickTimeLeadingBoxes[] = {kMoov, fourcc("mdat"), fourcc("wide"), fourcc("free"),
                                               fourcc("skip"), fourcc("pnot")};
/// `ftyp` brands of still images (HEIF, AVIF): their metadata is not in `moov`.
constexpr uint32_t kImageBrands[] = {fourcc("heic"), fourcc("heix"), fourcc("heim"), fourcc("heis"),
                                     fourcc("mif1"), fourcc("msf1"), fourcc("avif"), fourcc("avis"),
                                     fourcc("hevc"), fourcc("hevx")};

constexpr size_t kBoxHeaderSize = 8;
constexpr size_t kLargeBoxHeaderSize = 16;
constexpr size_t kFullBoxHeaderSize = 4;
constexpr size_t kSampleEntryHeaderSize = 16; // size, format, 6 reserved, data_reference_index
constexpr size_t kVisualSampleEntrySize = 78;
constexpr size_t kAudioSampleEntrySize = 20;
constexpr size_t kAudioSampleEntryV1Extra = 16;
constexpr size_t kAudioSampleEntryV2Extra = 36;
constexpr int kMaxTopLevelBoxes = 4096;
/// A `moov` larger than this is not read; the platform reader handles the file.
constexpr uint64_t kMaxMoovBytes = 256ull << 20;
constexpr double kSecondsFrom1904To1970 = 2082844800.0;
/// Containers without a date store 1904-01-01 or 1970-01-01; anything before 1971 is a placeholder.
constexpr double kEarliestRealDateMs = 365.0 * 24 * 3600 * 1000;
constexpr double kMillisPerSecond = 1000.0;
constexpr double kFixed16 = 65536.0;
constexpr int kDataTypeUtf8 = 1;
constexpr double kMaxLatitude = 90;
constexpr double kMaxLongitude = 180;
constexpr uint8_t kEsDescriptorTag = 0x03;
constexpr uint8_t kDecoderConfigTag = 0x04;

/// Bounds-checked big-endian reads over a byte range.
struct Bytes {
  const uint8_t* data = nullptr;
  size_t size = 0;

  bool has(size_t offset, size_t count) const { return offset <= size && count <= size - offset; }
  uint8_t u8(size_t at) const { return data[at]; }
  uint16_t u16(size_t at) const { return uint16_t(data[at] << 8 | data[at + 1]); }
  uint32_t u32(size_t at) const {
    return uint32_t(data[at]) << 24 | uint32_t(data[at + 1]) << 16 | uint32_t(data[at + 2]) << 8 | data[at + 3];
  }
  uint64_t u64(size_t at) const { return uint64_t(u32(at)) << 32 | u32(at + 4); }
  Bytes slice(size_t offset, size_t count) const { return {data + offset, count}; }
};

struct Box {
  uint32_t type;
  Bytes payload;
};

/// Calls `visit` for each child box in `bytes`; stops at the first malformed header.
template <typename Visit>
void forEachBox(Bytes bytes, Visit&& visit) {
  size_t offset = 0;
  while (bytes.has(offset, kBoxHeaderSize)) {
    uint64_t size = bytes.u32(offset);
    uint32_t type = bytes.u32(offset + 4);
    size_t header = kBoxHeaderSize;
    if (size == 1) {
      if (!bytes.has(offset, kLargeBoxHeaderSize)) return;
      size = bytes.u64(offset + 8);
      header = kLargeBoxHeaderSize;
    } else if (size == 0) {
      size = bytes.size - offset;
    }
    if (size < header || !bytes.has(offset, size)) return;
    visit(Box{type, bytes.slice(offset + header, size_t(size) - header)});
    offset += size_t(size);
  }
}

std::optional<Bytes> findBox(Bytes bytes, uint32_t type) {
  std::optional<Bytes> found;
  forEachBox(bytes, [&](const Box& box) {
    if (!found && box.type == type) found = box.payload;
  });
  return found;
}

std::string trimmedText(Bytes bytes) {
  std::string text(reinterpret_cast<const char*>(bytes.data), bytes.size);
  while (!text.empty() && (text.back() == '\0' || text.back() == ' ')) text.pop_back();
  return text;
}

int64_t daysFromCivil(int year, unsigned month, unsigned day) {
  // Howard Hinnant's algorithm: days since 1970-01-01 in the proleptic Gregorian calendar.
  year -= month <= 2;
  const int64_t era = (year >= 0 ? year : year - 399) / 400;
  const unsigned yearOfEra = unsigned(year - era * 400);
  const unsigned dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const unsigned dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
  return era * 146097 + int64_t(dayOfEra) - 719468;
}

/// Parses `2024-05-01T12:30:00+0200`, `…+02:00`, `…Z` or `…12:30:00.5Z` to ms since 1970 UTC.
/// Without a zone the time is read as UTC.
std::optional<double> parseIso8601(const std::string& text) {
  int year, month, day, hour, minute, second, consumed = 0;
  if (std::sscanf(text.c_str(), "%4d-%2d-%2dT%2d:%2d:%2d%n", &year, &month, &day, &hour, &minute, &second,
                  &consumed) != 6) {
    return std::nullopt;
  }
  if (month < 1 || month > 12 || day < 1 || day > 31 || hour > 23 || minute > 59 || second > 60) return std::nullopt;
  size_t at = size_t(consumed);
  double fraction = 0;
  if (at < text.size() && text[at] == '.') {
    double scale = 0.1;
    for (++at; at < text.size() && std::isdigit(uint8_t(text[at])); ++at, scale /= 10) fraction += (text[at] - '0') * scale;
  }
  int offsetMinutes = 0;
  if (at < text.size() && (text[at] == '+' || text[at] == '-')) {
    int sign = text[at] == '-' ? -1 : 1;
    int offsetHours = 0, offsetMins = 0;
    if (std::sscanf(text.c_str() + at + 1, "%2d:%2d", &offsetHours, &offsetMins) != 2 &&
        std::sscanf(text.c_str() + at + 1, "%2d%2d", &offsetHours, &offsetMins) < 1) {
      return std::nullopt;
    }
    offsetMinutes = sign * (offsetHours * 60 + offsetMins);
  }
  const double seconds = double(daysFromCivil(year, unsigned(month), unsigned(day))) * 86400 + hour * 3600 +
                         minute * 60 + second + fraction - offsetMinutes * 60;
  return seconds * kMillisPerSecond;
}

/// Parses the decimal-degrees form of ISO 6709 (`+37.3349-122.0090+010.000/`). Other forms
/// (degrees and minutes) give out-of-range numbers and return nullopt. Same rules as the
/// Swift and Kotlin parsers.
std::optional<Location> parseIso6709(const std::string& text) {
  double numbers[3];
  int count = 0;
  const size_t end = std::min(text.find('/'), text.size());
  for (size_t at = 0; at < end && count < 3; ++at) {
    if ((text[at] != '+' && text[at] != '-') || at + 1 >= end || !std::isdigit(uint8_t(text[at + 1]))) continue;
    const double sign = text[at] == '-' ? -1 : 1;
    double value = 0;
    for (++at; at < end && std::isdigit(uint8_t(text[at])); ++at) value = value * 10 + (text[at] - '0');
    if (at + 1 < end && text[at] == '.' && std::isdigit(uint8_t(text[at + 1]))) {
      double scale = 0.1;
      for (++at; at < end && std::isdigit(uint8_t(text[at])); ++at, scale /= 10) value += (text[at] - '0') * scale;
    }
    --at; // the loop's ++at lands on the next sign
    numbers[count++] = sign * value;
  }
  if (count < 2 || std::fabs(numbers[0]) > kMaxLatitude || std::fabs(numbers[1]) > kMaxLongitude) return std::nullopt;
  Location location{numbers[0], numbers[1], std::nullopt};
  if (count == 3) location.altitude = numbers[2];
  return location;
}

std::optional<double> realDate(std::optional<double> ms) {
  return ms && *ms > kEarliestRealDateMs ? ms : std::nullopt;
}

struct Track {
  uint32_t handler = 0;
  uint32_t timescale = 0;
  uint64_t duration = 0;
  double matrixA = 1;
  double matrixB = 0;
  double headerWidth = 0;
  double headerHeight = 0;
  uint32_t format = 0;
  double codedWidth = 0;
  double codedHeight = 0;
  std::optional<double> sampleRate;
  std::optional<double> channelCount;
  std::optional<uint8_t> objectType;
  uint64_t sampleCount = 0;
  uint64_t sampleBytes = 0;

  double seconds() const { return timescale > 0 ? double(duration) / timescale : 0; }
};

/// Text tags from one metadata source; the header merges sources by priority.
struct Tags {
  std::optional<std::string> title, artist, album, make, model, software, location, date;

  void set(uint32_t item, std::string value) {
    if (value.empty()) return;
    switch (item) {
      case kTitle: title = std::move(value); break;
      case kArtist: artist = std::move(value); break;
      case kAlbum: album = std::move(value); break;
      case kMake: make = std::move(value); break;
      case kModel: model = std::move(value); break;
      case kSoftware:
      case kEncoder: software = std::move(value); break;
      case kLocation: location = std::move(value); break;
      case kDay: date = std::move(value); break;
      default: break;
    }
  }

  void setQuickTimeKey(const std::string& key, std::string value) {
    static constexpr struct {
      const char* key;
      uint32_t item;
    } kKeys[] = {
        {"com.apple.quicktime.title", kTitle},         {"com.apple.quicktime.artist", kArtist},
        {"com.apple.quicktime.album", kAlbum},         {"com.apple.quicktime.make", kMake},
        {"com.apple.quicktime.model", kModel},         {"com.apple.quicktime.software", kSoftware},
        {"com.apple.quicktime.location.ISO6709", kLocation}, {"com.apple.quicktime.creationdate", kDay},
    };
    for (const auto& entry : kKeys) {
      if (key == entry.key) return set(entry.item, std::move(value));
    }
  }
};

template <typename T>
std::optional<T> firstOf(const std::optional<T>& preferred, const std::optional<T>& fallback) {
  return preferred ? preferred : fallback;
}

/// Reads an MPEG-4 descriptor length: up to four 7-bit groups.
bool readDescriptorLength(Bytes bytes, size_t& at, size_t& length) {
  length = 0;
  for (int i = 0; i < 4; ++i) {
    if (!bytes.has(at, 1)) return false;
    uint8_t byte = bytes.u8(at++);
    length = (length << 7) | (byte & 0x7F);
    if (!(byte & 0x80)) return true;
  }
  return true;
}

std::optional<uint8_t> objectTypeFromEsds(Bytes esds) {
  size_t at = kFullBoxHeaderSize;
  size_t length;
  if (!esds.has(at, 1) || esds.u8(at++) != kEsDescriptorTag || !readDescriptorLength(esds, at, length)) return {};
  if (!esds.has(at, 3)) return {};
  uint8_t flags = esds.u8(at + 2);
  at += 3;
  if (flags & 0x80) at += 2;                                         // dependsOn_ES_ID
  if (flags & 0x40) at += esds.has(at, 1) ? 1 + esds.u8(at) : 1;    // URL
  if (flags & 0x20) at += 2;                                         // OCR_ES_Id
  if (!esds.has(at, 1) || esds.u8(at++) != kDecoderConfigTag || !readDescriptorLength(esds, at, length)) return {};
  if (!esds.has(at, 1)) return {};
  return esds.u8(at);
}

void readAudioEntry(Bytes entry, Track& track) {
  const size_t fields = kSampleEntryHeaderSize;
  if (!entry.has(fields, kAudioSampleEntrySize)) return;
  const uint16_t version = entry.u16(fields);
  double channels = entry.u16(fields + 8);
  double rate = entry.u32(fields + 16) / kFixed16;
  size_t children = fields + kAudioSampleEntrySize;
  if (version == 1) {
    children += kAudioSampleEntryV1Extra;
  } else if (version == 2 && entry.has(children, kAudioSampleEntryV2Extra)) {
    uint64_t bits = entry.u64(children + 4);
    std::memcpy(&rate, &bits, sizeof(rate));
    channels = entry.u32(children + 12);
    children += kAudioSampleEntryV2Extra;
  }
  if (rate > 0) track.sampleRate = rate;
  if (channels > 0) track.channelCount = channels;
  if (!entry.has(children, 0)) return;
  Bytes rest = entry.slice(children, entry.size - children);
  auto esds = findBox(rest, kEsds);
  if (!esds) {
    if (auto wave = findBox(rest, kWave)) esds = findBox(*wave, kEsds);
  }
  if (esds) track.objectType = objectTypeFromEsds(*esds);
}

void readSampleDescription(Bytes stsd, Track& track) {
  const size_t first = kFullBoxHeaderSize + 4; // entry_count
  if (!stsd.has(first, kSampleEntryHeaderSize)) return;
  const uint32_t size = stsd.u32(first);
  if (size < kSampleEntryHeaderSize || !stsd.has(first, size)) return;
  Bytes entry = stsd.slice(first, size);
  track.format = entry.u32(4);
  if (track.handler == kVide && entry.has(kSampleEntryHeaderSize, kVisualSampleEntrySize - 8)) {
    track.codedWidth = entry.u16(kSampleEntryHeaderSize + 16);
    track.codedHeight = entry.u16(kSampleEntryHeaderSize + 18);
  } else if (track.handler == kSoun) {
    readAudioEntry(entry, track);
  }
}

void readSampleSizes(Bytes stsz, Track& track) {
  if (!stsz.has(kFullBoxHeaderSize, 8)) return;
  const uint32_t uniformSize = stsz.u32(kFullBoxHeaderSize);
  const uint32_t count = stsz.u32(kFullBoxHeaderSize + 4);
  track.sampleCount = count;
  if (uniformSize != 0) {
    track.sampleBytes = uint64_t(uniformSize) * count;
    return;
  }
  const size_t table = kFullBoxHeaderSize + 8;
  if (!stsz.has(table, size_t(count) * 4)) return;
  uint64_t total = 0;
  for (uint32_t i = 0; i < count; ++i) total += stsz.u32(table + size_t(i) * 4);
  track.sampleBytes = total;
}

void readCompactSampleSizes(Bytes stz2, Track& track) {
  if (!stz2.has(kFullBoxHeaderSize, 8)) return;
  const uint8_t fieldBits = stz2.u8(kFullBoxHeaderSize + 3);
  const uint32_t count = stz2.u32(kFullBoxHeaderSize + 4);
  track.sampleCount = count;
  const size_t table = kFullBoxHeaderSize + 8;
  if (fieldBits != 4 && fieldBits != 8 && fieldBits != 16) return;
  if (!stz2.has(table, (size_t(count) * fieldBits + 7) / 8)) return;
  uint64_t total = 0;
  for (uint32_t i = 0; i < count; ++i) {
    if (fieldBits == 16) total += stz2.u16(table + size_t(i) * 2);
    else if (fieldBits == 8) total += stz2.u8(table + i);
    else total += (i % 2 == 0) ? stz2.u8(table + i / 2) >> 4 : stz2.u8(table + i / 2) & 0x0F;
  }
  track.sampleBytes = total;
}

void readMediaBox(Bytes mdia, Track& track) {
  // hdlr first: the sample description layout depends on the handler.
  if (auto hdlr = findBox(mdia, kHdlr); hdlr && hdlr->has(8, 4)) track.handler = hdlr->u32(8);
  forEachBox(mdia, [&](const Box& box) {
    if (box.type == kMdhd && box.payload.has(0, 1)) {
      const bool wide = box.payload.u8(0) == 1;
      const size_t timescaleAt = wide ? 20 : 12;
      if (!box.payload.has(timescaleAt, wide ? 12 : 8)) return;
      track.timescale = box.payload.u32(timescaleAt);
      track.duration = wide ? box.payload.u64(timescaleAt + 4) : box.payload.u32(timescaleAt + 4);
    } else if (box.type == kMinf) {
      auto stbl = findBox(box.payload, kStbl);
      if (!stbl) return;
      forEachBox(*stbl, [&](const Box& table) {
        if (table.type == kStsd) readSampleDescription(table.payload, track);
        else if (table.type == kStsz) readSampleSizes(table.payload, track);
        else if (table.type == kStz2) readCompactSampleSizes(table.payload, track);
      });
    }
  });
}

Track readTrack(Bytes trak) {
  Track track;
  forEachBox(trak, [&](const Box& box) {
    if (box.type == kTkhd && box.payload.has(0, 1)) {
      // version/flags, then times, track_ID, reserved and duration (24 or 36 bytes), then
      // reserved(8) and layer/alternate_group/volume/reserved(8), then matrix(36), width, height.
      const size_t matrixAt = (box.payload.u8(0) == 1 ? 36 : 24) + 16;
      if (!box.payload.has(matrixAt, 44)) return;
      track.matrixA = int32_t(box.payload.u32(matrixAt)) / kFixed16;
      track.matrixB = int32_t(box.payload.u32(matrixAt + 4)) / kFixed16;
      track.headerWidth = box.payload.u32(matrixAt + 36) / kFixed16;
      track.headerHeight = box.payload.u32(matrixAt + 40) / kFixed16;
    } else if (box.type == kMdia) {
      readMediaBox(box.payload, track);
    }
  });
  return track;
}

/// QuickTime `udta` text item: one or more (length, language, text) records; the first is used.
std::string quickTimeText(Bytes item) {
  if (!item.has(0, 4)) return {};
  const uint16_t length = item.u16(0);
  if (!item.has(4, length)) return {};
  return trimmedText(item.slice(4, length));
}

/// iTunes / QuickTime metadata `data` box with a UTF-8 value.
std::optional<std::string> dataText(Bytes item) {
  auto data = findBox(item, kData);
  if (!data || !data->has(0, 8) || (data->u32(0) & 0x00FFFFFF) != kDataTypeUtf8) return std::nullopt;
  return trimmedText(data->slice(8, data->size - 8));
}

/// `meta` is a full box in ISO files and a plain box in QuickTime files.
Bytes metaChildren(Bytes meta) {
  const bool plain = meta.has(4, 4) && meta.u32(4) == kHdlr;
  return plain ? meta : (meta.has(kFullBoxHeaderSize, 0) ? meta.slice(kFullBoxHeaderSize, meta.size - kFullBoxHeaderSize)
                                                          : Bytes{});
}

void readMeta(Bytes meta, Tags& quickTimeKeys, Tags& itemTags) {
  Bytes children = metaChildren(meta);
  std::vector<std::string> keys;
  uint32_t handler = 0;
  if (auto hdlr = findBox(children, kHdlr); hdlr && hdlr->has(8, 4)) handler = hdlr->u32(8);
  if (auto keyBox = findBox(children, kKeys); keyBox && keyBox->has(kFullBoxHeaderSize, 4)) {
    const uint32_t count = keyBox->u32(kFullBoxHeaderSize);
    size_t at = kFullBoxHeaderSize + 4;
    for (uint32_t i = 0; i < count && keyBox->has(at, 8); ++i) {
      const uint32_t size = keyBox->u32(at);
      if (size < 8 || !keyBox->has(at, size)) break;
      keys.push_back(keyBox->u32(at + 4) == kMdta ? trimmedText(keyBox->slice(at + 8, size - 8)) : std::string());
      at += size;
    }
  }
  auto ilst = findBox(children, kIlst);
  if (!ilst) return;
  forEachBox(*ilst, [&](const Box& item) {
    auto text = dataText(item.payload);
    if (!text) return;
    if (handler == kMdta) {
      // Item types are 1-based indexes into `keys`.
      if (item.type >= 1 && item.type <= keys.size()) quickTimeKeys.setQuickTimeKey(keys[item.type - 1], *text);
    } else {
      itemTags.set(item.type, *text);
    }
  });
}

void readUserData(Bytes udta, Tags& quickTimeKeys, Tags& itemTags, Tags& userData) {
  forEachBox(udta, [&](const Box& box) {
    if (box.type == kMeta) readMeta(box.payload, quickTimeKeys, itemTags);
    else if ((box.type >> 24) == 0xA9) userData.set(box.type, quickTimeText(box.payload));
  });
}

bool readFully(int fd, uint8_t* buffer, size_t count, uint64_t offset) {
  while (count > 0) {
    const ssize_t read = ::pread(fd, buffer, count, off_t(offset));
    if (read < 0 && errno == EINTR) continue;
    if (read <= 0) return false;
    buffer += read;
    count -= size_t(read);
    offset += uint64_t(read);
  }
  return true;
}

bool isLeadingBox(uint32_t type) {
  for (uint32_t box : kQuickTimeLeadingBoxes) {
    if (type == box) return true;
  }
  return false;
}

bool isImageBrand(Bytes ftyp) {
  if (!ftyp.has(0, 4)) return false;
  for (uint32_t brand : kImageBrands) {
    if (ftyp.u32(0) == brand) return true; // major brand
  }
  return false;
}

std::string fourccText(uint32_t code) {
  const char text[5] = {char(code >> 24), char(code >> 16), char(code >> 8), char(code), 0};
  return text;
}

/// Finds the `moov` box among the top-level boxes and reads it whole.
std::optional<std::vector<uint8_t>> readMoov(int fd) {
  struct stat info {};
  if (::fstat(fd, &info) != 0 || !S_ISREG(info.st_mode)) return std::nullopt;
  const uint64_t fileSize = uint64_t(info.st_size);
  uint64_t offset = 0;
  uint8_t header[kLargeBoxHeaderSize];
  for (int index = 0; index < kMaxTopLevelBoxes && offset + kBoxHeaderSize <= fileSize; ++index) {
    if (!readFully(fd, header, kBoxHeaderSize, offset)) return std::nullopt;
    Bytes bytes{header, kLargeBoxHeaderSize};
    uint64_t size = bytes.u32(0);
    const uint32_t type = bytes.u32(4);
    uint64_t headerSize = kBoxHeaderSize;
    if (index == 0 && type != kFtyp && !isLeadingBox(type)) return std::nullopt;
    if (size == 1) {
      if (!readFully(fd, header + kBoxHeaderSize, 8, offset + kBoxHeaderSize)) return std::nullopt;
      size = bytes.u64(8);
      headerSize = kLargeBoxHeaderSize;
    } else if (size == 0) {
      size = fileSize - offset;
    }
    if (size < headerSize || offset + size > fileSize) return std::nullopt;
    if (type == kFtyp && size - headerSize <= 256) {
      std::vector<uint8_t> ftyp(size_t(size - headerSize));
      if (!readFully(fd, ftyp.data(), ftyp.size(), offset + headerSize)) return std::nullopt;
      if (isImageBrand(Bytes{ftyp.data(), ftyp.size()})) return std::nullopt;
    } else if (type == kMoov) {
      if (size - headerSize > kMaxMoovBytes) return std::nullopt;
      std::vector<uint8_t> moov(size_t(size - headerSize));
      if (!readFully(fd, moov.data(), moov.size(), offset + headerSize)) return std::nullopt;
      return moov;
    }
    offset += size;
  }
  return std::nullopt;
}

} // namespace

std::optional<ContainerHeader> readHeader(int fd) noexcept {
  try {
    auto moov = readMoov(fd);
    if (!moov) return std::nullopt;
    Bytes bytes{moov->data(), moov->size()};

    uint32_t timescale = 0;
    uint64_t duration = 0;
    std::optional<double> movieCreatedMs;
    bool fragmented = false;
    std::vector<Track> tracks;
    Tags quickTimeKeys, itemTags, userData;

    forEachBox(bytes, [&](const Box& box) {
      switch (box.type) {
        case kMvhd: {
          if (!box.payload.has(0, 1)) return;
          const bool wide = box.payload.u8(0) == 1;
          const size_t timescaleAt = wide ? 20 : 12;
          if (!box.payload.has(timescaleAt, wide ? 12 : 8)) return;
          const double created = wide ? double(box.payload.u64(4)) : double(box.payload.u32(4));
          movieCreatedMs = (created - kSecondsFrom1904To1970) * kMillisPerSecond;
          timescale = box.payload.u32(timescaleAt);
          duration = wide ? box.payload.u64(timescaleAt + 4) : box.payload.u32(timescaleAt + 4);
          break;
        }
        case kTrak: tracks.push_back(readTrack(box.payload)); break;
        case kUdta: readUserData(box.payload, quickTimeKeys, itemTags, userData); break;
        case kMeta: readMeta(box.payload, quickTimeKeys, itemTags); break;
        case kMvex: fragmented = true; break;
        default: break;
      }
    });
    // Fragmented files keep durations and sample tables in `moof` boxes; the platform reader handles them.
    if (fragmented || timescale == 0 || duration == 0) return std::nullopt;

    ContainerHeader header;
    header.durationMs = double(duration) / timescale * kMillisPerSecond;
    double bitRate = 0;
    for (const Track& track : tracks) {
      const double seconds = track.seconds();
      if (seconds > 0) bitRate += double(track.sampleBytes) * 8 / seconds;
      if (track.handler == kVide && !header.video && track.format != 0) {
        VideoTrack video;
        video.width = track.codedWidth > 0 ? track.codedWidth : track.headerWidth;
        video.height = track.codedHeight > 0 ? track.codedHeight : track.headerHeight;
        const long degrees = std::lround(std::atan2(track.matrixB, track.matrixA) * 180 / std::numbers::pi);
        video.rotationDegrees = double(((degrees % 360) + 360) % 360);
        if (seconds > 0 && track.sampleCount > 0) video.frameRate = track.sampleCount / seconds;
        video.codecTag = fourccText(track.format);
        header.video = video;
      } else if (track.handler == kSoun && !header.audio && track.format != 0) {
        AudioTrack audio;
        audio.sampleRate = track.sampleRate;
        audio.channelCount = track.channelCount;
        audio.objectType = track.objectType;
        audio.codecTag = fourccText(track.format);
        header.audio = audio;
      }
    }
    if (!header.video && !header.audio) return std::nullopt;
    if (bitRate > 0) header.bitRate = bitRate;

    // QuickTime `mdta` keys (what iPhones write) win over iTunes items, which win over `udta` atoms.
    auto pick = [&](std::optional<std::string> Tags::*field) {
      return firstOf(quickTimeKeys.*field, firstOf(itemTags.*field, userData.*field));
    };
    header.title = pick(&Tags::title);
    header.artist = pick(&Tags::artist);
    header.album = pick(&Tags::album);
    header.make = pick(&Tags::make);
    header.model = pick(&Tags::model);
    header.software = pick(&Tags::software);
    if (auto location = pick(&Tags::location)) header.location = parseIso6709(*location);
    auto taggedDate = pick(&Tags::date);
    header.capturedAtMs = realDate(taggedDate ? parseIso8601(*taggedDate) : std::nullopt);
    if (!header.capturedAtMs) header.capturedAtMs = realDate(movieCreatedMs);
    return header;
  } catch (...) {
    // Allocation failure on a hostile size: let the platform reader try.
    return std::nullopt;
  }
}

} // namespace margelo::nitro::mediameta::isobmff
