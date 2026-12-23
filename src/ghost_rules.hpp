#pragma once
// Ghost Parin's recording: what is kept of each drawn frame, the file format
// and the playback rules. No game or Direct3D code, so it is unit tested.
//
// A sample is Parin's drawn pose at one moment of a run: for every model node
// of hers drawn that frame, its world matrix and, for a skinned node, its bone
// palette. Drawing her nodes again with a sample's matrices draws her as she
// was then.
//
// File: "GRGHOST" + version byte, then blocks of about a second of samples.
// Each block has a header (times and the area changes inside it, so playback
// can index a long run without unpacking it) and its samples, quantised,
// delta coded against the previous sample and compressed by the caller.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace gurumin {

constexpr int GhostOff = 0, GhostWholeRun = 1, GhostEachArea = 2;
inline bool validGhostMode(int value) { return value >= GhostOff && value <= GhostEachArea; }

constexpr double GhostSampleInterval = 1.0 / 30;
constexpr size_t GhostSamplesPerBlock = 30;
constexpr unsigned GhostMaxBones = 26;
constexpr size_t GhostMapNameLength = 16;
constexpr unsigned GhostMaxNodes = 255;
constexpr size_t GhostMaxVisits = 65536; // area changes in one run; more is a damaged file
// Count, then up to 30 full samples. A full sample stores its time, map,
// node count and delta flag, followed by node keys, bone counts and matrices.
// A matrix packs nine 16-bit elements and three 32-bit translations.
constexpr size_t GhostPackedMatrixBytes = 9 * sizeof(int16_t) + 3 * sizeof(int32_t);
constexpr size_t GhostSampleHeaderBytes = sizeof(double) + GhostMapNameLength + 2;
constexpr size_t GhostMinRawBlockBytes = sizeof(uint16_t) + GhostSampleHeaderBytes;
constexpr size_t GhostMaxRawBlockBytes = sizeof(uint16_t) + GhostSamplesPerBlock *
    (GhostSampleHeaderBytes + GhostMaxNodes *
     (sizeof(uint32_t) + sizeof(uint8_t) + (1 + GhostMaxBones) * GhostPackedMatrixBytes));

// An affine matrix packed as three rows of four, translation in the last column
// (the layout of the game's bone palette constants).
struct GhostMatrix {
  float m[12];
};

struct GhostNode {
  uint32_t key = 0; // the node's name, draw mode and occurrence in the frame
  GhostMatrix world{};
  std::vector<GhostMatrix> palette; // bone matrices of a skinned node
};

struct GhostSample {
  double time = 0; // seconds since the run started
  std::string map;
  std::vector<GhostNode> nodes;
  const GhostNode *find(uint32_t key) const {
    for (auto &node : nodes)
      if (node.key == key)
        return &node;
    return nullptr;
  }
};

// Direct3D world matrices are row-vector 4x4 (translation in elements 12-14).
inline GhostMatrix packWorldMatrix(const float *world) {
  GhostMatrix packed{};
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 4; ++col)
      packed.m[row * 4 + col] = world[col * 4 + row];
  return packed;
}
inline void unpackWorldMatrix(const GhostMatrix &packed, float *world) {
  std::fill(world, world + 16, 0.f);
  world[15] = 1;
  for (int row = 0; row < 3; ++row)
    for (int col = 0; col < 4; ++col)
      world[col * 4 + row] = packed.m[row * 4 + col];
}

// Nodes are told apart by name and draw mode; the same name drawn twice in a
// frame gets the next occurrence number.
inline uint32_t ghostNameHash(const char *name) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < 64 && name[i]; ++i)
    hash = (hash ^ uint8_t(name[i])) * 16777619u;
  return hash;
}
inline uint32_t ghostNodeKey(uint32_t nameHash, unsigned mode, unsigned occurrence) {
  uint32_t hash = nameHash;
  hash = (hash ^ mode) * 16777619u;
  hash = (hash ^ (occurrence + 0x9e37u)) * 16777619u;
  return hash;
}

// Each eye sees the same node keys, whether the renderer alternates
// eyes per draw or completes a whole traversal for each eye.
struct GhostDrawKeys {
  std::vector<std::pair<uint64_t, unsigned>> counts[2];
  void reset() {
    for (auto &eye : counts)
      eye.clear();
  }
  uint32_t next(const char *node, unsigned mode, bool rightEye) {
    uint32_t name = ghostNameHash(node);
    uint64_t id = (uint64_t(name) << 32) | mode;
    for (auto &entry : counts[rightEye])
      if (entry.first == id)
        return ghostNodeKey(name, mode, entry.second++);
    counts[rightEye].push_back({id, 1});
    return ghostNodeKey(name, mode, 0);
  }
};

