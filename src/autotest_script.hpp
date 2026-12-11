#pragma once
// Unattended test scripts (pure part, unit tested). One command per line,
// '#' starts a comment:
//   wait <seconds>
//   press <button>... [seconds]   hold the buttons together (default 0.15 s),
//                                 then release them for 0.15 s
//   hold <button>... <seconds>    the same without the release gap
//   stick <x> <y> <seconds>       left stick, -1..1, y up
//   shot <name>                   save the next frame as <name>.png
//   until mode <n> <seconds>      wait for game mode n, at most <seconds>
//   until map <name> <seconds>    wait until the loaded map's name starts
//                                 with <name> (the log lists map changes)
//   log <text>
//   poke <rva> <byte>...          write bytes (hex) into the game's memory,
//                                 e.g. test text in one of its strings
//   quit
// Buttons: a b x y lb rb back start ls rs lt rt, and up down left right,
// which push the left stick (menus follow the stick, not the D-pad; a press
// moves one row).
#include <cctype>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace gurumin {
enum class AutotestCommand {
  Wait, Press, Hold, Stick, Shot, UntilMode, UntilMap, Log, Poke, Quit
};
// Bits 0-11: the DIJOYSTATE buttons in the game's order (A B X Y LB RB Back
// Start LS RS LT RT); bits 12-15: left stick up, down, left, right.
constexpr unsigned AutotestUp = 1u << 12, AutotestDown = 1u << 13, AutotestLeft = 1u << 14,
                   AutotestRight = 1u << 15;
