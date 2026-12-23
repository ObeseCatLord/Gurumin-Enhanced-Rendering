#include "ghost_rules.hpp"
#include "settings.hpp"
#include <cassert>
#include <cmath>
#include <cstdio>

using namespace gurumin;

static GhostMatrix moved(float x, float y, float z, float turn) {
  GhostMatrix m{};
  m.m[0] = std::cos(turn), m.m[1] = -std::sin(turn), m.m[3] = x;
  m.m[4] = std::sin(turn), m.m[5] = std::cos(turn), m.m[7] = y;
  m.m[10] = 1, m.m[11] = z;
  return m;
}
static GhostSample sampleAt(double time, const std::string &map, float x, int bones = 3) {
  GhostSample sample;
  sample.time = time;
  sample.map = map;
  GhostNode body;
  body.key = ghostNodeKey(ghostNameHash("char02b.lwo"), 33, 0);
  body.world = moved(x, 2000.5f, 1, 0.25f);
  for (int b = 0; b < bones; ++b)
    body.palette.push_back(moved(x + b * 10, 2000, 50 + b, 0.1f * b));
  GhostNode hat;
  hat.key = ghostNodeKey(ghostNameHash("yajinmimi.lwo"), 33, 0);
  hat.world = moved(x, 2000, 120, 0);
  sample.nodes = {body, hat};
  return sample;
}
static bool near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

static void testMatricesAndKeys() {
  float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -240, 1234, 1, 1};
  GhostMatrix packed = packWorldMatrix(world);
  assert(packed.m[3] == -240 && packed.m[7] == 1234 && packed.m[11] == 1 && packed.m[0] == 1);
  float back[16];
  unpackWorldMatrix(packed, back);
  for (int i = 0; i < 16; ++i)
    assert(back[i] == world[i]);
  uint32_t name = ghostNameHash("char02b.lwo");
  assert(name == ghostNameHash("char02b.lwo") && name != ghostNameHash("char02bh.lwo"));
  assert(ghostNodeKey(name, 33, 0) != ghostNodeKey(name, 33, 1));
  assert(ghostNodeKey(name, 33, 0) != ghostNodeKey(name, 31, 0));
}

static void testSamplesRoundTrip() {
  std::vector<GhostSample> samples = {sampleAt(1, "mp_0C0", 10), sampleAt(1.04, "mp_0C0", 11.5f),
                                      sampleAt(1.07, "mp_0C0", 13, 4)};
  auto bytes = encodeGhostSamples(samples);
  std::vector<GhostSample> back;
  assert(decodeGhostSamples(bytes.data(), bytes.size(), back) && back.size() == 3);
  for (size_t s = 0; s < 3; ++s) {
    assert(back[s].time == samples[s].time && back[s].map == "mp_0C0");
    assert(sameGhostLayout(back[s], samples[s]));
    for (size_t n = 0; n < 2; ++n) {
      for (int i = 0; i < 12; ++i)
        assert(near(back[s].nodes[n].world.m[i], samples[s].nodes[n].world.m[i], 1.f / 60));
      for (size_t b = 0; b < samples[s].nodes[n].palette.size(); ++b)
        for (int i = 0; i < 12; ++i)
          assert(near(back[s].nodes[n].palette[b].m[i], samples[s].nodes[n].palette[b].m[i],
                      1.f / 60));
    }
  }
  // A cut-off block is refused, not read past its end.
  assert(!decodeGhostSamples(bytes.data(), bytes.size() - 5, back));
}

static void testPoseBetween() {
  GhostSample a = sampleAt(2, "mp_0C0", 0), b = sampleAt(3, "mp_0C0", 100);
  GhostSample half = ghostPoseBetween(a, b, 2.5);
  assert(near(half.nodes[0].world.m[3], 50, 1e-3f) && near(half.nodes[0].palette[2].m[3], 70, 1e-3f));
  // Another area or other nodes: the earlier pose holds.
  GhostSample elsewhere = sampleAt(3, "mp_0D0", 100);
  assert(ghostPoseBetween(a, elsewhere, 2.5).nodes[0].world.m[3] == 0);
  GhostSample otherBones = sampleAt(3, "mp_0C0", 100, 5);
  assert(ghostPoseBetween(a, otherBones, 2.5).nodes[0].world.m[3] == 0);
}