inline bool sameGhostLayout(const GhostSample &a, const GhostSample &b) {
  if (a.nodes.size() != b.nodes.size())
    return false;
  for (size_t i = 0; i < a.nodes.size(); ++i)
    if (a.nodes[i].key != b.nodes[i].key || a.nodes[i].palette.size() != b.nodes[i].palette.size())
      return false;
  return true;
}

inline GhostMatrix lerpGhostMatrix(const GhostMatrix &a, const GhostMatrix &b, float t) {
  GhostMatrix out;
  for (int i = 0; i < 12; ++i)
    out.m[i] = a.m[i] + (b.m[i] - a.m[i]) * t;
  return out;
}

// The pose at `time` between two neighbouring samples. Poses only blend
// within one area and with the same nodes; otherwise the earlier one holds.
inline GhostSample ghostPoseBetween(const GhostSample &a, const GhostSample &b, double time) {
  if (b.time <= a.time || a.map != b.map || !sameGhostLayout(a, b) || time <= a.time)
    return a;
  float t = float(std::min(1.0, (time - a.time) / (b.time - a.time)));
  GhostSample out = a;
  out.time = time;
  for (size_t n = 0; n < out.nodes.size(); ++n) {
    out.nodes[n].world = lerpGhostMatrix(a.nodes[n].world, b.nodes[n].world, t);
    for (size_t bone = 0; bone < out.nodes[n].palette.size(); ++bone)
      out.nodes[n].palette[bone] =
          lerpGhostMatrix(a.nodes[n].palette[bone], b.nodes[n].palette[bone], t);
  }
  return out;
}

// Quantisation: rotation and scale in 1/8192 steps, translation in 1/64 units.
constexpr float GhostRotationSteps = 8192, GhostTranslationSteps = 64;
inline bool ghostTranslationElement(int index) { return index % 4 == 3; }
inline int32_t quantiseGhostElement(float value, int index) {
  double steps = double(value) * (ghostTranslationElement(index) ? GhostTranslationSteps
                                                                  : GhostRotationSteps);
  double limit = ghostTranslationElement(index) ? 2147483000.0 : 32767.0;
  if (!std::isfinite(steps))
    return 0;
  return int32_t(std::lround(std::max(-limit, std::min(limit, steps))));
}
inline float dequantiseGhostElement(int32_t value, int index) {
  return float(value) /
         (ghostTranslationElement(index) ? GhostTranslationSteps : GhostRotationSteps);
}

class GhostWriter {
public:
  explicit GhostWriter(std::vector<uint8_t> &out) : out_(out) {}
  template <class T> void put(T value) {
    uint8_t bytes[sizeof(T)];
    memcpy(bytes, &value, sizeof(T));
    out_.insert(out_.end(), bytes, bytes + sizeof(T));
  }
  void putMap(const std::string &map) {
    char name[GhostMapNameLength]{};
    memcpy(name, map.data(), std::min(map.size(), GhostMapNameLength));
    out_.insert(out_.end(), name, name + GhostMapNameLength);
  }

private:
  std::vector<uint8_t> &out_;
};

class GhostReader {
public:
  GhostReader(const uint8_t *data, size_t size) : data_(data), size_(size) {}
  template <class T> bool get(T &value) {
    if (size_ - position_ < sizeof(T))
      return false;
    memcpy(&value, data_ + position_, sizeof(T));
    position_ += sizeof(T);
    return true;
  }
  bool getMap(std::string &map) {
    if (size_ - position_ < GhostMapNameLength)
      return false;
    const char *name = reinterpret_cast<const char *>(data_ + position_);
    map.assign(name, strnlen(name, GhostMapNameLength));
    position_ += GhostMapNameLength;
    return true;
  }
  bool skip(size_t bytes) {
    if (size_ - position_ < bytes)
      return false;
    position_ += bytes;
    return true;
  }
  size_t position() const { return position_; }
  const uint8_t *here() const { return data_ + position_; }

private:
  const uint8_t *data_;
  size_t size_, position_ = 0;
};

