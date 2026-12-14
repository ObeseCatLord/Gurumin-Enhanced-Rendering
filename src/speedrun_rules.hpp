#pragma once
// Speedrun timer (pure part, unit tested). A run follows the speedrun.com
// Any% rules for Gurumin: real time from confirming the name of a new game to
// Pino's "great" line before the credits, with a split at every stage clear
// point (or, if chosen, at every area change).
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace gurumin {
// SpeedrunTimer: off, shown on screen, or kept hidden for LiveSplit only.
constexpr int SpeedrunTimerOff = 0, SpeedrunTimerShown = 1, SpeedrunTimerHidden = 2;
inline bool validSpeedrunTimer(int mode) { return mode >= SpeedrunTimerOff && mode <= SpeedrunTimerHidden; }
// SpeedrunSplits: at stage clear points, or at every area (map) change.
constexpr int SpeedrunSplitsClears = 0, SpeedrunSplitsAreas = 1;
inline bool validSpeedrunSplits(int mode) { return mode == SpeedrunSplitsClears || mode == SpeedrunSplitsAreas; }

// The name entry (game mode 10) counts its state up from 10 once Enter
// confirms the name; before that it is 1 or 2.
constexpr int NameEntryMode = 10, NameEntryConfirmedState = 10, TitleMode = 0;
inline bool nameConfirmed(int mode, int previousState, int state) {
  return mode == NameEntryMode && previousState < NameEntryConfirmedState &&
         state >= NameEntryConfirmedState;
}
// Pino's "I just had a great idea!" in the last cutscene (GF_3c) is voice
// line d03_056_; the game opens each voice file when its line starts.
inline bool finalVoiceLine(const char *path) {
  if (!path)
    return false;
  const char *name = path;
  for (const char *p = path; *p; ++p)
    if (*p == '\\' || *p == '/')
      name = p + 1;
  const char final[] = "d03_056_";
  for (size_t i = 0; i < sizeof(final) - 1; ++i)
    if (std::tolower(static_cast<unsigned char>(name[i])) != final[i])
      return false;
  return true;
}

struct SpeedrunSplit {
  std::string name;
  double time = 0; // seconds since the run started
};

class SpeedrunRun {
public:
  enum class State { Idle, Running, Finished };

  void start(double now) {
    state_ = State::Running;
    startedAt_ = now;
    finishedAt_ = now;
    splits_.clear();
  }
  void split(const std::string &name, double now) {
    if (state_ == State::Running)
      splits_.push_back({name, now - startedAt_});
  }
  void finish(double now) {
    if (state_ != State::Running)
      return;
    finishedAt_ = now;
    splits_.push_back({"Credits", now - startedAt_});
    state_ = State::Finished;
  }
  // Back on the title screen: an unfinished run is abandoned.
  void reset() {
    if (state_ == State::Running) {
      state_ = State::Idle;
      splits_.clear();
    }
  }
  State state() const { return state_; }
  bool running() const { return state_ == State::Running; }
  double elapsed(double now) const {
    if (state_ == State::Idle)
      return 0;
    return (state_ == State::Running ? now : finishedAt_) - startedAt_;
  }
  const std::vector<SpeedrunSplit> &splits() const { return splits_; }

private:
  State state_ = State::Idle;
  double startedAt_ = 0, finishedAt_ = 0;
  std::vector<SpeedrunSplit> splits_;
};

// 9.5 -> "0:09.5", 3725.25 -> "1:02:05.2" (tenths, truncated like LiveSplit).
inline std::string speedrunTime(double seconds) {
  if (seconds < 0)
    seconds = 0;
  long long tenths = static_cast<long long>(std::floor(seconds * 10 + 1e-6));
  long long hours = tenths / 36000, minutes = tenths / 600 % 60, secs = tenths / 10 % 60;
  char text[32];
  if (hours)
    snprintf(text, sizeof(text), "%lld:%02lld:%02lld.%lld", hours, minutes, secs, tenths % 10);
  else
    snprintf(text, sizeof(text), "%lld:%02lld.%lld", minutes, secs, tenths % 10);
  return text;
}
// The difference to a best split: "-1.2", "+0:05.0" style, sign always shown.
inline std::string speedrunDelta(double seconds) {
  std::string sign = seconds < 0 ? "-" : "+";
  double size = std::fabs(seconds);
  if (size < 60) {
    char text[16];
    snprintf(text, sizeof(text), "%.1f", std::floor(size * 10 + 1e-6) / 10);
    return sign + text;
  }
  return sign + speedrunTime(size);
}

// Best runs are kept as text: one split per line, "<seconds>\t<name>".
inline std::string writeSpeedrunSplits(const std::vector<SpeedrunSplit> &splits) {
  std::string text;
  char time[32];
  for (const SpeedrunSplit &split : splits) {
    snprintf(time, sizeof(time), "%.3f", split.time);
    text += time;
    text += '\t';
    text += split.name;
    text += "\r\n";
  }
  return text;
}
inline std::vector<SpeedrunSplit> readSpeedrunSplits(const std::string &text) {
  std::vector<SpeedrunSplit> splits;
  std::istringstream lines(text);
  std::string line;
  while (std::getline(lines, line)) {
    if (!line.empty() && line.back() == '\r')
      line.pop_back();
    size_t tab = line.find('\t');
    if (tab == std::string::npos)
      continue;
    char *end = nullptr;
    double time = std::strtod(line.c_str(), &end);
    if (end != line.c_str() + tab || !(time >= 0))
      continue;
    splits.push_back({line.substr(tab + 1), time});
  }
  return splits;
}
// A finished run beats the best when it reached the credits sooner (or there
// is no finished best yet).
inline bool speedrunBeatsBest(const std::vector<SpeedrunSplit> &run, const std::vector<SpeedrunSplit> &best) {
  if (run.empty() || run.back().name != "Credits")
    return false;
  return best.empty() || best.back().name != "Credits" || run.back().time < best.back().time;
}
// The best run's time at the split with this number (0-based), if it has one.
inline bool speedrunBestAt(const std::vector<SpeedrunSplit> &best, size_t index, double &time) {
  if (index >= best.size())
    return false;
  time = best[index].time;
  return true;
}
} // namespace gurumin