// A run of 4 seconds in two areas, written in blocks the way ghost.hpp does.
static std::vector<uint8_t> recordedRun(const GhostCompressor &compress) {
  auto file = ghostFileHeader();
  std::string lastMap;
  std::vector<GhostSample> block;
  for (int frame = 0; frame <= 120; ++frame) {
    double time = frame * GhostSampleInterval;
    std::string map = time < 1.5 ? "mp_0C0" : time < 3 ? "mp_0D0" : "mp_0C0";
    block.push_back(sampleAt(time, map, float(frame)));
    if (block.size() == GhostSamplesPerBlock || frame == 120) {
      auto bytes = encodeGhostBlock(block, lastMap, compress);
      file.insert(file.end(), bytes.begin(), bytes.end());
      block.clear();
    }
  }
  return file;
}

static void testRecordingPlayback() {
  // A stand-in compressor (run lengths), so blocks are stored compressed and
  // the decompressor must run.
  GhostCompressor runLengths = [](const std::vector<uint8_t> &raw) {
    std::vector<uint8_t> out;
    for (size_t i = 0; i < raw.size();) {
      size_t run = 1;
      while (i + run < raw.size() && raw[i + run] == raw[i] && run < 255)
        ++run;
      out.push_back(uint8_t(run));
      out.push_back(raw[i]);
      i += run;
    }
    return out;
  };
  int decompressions = 0;
  GhostDecompressor expand = [&](const uint8_t *stored, size_t size, size_t rawSize,
                                 std::vector<uint8_t> &raw) {
    ++decompressions;
    raw.clear();
    for (size_t i = 0; i + 1 < size; i += 2)
      raw.insert(raw.end(), stored[i], stored[i + 1]);
    return raw.size() == rawSize;
  };
  for (bool compressed : {false, true}) {
    GhostRecording recording;
    auto file = recordedRun(compressed ? runLengths : GhostCompressor());
    assert(recording.load(file, expand));
    assert(near(float(recording.endTime()), 4, 1e-4f));
    auto &visits = recording.visits();
    assert(visits.size() == 3 && visits[0].map == "mp_0C0" && visits[0].visit == 1);
    assert(visits[1].map == "mp_0D0" && visits[1].visit == 1 && near(float(visits[1].time), 1.5f, 0.02f));
    assert(visits[2].map == "mp_0C0" && visits[2].visit == 2 && near(float(visits[2].time), 3, 0.02f));
    assert(recording.areaVisitTime("mp_0C0", 2) == visits[2].time);
    assert(recording.areaVisitTime("mp_0D0", 2) < 0 && recording.areaVisitTime("mp_000", 1) < 0);
    assert(near(float(recording.areaVisitDuration("mp_0D0", 1)), 1.5f, 0.04f));
    assert(near(float(recording.areaVisitDuration("mp_0C0", 2)), 1, 0.04f)); // until the end
    assert(recording.areaVisitDuration("mp_0D0", 2) < 0);

    GhostSample pose;
    assert(!recording.poseAt(-0.1, pose) && !recording.poseAt(4.1, pose));
    assert(recording.poseAt(0.5, pose) && pose.map == "mp_0C0" && near(pose.nodes[0].world.m[3], 15, 0.02f));
    // Between the last sample of a block and the first of the next.
    double between = (GhostSamplesPerBlock - 0.5) * GhostSampleInterval;
    assert(recording.poseAt(between, pose) &&
           near(pose.nodes[0].world.m[3], float(GhostSamplesPerBlock) - 0.5f, 0.02f));
    assert(recording.poseAt(2, pose) && pose.map == "mp_0D0" && near(pose.nodes[0].world.m[3], 60, 0.02f));
    assert(recording.poseAt(4, pose) && near(pose.nodes[0].world.m[3], 120, 0.02f));
  }
  assert(decompressions > 0);

  GhostRecording broken;
  assert(!broken.load({'G', 'R', 'G', 'H', 'O', 'S', 'T', 9}, nullptr) && broken.empty());
  auto file = recordedRun(nullptr);
  file.resize(file.size() - 10); // the last block was cut off by a crash
  assert(broken.load(file, nullptr) && broken.endTime() < 4);
}