// The samples of one block, quantised and delta coded (uncompressed).
inline std::vector<uint8_t> encodeGhostSamples(const std::vector<GhostSample> &samples) {
  std::vector<uint8_t> bytes;
  GhostWriter out(bytes);
  out.put(uint16_t(samples.size()));
  std::vector<int32_t> previous, current;
  for (size_t s = 0; s < samples.size(); ++s) {
    auto &sample = samples[s];
    out.put(sample.time);
    out.putMap(sample.map);
    out.put(uint8_t(sample.nodes.size()));
    bool delta = s > 0 && sameGhostLayout(samples[s - 1], sample);
    out.put(uint8_t(delta));
    if (!delta)
      for (auto &node : sample.nodes) {
        out.put(node.key);
        out.put(uint8_t(node.palette.size()));
      }
    current.clear();
    for (auto &node : sample.nodes) {
      for (int i = 0; i < 12; ++i)
        current.push_back(quantiseGhostElement(node.world.m[i], i));
      for (auto &bone : node.palette)
        for (int i = 0; i < 12; ++i)
          current.push_back(quantiseGhostElement(bone.m[i], i));
    }
    for (size_t v = 0; v < current.size(); ++v) {
      int32_t value = delta ? int32_t(uint32_t(current[v]) - uint32_t(previous[v])) : current[v];
      if (ghostTranslationElement(int(v % 12)))
        out.put(value);
      else
        out.put(int16_t(value));
    }
    previous.swap(current);
  }
  return bytes;
}

inline bool decodeGhostSamples(const uint8_t *data, size_t size, std::vector<GhostSample> &samples) {
  GhostReader in(data, size);
  uint16_t count;
  if (!in.get(count) || count == 0 || count > GhostSamplesPerBlock)
    return false;
  samples.clear();
  std::vector<int32_t> previous, current;
  for (unsigned s = 0; s < count; ++s) {
    GhostSample sample;
    uint8_t nodeCount, delta;
    if (!in.get(sample.time) || !in.getMap(sample.map) || !in.get(nodeCount) || !in.get(delta))
      return false;
    if (delta && (samples.empty() || samples.back().nodes.size() != nodeCount))
      return false;
    sample.nodes.resize(nodeCount);
    for (unsigned n = 0; n < nodeCount; ++n) {
      if (delta) {
        sample.nodes[n].key = samples.back().nodes[n].key;
        sample.nodes[n].palette.resize(samples.back().nodes[n].palette.size());
        continue;
      }
      uint8_t bones;
      if (!in.get(sample.nodes[n].key) || !in.get(bones) || bones > GhostMaxBones)
        return false;
      sample.nodes[n].palette.resize(bones);
    }
    size_t values = 0;
    for (auto &node : sample.nodes)
      values += 12 * (1 + node.palette.size());
    if (delta && previous.size() != values)
      return false;
    current.resize(values);
    for (size_t v = 0; v < values; ++v) {
      int32_t value;
      if (ghostTranslationElement(int(v % 12))) {
        if (!in.get(value))
          return false;
      } else {
        int16_t small;
        if (!in.get(small))
          return false;
        value = small;
      }
      if (delta) {
        value = int32_t(uint32_t(value) + uint32_t(previous[v]));
        if (!ghostTranslationElement(int(v % 12)))
          value = int16_t(value);
      }
      current[v] = value;
    }
    size_t v = 0;
    for (auto &node : sample.nodes) {
      for (int i = 0; i < 12; ++i, ++v)
        node.world.m[i] = dequantiseGhostElement(current[v], i);
      for (auto &bone : node.palette)
        for (int i = 0; i < 12; ++i, ++v)
          bone.m[i] = dequantiseGhostElement(current[v], i);
    }
    previous.swap(current);
    samples.push_back(std::move(sample));
  }
  return true;
}

using GhostCompressor = std::function<std::vector<uint8_t>(const std::vector<uint8_t> &)>;
using GhostDecompressor = std::function<bool(const uint8_t *, size_t, size_t, std::vector<uint8_t> &)>;

constexpr char GhostMagic[7] = {'G', 'R', 'G', 'H', 'O', 'S', 'T'};
constexpr uint8_t GhostVersion = 1;
inline std::vector<uint8_t> ghostFileHeader() {
  std::vector<uint8_t> bytes(GhostMagic, GhostMagic + 7);
  bytes.push_back(GhostVersion);
  return bytes;
}

