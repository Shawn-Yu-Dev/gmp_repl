#include <iostream>
#include <string_view>

#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif

#include "gmp_repl/repl.hpp"

namespace {

bool isInteractiveTerminal() {
#if defined(__unix__) || defined(__APPLE__)
  return ::isatty(STDIN_FILENO) != 0 && ::isatty(STDOUT_FILENO) != 0;
#else
  return false;
#endif
}

void printUsage(std::ostream& out) {
  out << "Usage: GMP_REPL [--help] [--version]\n"
      << "  With a terminal on stdin/stdout, starts the interactive REPL\n"
      << "  (GNU readline history and completion when available).\n"
      << "  With piped or redirected stdin, evaluates one expression or\n"
      << "  colon command per line and prints one result per line.\n";
}

}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; i++) {
    const std::string_view argument(argv[i]);
    if (argument == "--help" || argument == "-h") {
      printUsage(std::cout);
      return 0;
    }
    if (argument == "--version") {
      std::cout << "GMP_REPL 1.0.0\n";
      return 0;
    }
    std::cerr << "GMP_REPL: unknown option '" << argument << "'\n";
    printUsage(std::cerr);
    return 2;
  }

  gmp_repl::Repl repl;
  return repl.run(std::cin, std::cout, std::cerr, isInteractiveTerminal());
}
