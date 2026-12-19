#pragma once

#include <iosfwd>
#include <string>
#include <vector>

#include "gmp_repl/parser.hpp"

namespace gmp_repl {

// Interactive / batch front end.
//
// interactive == true : prints a banner and prompts, uses GNU readline for
//                       history and completion when compiled in.
// interactive == false: reads one expression or command per line from `in`,
//                       prints no prompt/banner, and returns exit code 1 if
//                       any line failed. Evaluation continues after errors.
class Repl {
public:
  Repl();

  int run(std::istream& in, std::ostream& out, std::ostream& err,
          bool interactive);

private:
  enum class CommandResult {
    Continue,
    Quit,
  };

  CommandResult executeLine(const std::string& line, std::ostream& out,
                            std::ostream& err, bool& failed);
  CommandResult handleCommand(const std::string& line, std::ostream& out,
                              std::ostream& err, bool& failed);

  void printHelp(std::ostream& out) const;
  void printVariables(std::ostream& out) const;
  std::string prompt() const;

  std::vector<std::string> completionCandidates(
      const std::string& text, const std::string& before) const;

  Evaluator evaluator_;
  bool showTiming_ = false;
};

}  // namespace gmp_repl