// A whole block: header, then the (possibly compressed) samples. `lastMap` is
// the area of the sample before this block, so the block lists where the area
// changes.
inline std::vector<uint8_t> encodeGhostBlock(const std::vector<GhostSample> &samples,
                                             std::string &lastMap,
                                             const GhostCompressor &compress) {
  std::vector<uint8_t> bytes;
  if (samples.empty())
    return bytes;
  auto raw = encodeGhostSamples(samples);
  auto stored = compress ? compress(raw) : std::vector<uint8_t>();
  bool compressed = !stored.empty() && stored.size() < raw.size();
  if (!compressed)
    stored = raw;
  std::vector<std::pair<double, std::string>> changes;
  for (auto &sample : samples)
    if (sample.map != lastMap) {
      changes.push_back({sample.time, sample.map});
      lastMap = sample.map;
    }
  GhostWriter out(bytes);
  out.put(uint32_t(raw.size()));
  out.put(uint32_t(stored.size()));
  out.put(uint8_t(compressed));
  out.put(samples.front().time);
  out.put(samples.back().time);
  out.put(uint8_t(std::min<size_t>(changes.size(), 255)));
  for (size_t i = 0; i < changes.size() && i < 255; ++i) {
    out.put(changes[i].first);
    out.putMap(changes[i].second);
  }
  bytes.insert(bytes.end(), stored.begin(), stored.end());
  return bytes;
}

struct GhostAreaVisit {
  std::string map;
  int visit = 0; // 1 for the first time the run enters this area
  double time = 0;
};

// A loaded ghost: the file in memory, an index of its blocks and the visits
// to each area. Blocks are unpacked when playback reaches them.
class GhostRecording {
public:
  bool load(std::vector<uint8_t> file, GhostDecompressor decompress) {
    file_ = std::move(file);
    decompress_ = std::move(decompress);
    blocks_.clear();
    visits_.clear();
    cachedBlock_ = size_t(-1);
    if (file_.size() < 8 || memcmp(file_.data(), GhostMagic, 7) || file_[7] != GhostVersion)
      return false;
    GhostReader in(file_.data(), file_.size());
    in.skip(8);
    std::map<std::string, int> counts;
    double latest = 0;
    for (;;) {
      Block block;
      uint8_t changes;
      if (!in.get(block.rawSize) || !in.get(block.storedSize) || !in.get(block.compressed) ||
          !in.get(block.first) || !in.get(block.last) || !in.get(changes))
        break;
      if (block.rawSize < GhostMinRawBlockBytes || block.rawSize > GhostMaxRawBlockBytes ||
          block.storedSize == 0 || block.compressed > 1 ||
          (block.compressed ? block.storedSize >= block.rawSize : block.storedSize != block.rawSize))
        break;
      // Times only go forward; playback searches by them.
      if (!std::isfinite(block.first) || !std::isfinite(block.last) || block.first < latest ||
          block.last < block.first || visits_.size() + changes > GhostMaxVisits)
        break;
      bool ok = true;
      size_t visitsBefore = visits_.size();
      for (unsigned c = 0; c < changes && ok; ++c) {
        GhostAreaVisit visit;
        ok = in.get(visit.time) && in.getMap(visit.map);
        ok = ok && std::isfinite(visit.time) && visit.time >= latest && visit.time <= block.last;
        if (!ok)
          break;
        latest = visit.time;
        visit.visit = ++counts[visit.map];
        visits_.push_back(visit);
      }
      block.offset = in.position();
      if (!ok || !in.skip(block.storedSize)) {
        visits_.resize(visitsBefore); // a block cut off by a crash
        break;
      }
      latest = block.last;
      blocks_.push_back(block);
    }
    return !blocks_.empty();
  }
  bool empty() const { return blocks_.empty(); }
  double endTime() const { return blocks_.empty() ? 0 : blocks_.back().last; }
  const std::vector<GhostAreaVisit> &visits() const { return visits_; }

  // When the ghost entered `map` for the `visit`th time; negative if never.
  double areaVisitTime(const std::string &map, int visit) const {
    for (auto &entry : visits_)
      if (entry.map == map && entry.visit == visit)
        return entry.time;
    return -1;
  }
  // How long the ghost stayed in that visit (until the next area, or the end
  // of the recording); negative if it never made that visit.
  double areaVisitDuration(const std::string &map, int visit) const {
    for (size_t i = 0; i < visits_.size(); ++i)
      if (visits_[i].map == map && visits_[i].visit == visit)
        return (i + 1 < visits_.size() ? visits_[i + 1].time : endTime()) - visits_[i].time;
    return -1;
  }

