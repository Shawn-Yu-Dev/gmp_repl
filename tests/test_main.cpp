#include "test_harness.hpp"

#include <exception>
#include <iostream>
#include <string>

int main(int argc, char** argv) {
  const std::string filter = argc > 1 ? argv[1] : "";

  int passed = 0;
  int failed = 0;
  for (const test::TestCase& testCase : test::registry()) {
    if (!filter.empty() && testCase.suite != filter) {
      continue;
    }
    try {
      testCase.function();
      ++passed;
      std::cout << "[PASS] " << testCase.suite << "." << testCase.name
                << '\n';
    } catch (const std::exception& error) {
      ++failed;
      std::cerr << "[FAIL] " << testCase.suite << "." << testCase.name
                << ": " << error.what() << '\n';
    } catch (...) {
      ++failed;
      std::cerr << "[FAIL] " << testCase.suite << "." << testCase.name
                << ": unknown exception\n";
    }
  }

  if (passed + failed == 0) {
    std::cerr << "No tests matched filter '" << filter << "'\n";
    return 2;
  }

  std::cout << "Passed " << passed << " test(s), failed " << failed
            << " test(s).\n";
  return failed == 0 ? 0 : 1;
}