struct AutotestStep {
  AutotestCommand command = AutotestCommand::Wait;
  unsigned buttons = 0;
  float x = 0, y = 0;
  double seconds = 0;
  int mode = 0;
  std::string text;      // shot and map names, log text, poke bytes
  unsigned address = 0;  // poke: the RVA
  int line = 0;
};
struct AutotestScript {
  std::vector<AutotestStep> steps;
  std::string error; // "line N: ..." for the first line that cannot be read
};
inline unsigned autotestButton(const std::string &name) {
  static const char *const names[] = {"a",  "b",  "x",     "y",  "lb", "rb",
                                      "back", "start", "ls", "rs", "lt", "rt",
                                      "up", "down", "left", "right"};
  for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); ++i)
    if (name == names[i])
      return 1u << i;
  return 0;
}
inline bool autotestNumber(const std::string &word, double &value) {
  if (word.empty())
    return false;
  char *end = nullptr;
  value = std::strtod(word.c_str(), &end);
  return end && !*end;
}
inline AutotestScript parseAutotestScript(const std::string &source) {
  AutotestScript script;
  std::istringstream lines(source);
  std::string raw;
  int number = 0;
  while (std::getline(lines, raw)) {
    ++number;
    auto hash = raw.find('#');
    std::string line = raw.substr(0, hash);
    std::istringstream in(line);
    std::vector<std::string> words;
    for (std::string word; in >> word;)
      words.push_back(word);
    if (words.empty())
      continue;
    std::string name = words[0];
    for (char &c : name)
      if (c >= 'A' && c <= 'Z')
        c = char(c + 32);
    AutotestStep step;
    step.line = number;
    auto fail = [&](const char *why) {
      script.error = "line " + std::to_string(number) + ": " + why;
      script.steps.clear();
      return script;
    };
    double value = 0;
    if (name == "wait") {
      if (words.size() != 2 || !autotestNumber(words[1], value) || value < 0)
        return fail("wait <seconds>");
      step.command = AutotestCommand::Wait;
      step.seconds = value;
    } else if (name == "press" || name == "hold") {
      step.command = name == "press" ? AutotestCommand::Press : AutotestCommand::Hold;
      step.seconds = .15;
      size_t last = words.size();
      if (last > 2 && autotestNumber(words[last - 1], value)) {
        if (value <= 0)
          return fail("the time must be positive");
        step.seconds = value;
        --last;
      } else if (name == "hold")
        return fail("hold <button>... <seconds>");
      for (size_t i = 1; i < last; ++i) {
        unsigned bit = autotestButton(words[i]);
        if (!bit)
          return fail("unknown button");
        step.buttons |= bit;
      }
      if (!step.buttons)
        return fail("no button");
    } else if (name == "stick") {
      double x = 0, y = 0;
      if (words.size() != 4 || !autotestNumber(words[1], x) || !autotestNumber(words[2], y) ||
          !autotestNumber(words[3], value) || value <= 0 || x < -1 || x > 1 || y < -1 || y > 1)
        return fail("stick <x> <y> <seconds>, x and y from -1 to 1");
      step.command = AutotestCommand::Stick;
      step.x = float(x);
      step.y = float(y);
      step.seconds = value;
    } else if (name == "shot") {
      if (words.size() != 2)
        return fail("shot <name>");
      for (char c : words[1])
        if (!(isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-'))
          return fail("shot names use letters, digits, - and _");
      step.command = AutotestCommand::Shot;
      step.text = words[1];
    } else if (name == "until") {
      double mode = 0;
      if (words.size() != 4 || !autotestNumber(words[3], value) || value <= 0 ||
          (words[1] != "mode" && words[1] != "map") ||
          (words[1] == "mode" && !autotestNumber(words[2], mode)))
        return fail("until mode <n> <seconds> or until map <name> <seconds>");
      step.command = words[1] == "mode" ? AutotestCommand::UntilMode : AutotestCommand::UntilMap;
      step.mode = int(mode);
      step.text = words[1] == "map" ? words[2] : "";
      step.seconds = value;
    } else if (name == "log") {
      auto start = line.find_first_not_of(" \t", line.find(words[0]) + words[0].size());
      step.command = AutotestCommand::Log;
      step.text = start == std::string::npos ? "" : line.substr(start);
      while (!step.text.empty() && (step.text.back() == ' ' || step.text.back() == '\r' ||
                                    step.text.back() == '\t'))
        step.text.pop_back();
    } else if (name == "poke") {
      auto hex = [](const std::string &word, unsigned limit, unsigned &value) {
        char *end = nullptr;
        unsigned long parsed = std::strtoul(word.c_str(), &end, 16);
        value = unsigned(parsed);
        return !word.empty() && end && !*end && parsed <= limit;
      };
      if (words.size() < 3 || !hex(words[1], 0x7fffffff, step.address))
        return fail("poke <rva> <byte>...");
      for (size_t i = 2; i < words.size(); ++i) {
        unsigned byte = 0;
        if (!hex(words[i], 0xff, byte))
          return fail("poke bytes are hex, 00 to ff");
        step.text.push_back(char(byte));
      }
      step.command = AutotestCommand::Poke;
    } else if (name == "quit") {
      step.command = AutotestCommand::Quit;
    } else {
      return fail("unknown command");
    }
    script.steps.push_back(step);
  }
  return script;
}
// The input a step asks for, `elapsed` seconds after it began.
struct AutotestInput {
  unsigned buttons = 0;
  float x = 0, y = 0;
  bool stick = false;
};
inline AutotestInput autotestInputAt(const AutotestStep &step, double elapsed) {
  AutotestInput input;
  bool held = elapsed < step.seconds;
  if ((step.command == AutotestCommand::Press || step.command == AutotestCommand::Hold) && held) {
    input.buttons = step.buttons & 0xfff;
    float x = (step.buttons & AutotestRight ? 1.f : 0.f) - (step.buttons & AutotestLeft ? 1.f : 0.f);
    float y = (step.buttons & AutotestUp ? 1.f : 0.f) - (step.buttons & AutotestDown ? 1.f : 0.f);
    if (x != 0 || y != 0) {
      input.stick = true;
      input.x = x;
      input.y = y;
    }
  }
  if (step.command == AutotestCommand::Stick && held) {
    input.stick = true;
    input.x = step.x;
    input.y = step.y;
  }
  return input;
}
// How long a step lasts when nothing else ends it (until mode ends early).
inline double autotestStepLength(const AutotestStep &step) {
  switch (step.command) {
  case AutotestCommand::Press:
    return step.seconds + .15;
  case AutotestCommand::Wait:
  case AutotestCommand::Hold:
  case AutotestCommand::Stick:
  case AutotestCommand::UntilMode:
  case AutotestCommand::UntilMap:
    return step.seconds;
  default:
    return 0;
  }
}
} // namespace gurumin