  // Parin's pose at `time`; false before the first or after the last sample.
  bool poseAt(double time, GhostSample &pose) {
    if (blocks_.empty() || time < blocks_.front().first || time > blocks_.back().last)
      return false;
    auto block = std::upper_bound(blocks_.begin(), blocks_.end(), time,
                                  [](double t, const Block &b) { return t < b.first; });
    size_t index = size_t(block - blocks_.begin()) - 1;
    if (!unpack(index))
      return false;
    auto &samples = cachedSamples_;
    auto after = std::upper_bound(samples.begin(), samples.end(), time,
                                  [](double t, const GhostSample &s) { return t < s.time; });
    if (after == samples.begin())
      return false;
    const GhostSample &before = *(after - 1);
    if (after != samples.end()) {
      pose = ghostPoseBetween(before, *after, time);
      return true;
    }
    // The next sample opens the next block.
    if (index + 1 < blocks_.size() && time < blocks_[index + 1].first) {
      GhostSample earlier = before;
      if (unpack(index + 1) && !cachedSamples_.empty()) {
        pose = ghostPoseBetween(earlier, cachedSamples_.front(), time);
        return true;
      }
      pose = earlier;
      return true;
    }
    pose = before;
    return true;
  }

private:
  struct Block {
    uint32_t rawSize = 0, storedSize = 0;
    uint8_t compressed = 0;
    double first = 0, last = 0;
    size_t offset = 0;
  };
  bool unpack(size_t index) {
    if (index == cachedBlock_)
      return true;
    auto &block = blocks_[index];
    const uint8_t *stored = file_.data() + block.offset;
    bool ok;
    if (block.compressed) {
      std::vector<uint8_t> raw;
      ok = decompress_ && decompress_(stored, block.storedSize, block.rawSize, raw) &&
           raw.size() == block.rawSize && decodeGhostSamples(raw.data(), raw.size(), cachedSamples_);
    } else {
      ok = decodeGhostSamples(stored, block.storedSize, cachedSamples_);
    }
    cachedBlock_ = ok ? index : size_t(-1);
    return ok;
  }
  std::vector<uint8_t> file_;
  GhostDecompressor decompress_;
  std::vector<Block> blocks_;
  std::vector<GhostAreaVisit> visits_;
  size_t cachedBlock_ = size_t(-1);
  std::vector<GhostSample> cachedSamples_;
};

// Another player's ghost in speedrun\ghosts: a plain file name ending in
// .ghost (no folders).
inline bool validGhostFileName(const char *name) {
  size_t length = name ? strnlen(name, 64) : 0;
  if (length < 7 || length >= 64 || strpbrk(name, "\\/:*?\"<>|") || !strcmp(name, ".ghost"))
    return false;
  const char *extension = name + length - 6;
  return (extension[0] == '.') && (extension[1] | 32) == 'g' && (extension[2] | 32) == 'h' &&
         (extension[3] | 32) == 'o' && (extension[4] | 32) == 's' && (extension[5] | 32) == 't';
}

// The race difference shown on entering an area (negative: ahead of the
// ghost). Whole run: run time now minus the ghost's run time when it entered
// the same area visit. Each area: the time spent in the area just left minus
// the ghost's time in it. False when the ghost has no such visit.
inline bool ghostRaceDifference(int mode, double now, double ghostEnteredHere,
                                double timeInLastArea, double ghostTimeInLastArea,
                                double &difference) {
  if (mode == GhostEachArea) {
    if (timeInLastArea < 0 || ghostTimeInLastArea < 0)
      return false;
    difference = timeInLastArea - ghostTimeInLastArea;
    return true;
  }
  if (ghostEnteredHere < 0)
    return false;
  difference = now - ghostEnteredHere;
  return true;
}

// Which moment of the ghost to show. Whole run: the same run time. Each area:
// the ghost's time since it entered this area (the same visit number), plus
// the time since Parin entered it.
inline double ghostPlaybackTime(int mode, double runTime, double areaEnteredAt,
                                double ghostAreaEnteredAt) {
  if (mode == GhostEachArea)
    return ghostAreaEnteredAt < 0 ? -1 : ghostAreaEnteredAt + (runTime - areaEnteredAt);
  return runTime;
}

} // namespace gurumin
