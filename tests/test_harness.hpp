#pragma once

#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

#include "gmp_repl/formatter.hpp"
#include "gmp_repl/parser.hpp"

namespace test {

struct Failure : std::runtime_error {
  using std::runtime_error::runtime_error;
};

struct TestCase {
  std::string suite;
  std::string name;
  void (*function)();
};

inline std::vector<TestCase>& registry() {
  static std::vector<TestCase> cases;
  return cases;
}

struct Registrar {
  Registrar(const char* suite, const char* name, void (*function)()) {
    registry().push_back(TestCase{suite, name, function});
  }
};

inline std::string evaluateText(gmp_repl::Evaluator& evaluator,
                                const std::string& expression) {
  const gmp_repl::EvaluationResult result = evaluator.evaluate(expression);
  return gmp_repl::formatValue(result.value,
                               evaluator.context().decimalDigits);
}

// True when |expression| < threshold (both evaluated in float mode).
inline bool floatAbsLess(gmp_repl::Evaluator& evaluator,
                         const std::string& expression,
                         const std::string& threshold) {
  const unsigned long bits = evaluator.context().bits();
  const gmp_repl::Value value = evaluator.evaluate(expression).value;
  const gmp_repl::Value limit =
      gmp_repl::Value::fromFloatString(threshold, bits);
  mpf_class absolute(0, bits);
  mpf_abs(absolute.get_mpf_t(), value.floatRef().get_mpf_t());
  return mpf_cmp(absolute.get_mpf_t(), limit.floatRef().get_mpf_t()) < 0;
}

}  // namespace test

#define TEST_CASE(suite, name)                                              \
  static void test_##suite##_##name();                                      \
  static ::test::Registrar registrar_##suite##_##name(                      \
      #suite, #name, &test_##suite##_##name);                               \
  static void test_##suite##_##name()

#define CHECK(condition)                                                    \
  do {                                                                      \
    if (!(condition)) {                                                     \
      std::ostringstream message;                                           \
      message << __FILE__ << ":" << __LINE__                                \
              << ": CHECK failed: " << #condition;                          \
      throw ::test::Failure(message.str());                                 \
    }                                                                       \
  } while (false)

#define CHECK_EQ(actual, expected)                                          \
  do {                                                                      \
    const auto& actualValue = (actual);                                     \
    const auto& expectedValue = (expected);                                 \
    if (!(actualValue == expectedValue)) {                                  \
      std::ostringstream message;                                           \
      message << __FILE__ << ":" << __LINE__ << ": CHECK_EQ failed: "       \
              << #actual << " == " << #expected << " (got '"                \
              << actualValue << "', expected '" << expectedValue << "')";   \
      throw ::test::Failure(message.str());                                 \
    }                                                                       \
  } while (false)

#define CHECK_THROWS_WITH(expression, needle)                               \
  do {                                                                      \
    bool caught = false;                                                    \
    try {                                                                   \
      (void)(expression);                                                   \
    } catch (const ::gmp_repl::CalcError& error) {                          \
      caught = true;                                                        \
      const std::string message = error.what();                             \
      const std::string expectedNeedle = (needle);                          \
      if (message.find(expectedNeedle) == std::string::npos) {              \
        std::ostringstream failure;                                         \
        failure << __FILE__ << ":" << __LINE__                              \
                << ": exception message '" << message                       \
                << "' does not contain '" << expectedNeedle << "'";         \
        throw ::test::Failure(failure.str());                               \
      }                                                                     \
    } catch (const std::exception& error) {                                 \
      std::ostringstream failure;                                           \
      failure << __FILE__ << ":" << __LINE__                                \
              << ": wrong exception type: " << error.what();                \
      throw ::test::Failure(failure.str());                                 \
    } catch (...) {                                                         \
      std::ostringstream failure;                                           \
      failure << __FILE__ << ":" << __LINE__                                \
              << ": wrong (non-std) exception type";                        \
      throw ::test::Failure(failure.str());                                 \
    }                                                                       \
    if (!caught) {                                                          \
      std::ostringstream failure;                                           \
      failure << __FILE__ << ":" << __LINE__                                \
              << ": expected CalcError containing '" << (needle)            \
              << "', but nothing was thrown";                               \
      throw ::test::Failure(failure.str());                                 \
    }                                                                       \
  } while (false)