static void testOversizedCompressedBlock() {
  auto file = ghostFileHeader();
  std::string lastMap;
  auto block = encodeGhostBlock({sampleAt(0, "mp_0C0", 0)}, lastMap,
                                [](const auto &) { return std::vector<uint8_t>{0}; });
  const uint32_t oversized = GhostMaxRawBlockBytes + 1;
  memcpy(block.data(), &oversized, sizeof(oversized));
  file.insert(file.end(), block.begin(), block.end());

  GhostRecording recording;
  bool decompressed = false;
  bool loaded = recording.load(std::move(file), [&](const auto *, size_t, size_t, auto &) {
    decompressed = true;
    return false;
  });
  GhostSample pose;
  assert(!recording.poseAt(0, pose));
  assert(!loaded && recording.empty() && recording.visits().empty() && !decompressed);
}

static void testRaceRules() {
  double difference = 0;
  // Whole run: 2 s behind the ghost's entry into this area.
  assert(ghostRaceDifference(GhostWholeRun, 102, 100, 30, 99, difference) && difference == 2);
  assert(!ghostRaceDifference(GhostWholeRun, 102, -1, 30, 25, difference));
  // Each area: 30 s in the last area against the ghost's 32 s.
  assert(ghostRaceDifference(GhostEachArea, 102, -1, 30, 32, difference) && difference == -2);
  assert(!ghostRaceDifference(GhostEachArea, 102, 100, 30, -1, difference));
  assert(validGhostFileName("friend run.ghost") && validGhostFileName("A.GHOST"));
  assert(!validGhostFileName("") && !validGhostFileName(".ghost") && !validGhostFileName(nullptr));
  assert(!validGhostFileName("..\\best.ghost") && !validGhostFileName("x/y.ghost"));
  assert(!validGhostFileName("run.ghost.txt") && !validGhostFileName("run.ghos"));
}

static void testPlaybackTime() {
  assert(ghostPlaybackTime(GhostWholeRun, 100, 90, 50) == 100);
  // Each area: 4 s after Parin entered; the ghost entered at 50 s.
  assert(ghostPlaybackTime(GhostEachArea, 94, 90, 50) == 54);
  assert(ghostPlaybackTime(GhostEachArea, 94, 90, -1) < 0);
  ModernSettings defaults;
  assert(defaults.ghostParin == GhostOff && validGhostMode(2) && !validGhostMode(3) && !validGhostMode(-1));
}

// Times that go backwards or are not numbers end the file there.
static void testDamagedTimes() {
  auto block = [](double first, double last, std::string &lastMap) {
    std::vector<GhostSample> samples(2);
    samples[0].time = first;
    samples[1].time = last;
    samples[0].map = samples[1].map = first < 1 ? "a" : "b";
    return encodeGhostBlock(samples, lastMap, nullptr);
  };
  auto blocksKept = [&](std::initializer_list<std::pair<double, double>> times) {
    std::vector<uint8_t> file = ghostFileHeader();
    std::string lastMap;
    for (auto [first, last] : times) {
      auto bytes = block(first, last, lastMap);
      file.insert(file.end(), bytes.begin(), bytes.end());
    }
    GhostRecording recording;
    return recording.load(file, nullptr) ? recording.endTime() : -1;
  };
  assert(blocksKept({{0, 1}, {2, 3}, {4, 5}}) == 5);
  assert(blocksKept({{0, 1}, {NAN, 3}, {4, 5}}) == 1);
  assert(blocksKept({{0, 1}, {2, INFINITY}}) == 1);
  assert(blocksKept({{0, 5}, {2, 6}}) == 5);
  assert(blocksKept({{3, 2}}) == -1);
}

int main() {
  GhostDrawKeys keys;
  for (bool interleaved : {true, false}) {
    keys.reset();
    uint32_t first = keys.next("body", 33, false);
    assert(first == ghostNodeKey(ghostNameHash("body"), 33, 0));
    if (interleaved)
      assert(keys.next("body", 33, true) == first);
    uint32_t second = keys.next("body", 33, false);
    assert(first != second);
    if (!interleaved)
      assert(keys.next("body", 33, true) == first);
    assert(keys.next("body", 33, true) == second);
  }
  testMatricesAndKeys();
  testSamplesRoundTrip();
  testPoseBetween();
  testRecordingPlayback();
  testOversizedCompressedBlock();
  testDamagedTimes();
  testRaceRules();
  testPlaybackTime();
  puts("Ghost recording checks passed");
}
