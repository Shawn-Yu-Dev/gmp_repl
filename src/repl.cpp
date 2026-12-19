#include "gmp_repl/repl.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <functional>
#include <iomanip>
#include <istream>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include "gmp_repl/builtins.hpp"
#include "gmp_repl/formatter.hpp"

#ifdef GMP_REPL_HAVE_READLINE
// readline.h uses FILE without including <cstdio> itself.
#include <cstdio>
#include <readline/history.h>
#include <readline/readline.h>
#endif

namespace gmp_repl {
namespace {

std::string trimCopy(std::string_view text) {
  std::size_t begin = 0;
  while (begin < text.size() &&
         std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
    ++begin;
  }
  std::size_t end = text.size();
  while (end > begin &&
         std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
    --end;
  }
  return std::string(text.substr(begin, end - begin));
}

void stripCarriageReturn(std::string& line) {
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
}

std::vector<std::string> splitWhitespace(const std::string& text) {
  std::istringstream stream(text);
  std::vector<std::string> words;
  std::string word;
  while (stream >> word) {
    words.push_back(word);
  }
  return words;
}

const std::vector<std::string>& commandNames() {
  static const std::vector<std::string> names = {
      ":prec", ":mode", ":vars", ":del", ":clear",
      ":time", ":help", ":quit", ":q",
  };
  return names;
}

#ifdef GMP_REPL_HAVE_READLINE
std::vector<std::string> g_completionCandidates;
std::function<std::vector<std::string>(const std::string&, const std::string&)>
    g_completionProvider;

char* completionGenerator(const char* text, int state) {
  static std::size_t index = 0;
  if (state == 0) {
    index = 0;
  }
  const std::string prefix = text == nullptr ? std::string() : std::string(text);
  while (index < g_completionCandidates.size()) {
    const std::string& candidate = g_completionCandidates[index];
    ++index;
    if (candidate.compare(0, prefix.size(), prefix) == 0) {
      char* copy = static_cast<char*>(std::malloc(candidate.size() + 1));
      if (copy == nullptr) {
        return nullptr;
      }
      std::copy(candidate.begin(), candidate.end(), copy);
      copy[candidate.size()] = '\0';
      return copy;
    }
  }
  return nullptr;
}

char** completionCallback(const char* text, int start, int /*end*/) {
  rl_attempted_completion_over = 1;
  if (!g_completionProvider) {
    return nullptr;
  }

  const std::string line =
      rl_line_buffer == nullptr ? std::string() : std::string(rl_line_buffer);
  std::size_t startIndex = start > 0 ? static_cast<std::size_t>(start) : 0;
  if (startIndex > line.size()) {
    startIndex = line.size();
  }
  const std::string before = line.substr(0, startIndex);
  const std::string prefix = text == nullptr ? std::string() : std::string(text);

  g_completionCandidates = g_completionProvider(prefix, before);
  if (g_completionCandidates.empty()) {
    return nullptr;
  }
  return rl_completion_matches(text == nullptr ? "" : text,
                               completionGenerator);
}
#endif

}  // namespace

Repl::Repl() : evaluator_() {}

std::string Repl::prompt() const {
  const CalcContext& ctx = evaluator_.context();
  const char* modeName = "float";
  if (ctx.mode == ValueMode::Rational) {
    modeName = "rat";
  }
  return std::string("gmp_repl [") + modeName + ":" +
         std::to_string(ctx.decimalDigits) + "]> ";
}

void Repl::printHelp(std::ostream& out) const {
  out << "Commands:\n"
      << "  :prec <digits>      Set decimal precision (1.." << kMaxPrecision
      << ")\n"
      << "  :mode <float|rat>   Switch between floating-point and exact "
         "rational mode\n"
      << "  :vars               List variables\n"
      << "  :del <var>          Delete a variable\n"
      << "  :clear              Delete all variables\n"
      << "  :time               Toggle evaluation timing\n"
      << "  :help               Show this help\n"
      << "  :quit, :q           Exit (Ctrl+D also works)\n"
      << "Operators: + - * / ^ (right-associative), unary +/-, parentheses\n"
      << "Builtins: sqrt abs pow fact gcd lcm mod floor ceil pi exp ln sin cos\n"
      << "Examples: x = 2^100 | :mode rat | 1/3 + 1/6 | :prec 50 | pi(50)\n";
}

void Repl::printVariables(std::ostream& out) const {
  const auto& variables = evaluator_.variables();
  if (variables.empty()) {
    out << "(no variables)\n";
    return;
  }
  const CalcContext& ctx = evaluator_.context();
  for (const auto& entry : variables) {
    const Value shown =
        convert(entry.second, ctx.mode, ctx.bits());
    out << entry.first << " = "
        << formatValue(shown, ctx.decimalDigits) << '\n';
  }
}

Repl::CommandResult Repl::handleCommand(const std::string& line,
                                        std::ostream& out, std::ostream& err,
                                        bool& failed) {
  const std::vector<std::string> words = splitWhitespace(line);
  if (words.empty()) {
    return CommandResult::Continue;
  }
  const std::string& command = words.front();

  auto reportError = [&](const std::string& message) {
    err << "error: " << message << '\n';
    failed = true;
  };

  if (command == ":quit" || command == ":q") {
    if (words.size() != 1) {
      reportError("usage: " + command);
      return CommandResult::Continue;
    }
    return CommandResult::Quit;
  }

  if (command == ":prec") {
    if (words.size() != 2) {
      reportError("usage: :prec <digits>");
      return CommandResult::Continue;
    }
    const std::string& argument = words[1];
    bool valid = !argument.empty();
    unsigned long value = 0;
    for (const char ch : argument) {
      if (std::isdigit(static_cast<unsigned char>(ch)) == 0) {
        valid = false;
        break;
      }
      const unsigned long digit = static_cast<unsigned long>(ch - '0');
      if (value > (kMaxPrecision - digit) / 10UL) {
        valid = false;
        break;
      }
      value = value * 10UL + digit;
    }
    if (!valid || value < kMinPrecision || value > kMaxPrecision) {
      reportError("precision must be an integer between " +
                  std::to_string(kMinPrecision) + " and " +
                  std::to_string(kMaxPrecision));
      return CommandResult::Continue;
    }
    evaluator_.setPrecision(value);
    return CommandResult::Continue;
  }

  if (command == ":mode") {
    if (words.size() != 2) {
      reportError("usage: :mode <float|rat>");
      return CommandResult::Continue;
    }
    if (words[1] == "float") {
      evaluator_.setMode(ValueMode::Float);
    } else if (words[1] == "rat") {
      evaluator_.setMode(ValueMode::Rational);
    } else {
      reportError("unknown mode '" + words[1] +
                  "' (expected 'float' or 'rat')");
    }
    return CommandResult::Continue;
  }

  if (command == ":vars") {
    if (words.size() != 1) {
      reportError("usage: :vars");
      return CommandResult::Continue;
    }
    printVariables(out);
    return CommandResult::Continue;
  }

  if (command == ":del") {
    if (words.size() != 2) {
      reportError("usage: :del <var>");
      return CommandResult::Continue;
    }
    if (!evaluator_.removeVariable(words[1])) {
      reportError("no such variable: " + words[1]);
    }
    return CommandResult::Continue;
  }

  if (command == ":clear") {
    if (words.size() != 1) {
      reportError("usage: :clear");
      return CommandResult::Continue;
    }
    evaluator_.clearVariables();
    return CommandResult::Continue;
  }

  if (command == ":time") {
    if (words.size() != 1) {
      reportError("usage: :time");
      return CommandResult::Continue;
    }
    showTiming_ = !showTiming_;
    out << "timing: " << (showTiming_ ? "on" : "off") << '\n';
    return CommandResult::Continue;
  }

  if (command == ":help") {
    if (words.size() != 1) {
      reportError("usage: :help");
      return CommandResult::Continue;
    }
    printHelp(out);
    return CommandResult::Continue;
  }

  reportError("unknown command '" + command + "' (try :help)");
  return CommandResult::Continue;
}

Repl::CommandResult Repl::executeLine(const std::string& line,
                                      std::ostream& out, std::ostream& err,
                                      bool& failed) {
  failed = false;
  const std::string trimmed = trimCopy(line);
  if (trimmed.empty()) {
    return CommandResult::Continue;
  }
  if (trimmed.front() == ':') {
    return handleCommand(trimmed, out, err, failed);
  }

  const auto start = std::chrono::steady_clock::now();
  try {
    const EvaluationResult result = evaluator_.evaluate(trimmed);
    const std::string text =
        formatValue(result.value, evaluator_.context().decimalDigits);
    const auto end = std::chrono::steady_clock::now();

    out << text;
    if (showTiming_) {
      const double milliseconds =
          std::chrono::duration<double, std::milli>(end - start).count();
      std::ostringstream timing;
      timing << std::fixed << std::setprecision(3) << milliseconds;
      out << "  (" << timing.str() << " ms)";
    }
    out << '\n';
  } catch (const std::exception& error) {
    err << "error: " << error.what() << '\n';
    failed = true;
  } catch (...) {
    err << "error: unknown failure\n";
    failed = true;
  }
  return CommandResult::Continue;
}

std::vector<std::string> Repl::completionCandidates(
    const std::string& text, const std::string& before) const {
  std::vector<std::string> source;
  const std::string trimmedBefore = trimCopy(before);
  const std::vector<std::string> words = splitWhitespace(trimmedBefore);

  auto addVariables = [&]() {
    for (const auto& entry : evaluator_.variables()) {
      source.push_back(entry.first);
    }
  };
  auto addGeneral = [&]() {
    addVariables();
    for (const auto& name : builtinFunctionNames()) {
      source.push_back(name);
    }
  };

  if (trimmedBefore.empty()) {
    if (!text.empty() && text.front() == ':') {
      source = commandNames();
    } else {
      addGeneral();
    }
  } else if (!words.empty() && !words.front().empty() &&
             words.front().front() == ':') {
    if (words.size() == 1 && words.front() == ":mode") {
      source = {"float", "rat"};
    } else if (words.size() == 1 && words.front() == ":del") {
      addVariables();
    } else {
      return {};
    }
  } else if (!text.empty() && text.front() == ':') {
    source = commandNames();
  } else {
    addGeneral();
  }

  std::vector<std::string> result;
  for (const auto& candidate : source) {
    if (candidate.compare(0, text.size(), text) == 0 &&
        std::find(result.begin(), result.end(), candidate) == result.end()) {
      result.push_back(candidate);
    }
  }
  return result;
}

int Repl::run(std::istream& in, std::ostream& out, std::ostream& err,
              bool interactive) {
  if (interactive) {
    out << "gmp_repl - arbitrary-precision calculator (GMP)\n"
        << "Type :help for commands, :quit or Ctrl+D to exit.\n";
  }

#ifdef GMP_REPL_HAVE_READLINE
  if (interactive) {
    g_completionProvider =
        [this](const std::string& text, const std::string& before) {
          return completionCandidates(text, before);
        };
    (void)using_history();
    stifle_history(1000);
    rl_attempted_completion_function = completionCallback;

    bool finished = false;
    while (!finished) {
      char* raw = readline(prompt().c_str());
      if (raw == nullptr) {
        out << '\n';
        break;
      }
      std::string line(raw);
      std::free(raw);
      stripCarriageReturn(line);
      if (!trimCopy(line).empty()) {
        add_history(line.c_str());
      }
      bool lineFailed = false;
      if (executeLine(line, out, err, lineFailed) == CommandResult::Quit) {
        finished = true;
      }
    }

    rl_attempted_completion_function = nullptr;
    g_completionProvider = nullptr;
    return 0;
  }
#endif

  bool batchFailed = false;
  for (;;) {
    if (interactive) {
      out << prompt() << std::flush;
    }
    std::string line;
    if (!std::getline(in, line)) {
      if (interactive) {
        out << '\n';
      }
      break;
    }
    stripCarriageReturn(line);
    bool lineFailed = false;
    const CommandResult result = executeLine(line, out, err, lineFailed);
    if (lineFailed) {
      batchFailed = true;
    }
    if (result == CommandResult::Quit) {
      break;
    }
  }

  if (!interactive && batchFailed) {
    return 1;
  }
  return 0;
}

}  // namespace gmp_repl
