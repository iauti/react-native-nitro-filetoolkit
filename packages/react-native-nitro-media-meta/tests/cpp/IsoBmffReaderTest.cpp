// Host test for the ISO BMFF header reader. Run with `bun run test:cpp`.
// Fixtures come from tests/cpp/make-fixtures.sh.
#include "../../cpp/IsoBmffReader.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <unistd.h>

using namespace margelo::nitro::mediameta::isobmff;

static int failures = 0;

static bool check(bool ok, const char* condition, int line) {
  if (!ok) {
    std::fprintf(stderr, "IsoBmffReaderTest.cpp:%d: CHECK failed: %s\n", line, condition);
    ++failures;
  }
  return ok;
}

#define CHECK(condition) check(bool(condition), #condition, __LINE__)

static bool near(double actual, double expected, double tolerance) { return std::fabs(actual - expected) <= tolerance; }

static std::optional<ContainerHeader> read(const std::string& path) {
  const int fd = ::open(path.c_str(), O_RDONLY);
  if (fd < 0) {
    std::fprintf(stderr, "cannot open %s\n", path.c_str());
    ++failures;
    return std::nullopt;
  }
  auto header = readHeader(fd);
  ::close(fd);
  return header;
}

static std::string writeTemp(const std::string& name, const std::string& bytes) {
  const std::string path = "/tmp/media-meta-" + name;
  FILE* file = std::fopen(path.c_str(), "wb");
  std::fwrite(bytes.data(), 1, bytes.size(), file);
  std::fclose(file);
  return path;
}

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "tests/cpp/fixtures";
  constexpr double kFirstMay1015Utc = 1714558500000;
  constexpr double kFirstMay1030Utc = 1714559400000;

  if (auto h = read(dir + "/rotated-faststart.mp4"); CHECK(h.has_value())) {
    CHECK(near(h->durationMs, 500, 30));
    CHECK(h->video && h->video->codecTag == "avc1");
    CHECK(h->video && h->video->width == 64 && h->video->height == 48);
    CHECK(h->video && h->video->rotationDegrees == 90);
    CHECK(h->video && h->video->frameRate && near(*h->video->frameRate, 30, 1));
    CHECK(h->audio && h->audio->codecTag == "mp4a" && h->audio->objectType == 0x40);
    CHECK(h->audio && h->audio->sampleRate == 44100 && h->audio->channelCount == 2);
    CHECK(h->title == "Fixture clip");
    CHECK(h->artist == "Media Meta");
    CHECK(h->capturedAtMs == kFirstMay1015Utc);
    CHECK(h->bitRate && *h->bitRate > 0);
  }

  if (auto h = read(dir + "/moov-at-end.mp4"); CHECK(h.has_value())) {
    CHECK(h->video && h->video->rotationDegrees == 0);
    CHECK(h->audio && h->audio->channelCount == 1);
    CHECK(!h->capturedAtMs);
  }

  if (auto h = read(dir + "/iphone-style.mov"); CHECK(h.has_value())) {
    CHECK(h->video && h->video->codecTag == "hvc1");
    CHECK(h->audio && h->audio->codecTag == "sowt");
    CHECK(h->audio && h->audio->sampleRate == 48000 && h->audio->channelCount == 2);
    CHECK(h->make == "Apple");
    CHECK(h->model == "iPhone 15 Pro");
    CHECK(h->software == "17.4");
    CHECK(h->location && near(h->location->latitude, 37.3349, 1e-9) && near(h->location->longitude, -122.009, 1e-9));
    CHECK(h->location && h->location->altitude && near(*h->location->altitude, 10, 1e-9));
    CHECK(h->capturedAtMs == kFirstMay1030Utc);
  }

  if (auto h = read(dir + "/audio.m4a"); CHECK(h.has_value())) {
    CHECK(!h->video);
    CHECK(h->audio && h->audio->sampleRate == 22050 && h->audio->channelCount == 1);
  }

  if (auto h = read(dir + "/mp3-in.mp4"); CHECK(h.has_value())) {
    CHECK(h->audio && h->audio->objectType == 0x6B);
  }

  CHECK(!read(dir + "/fragmented.mp4"));
  CHECK(!read(writeTemp("notes.txt", "plain text, not a container")));
  const std::string heic("\0\0\0\x18" "ftypheic\0\0\0\0mif1heic", 24);
  CHECK(!read(writeTemp("fake.heic", heic)));
  CHECK(!read(writeTemp("empty.mp4", "")));
  // A moov that claims more bytes than the file holds.
  const std::string truncated("\0\0\0\x10" "ftypisom\0\0\0\0" "\x7f\0\0\0moov", 24);
  CHECK(!read(writeTemp("truncated.mp4", truncated)));

  // Damaged files must give nullopt or a header, never a crash (run under -fsanitize=address,undefined).
  for (const char* name : {"rotated-faststart.mp4", "iphone-style.mov", "audio.m4a"}) {
    std::ifstream in(dir + "/" + name, std::ios::binary);
    const std::string original((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::mt19937 random(42);
    for (int run = 0; run < 2000; ++run) {
      std::string bytes = original;
      // Flips land in the first or last 8 KiB, where ftyp and moov live in these fixtures.
      const size_t span = std::min<size_t>(bytes.size(), 8192);
      for (int flip = 0; flip < 8; ++flip) {
        const size_t at = random() % span;
        bytes[flip % 2 ? at : bytes.size() - 1 - at] = char(random());
      }
      read(writeTemp("mutated.mp4", bytes));
    }
  }

  if (argc > 2) {
    const auto start = std::chrono::steady_clock::now();
    constexpr int kRuns = 100;
    for (int i = 0; i < kRuns; ++i) CHECK(read(argv[2]).has_value());
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("readHeader(%s): %.3f ms per call\n", argv[2], ms / kRuns);
  }

  if (failures > 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("IsoBmffReader: all checks passed\n");
  return 0;
}
