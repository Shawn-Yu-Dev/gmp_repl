#include "test_harness.hpp"

#include <string>

#include "gmp_repl/builtins.hpp"
#include "gmp_repl/formatter.hpp"
#include "gmp_repl/parser.hpp"

namespace {

using gmp_repl::Evaluator;
using gmp_repl::ValueMode;

const std::string kPi50 =
    "3.1415926535897932384626433832795028841971693993751";
const std::string kPi60 =
    "3.14159265358979323846264338327950288419716939937510582097494";
const std::string kPi100 =
    "3.141592653589793238462643383279502884197169399375105820974944592307"
    "816406286208998628034825342117068";

}  // namespace

TEST_CASE(math, chudnovsky_pi_check_digits_before_and_after) {
  Evaluator evaluator;  // default: float mode, 100 significant digits

  const gmp_repl::Value pi20 = evaluator.evaluate("pi(20)").value;
  CHECK_EQ(pi20.displayDigits(), 20UL);
  CHECK_EQ(gmp_repl::formatValue(pi20, evaluator.context().decimalDigits),
           std::string("3.1415926535897932385"));

  CHECK_EQ(test::evaluateText(evaluator, "pi(1)"), std::string("3"));
  CHECK_EQ(test::evaluateText(evaluator, "pi(2)"), std::string("3.1"));
  CHECK_EQ(test::evaluateText(evaluator, "pi(10)"),
           std::string("3.141592654"));
  CHECK_EQ(test::evaluateText(evaluator, "pi(20)"),
           std::string("3.1415926535897932385"));
  CHECK_EQ(test::evaluateText(evaluator, "pi(50)"), kPi50);
  CHECK_EQ(test::evaluateText(evaluator, "pi(60)"), kPi60);
  CHECK_EQ(test::evaluateText(evaluator, "pi(100)"), kPi100);
  CHECK_EQ(test::evaluateText(evaluator, "pi()"), kPi100);

  // The digits around the 50-digit boundary must both be right: pi(60)
  // starts with pi(50) and continues with the next ten known digits.
  const std::string pi60 = test::evaluateText(evaluator, "pi(60)");
  CHECK_EQ(pi60.substr(0, kPi50.size()), kPi50);
  CHECK_EQ(pi60.substr(kPi50.size()), std::string("0582097494"));

  // pi(n) honours n even when the session precision is smaller, and pi()
  // follows a changed :prec.
  evaluator.setPrecision(30);
  CHECK_EQ(test::evaluateText(evaluator, "pi()"),
           std::string("3.14159265358979323846264338328"));
  CHECK_EQ(test::evaluateText(evaluator, "pi(50)"), kPi50);

  CHECK_THROWS_WITH(evaluator.evaluate("pi(0)"), "positive integer");
  CHECK_THROWS_WITH(evaluator.evaluate("pi(-3)"), "positive integer");
  CHECK_THROWS_WITH(evaluator.evaluate("pi(1.5)"), "positive integer");
  CHECK_THROWS_WITH(evaluator.evaluate("pi(1, 2)"), "expects 0 or 1");

  evaluator.setMode(ValueMode::Rational);
  CHECK_THROWS_WITH(evaluator.evaluate("pi()"), "float mode");
}

TEST_CASE(math, rational_builtins) {
  Evaluator evaluator;
  evaluator.setMode(ValueMode::Rational);

  CHECK_EQ(test::evaluateText(evaluator, "sqrt(9/16)"), std::string("3/4"));
  CHECK_EQ(test::evaluateText(evaluator, "sqrt(0)"), std::string("0"));
  CHECK_THROWS_WITH(evaluator.evaluate("sqrt(2)"), "not rational");
  CHECK_THROWS_WITH(evaluator.evaluate("sqrt(-1)"), "non-negative");

  CHECK_EQ(test::evaluateText(evaluator, "abs(-7/3)"), std::string("7/3"));
  CHECK_EQ(test::evaluateText(evaluator, "pow(2, -3)"), std::string("1/8"));
  CHECK_EQ(test::evaluateText(evaluator, "pow(2, 3)"), std::string("8"));
  CHECK_EQ(test::evaluateText(evaluator, "pow(0, 0)"), std::string("1"));

  CHECK_EQ(test::evaluateText(evaluator, "fact(0)"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "fact(20)"),
           std::string("2432902008176640000"));
  CHECK_THROWS_WITH(evaluator.evaluate("fact(-1)"), "non-negative integer");
  CHECK_THROWS_WITH(evaluator.evaluate("fact(3/2)"), "non-negative integer");

  CHECK_EQ(test::evaluateText(evaluator, "gcd(48, 180)"), std::string("12"));
  CHECK_EQ(test::evaluateText(evaluator, "gcd(-48, 180)"), std::string("12"));
  CHECK_EQ(test::evaluateText(evaluator, "lcm(12, 18)"), std::string("36"));
  CHECK_EQ(test::evaluateText(evaluator, "lcm(0, 5)"), std::string("0"));
  CHECK_THROWS_WITH(evaluator.evaluate("gcd(3/2, 2)"), "must be integers");

  CHECK_EQ(test::evaluateText(evaluator, "mod(7, 3)"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "mod(-7, 3)"), std::string("2"));
  CHECK_EQ(test::evaluateText(evaluator, "mod(7, -3)"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "mod(-7, -3)"), std::string("2"));
  CHECK_THROWS_WITH(evaluator.evaluate("mod(1, 0)"), "modulo by zero");

  CHECK_EQ(test::evaluateText(evaluator, "floor(-7/2)"), std::string("-4"));
  CHECK_EQ(test::evaluateText(evaluator, "ceil(-7/2)"), std::string("-3"));
  CHECK_EQ(test::evaluateText(evaluator, "floor(5/2)"), std::string("2"));
  CHECK_EQ(test::evaluateText(evaluator, "ceil(5/2)"), std::string("3"));
  CHECK_EQ(test::evaluateText(evaluator, "floor(4/2)"), std::string("2"));

  CHECK_THROWS_WITH(evaluator.evaluate("exp(1)"), "float mode");
  CHECK_THROWS_WITH(evaluator.evaluate("ln(1)"), "float mode");
  CHECK_THROWS_WITH(evaluator.evaluate("sin(1)"), "float mode");
  CHECK_THROWS_WITH(evaluator.evaluate("cos(1)"), "float mode");
}

TEST_CASE(math, float_builtin_functions) {
  Evaluator evaluator;
  evaluator.setPrecision(50);

  CHECK_EQ(test::evaluateText(evaluator, "sqrt(2)"),
           std::string("1.4142135623730950488016887242096980785696718753769"));
  CHECK_EQ(test::evaluateText(evaluator, "sqrt(0)"), std::string("0"));
  CHECK_THROWS_WITH(evaluator.evaluate("sqrt(-1)"), "non-negative");

  CHECK_EQ(test::evaluateText(evaluator, "abs(-3.5)"), std::string("3.5"));
  CHECK_EQ(test::evaluateText(evaluator, "pow(2, 10)"), std::string("1024"));
  CHECK_EQ(test::evaluateText(evaluator, "pow(2, -2)"), std::string("0.25"));
  CHECK_EQ(test::evaluateText(evaluator, "fact(5)"), std::string("120"));
  CHECK_EQ(test::evaluateText(evaluator, "gcd(48.0, 180.0)"), std::string("12"));
  CHECK_EQ(test::evaluateText(evaluator, "lcm(4, 6)"), std::string("12"));
  CHECK_EQ(test::evaluateText(evaluator, "mod(-7, 3)"), std::string("2"));
  CHECK_EQ(test::evaluateText(evaluator, "floor(-2.3)"), std::string("-3"));
  CHECK_EQ(test::evaluateText(evaluator, "ceil(-2.3)"), std::string("-2"));
  CHECK_EQ(test::evaluateText(evaluator, "floor(3.5)"), std::string("3"));
  CHECK_EQ(test::evaluateText(evaluator, "ceil(3.5)"), std::string("4"));

  CHECK_THROWS_WITH(evaluator.evaluate("gcd(1.5, 2)"), "must be integers");
  CHECK_THROWS_WITH(evaluator.evaluate("mod(1.5, 2)"), "must be integers");
  CHECK_THROWS_WITH(evaluator.evaluate("fact(100001)"), "too large");
  CHECK_THROWS_WITH(evaluator.evaluate("exp(1, 2)"), "expects 1 argument");
}

TEST_CASE(math, exp_and_ln) {
  Evaluator evaluator;
  evaluator.setPrecision(50);

  CHECK_EQ(test::evaluateText(evaluator, "exp(0)"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "exp(1)"),
           std::string("2.7182818284590452353602874713526624977572470937"));
  CHECK_EQ(test::evaluateText(evaluator, "ln(1)"), std::string("0"));
  CHECK_EQ(test::evaluateText(evaluator, "ln(2)"),
           std::string("0.69314718055994530941723212145817656807550013436026"));
  CHECK_EQ(test::evaluateText(evaluator, "ln(10)"),
           std::string("2.3025850929940456840179914546843642076011014886288"));

  CHECK_THROWS_WITH(evaluator.evaluate("ln(0)"), "must be positive");
  CHECK_THROWS_WITH(evaluator.evaluate("ln(-1)"), "must be positive");
  CHECK_THROWS_WITH(evaluator.evaluate("exp(1e15)"), "out of range");

  evaluator.setPrecision(60);
  // Identities exercise reduction, scaling and series convergence together.
  CHECK(test::floatAbsLess(evaluator, "ln(exp(1)) - 1", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "exp(ln(2)) - 2", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "exp(0.5)^2 - exp(1)", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "ln(0.5) + ln(2)", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "ln(4) - 2 * ln(2)", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "ln(exp(1000)) - 1000", "1e-50"));
  CHECK(test::floatAbsLess(
      evaluator,
      "ln(1.0000000001) - 9.9999999995000000000333333333308333333335333333333e-11",
      "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "exp(2) * exp(-2) - 1", "1e-55"));
}

TEST_CASE(math, sin_and_cos) {
  Evaluator evaluator;
  evaluator.setPrecision(50);

  CHECK_EQ(test::evaluateText(evaluator, "sin(0)"), std::string("0"));
  CHECK_EQ(test::evaluateText(evaluator, "cos(0)"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "sin(1)"),
           std::string("0.84147098480789650665250232163029899962256306079837"));
  CHECK_EQ(test::evaluateText(evaluator, "cos(1)"),
           std::string("0.54030230586813971740093660744297660373231042061792"));
  CHECK_EQ(test::evaluateText(evaluator, "sin(10)"),
           std::string("-0.54402111088936981340474766185137728168364301291622"));
  CHECK_EQ(test::evaluateText(evaluator, "cos(10)"),
           std::string("-0.83907152907645245225886394782406483451993016513317"));
  CHECK_EQ(test::evaluateText(evaluator, "sin(1000)"),
           std::string("0.82687954053200256025588742910921814121272496784779"));
  CHECK_EQ(test::evaluateText(evaluator, "cos(1000)"),
           std::string("0.5623790762907029910782492266053959687558118217382"));

  evaluator.setPrecision(60);
  CHECK(test::floatAbsLess(evaluator, "sin(1)^2 + cos(1)^2 - 1", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "sin(-1) + sin(1)", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "cos(-1) - cos(1)", "1e-55"));
  CHECK(test::floatAbsLess(evaluator, "sin(pi(80) / 6) - 0.5", "1e-50"));
  CHECK(test::floatAbsLess(evaluator, "cos(pi(80) / 3) - 0.5", "1e-50"));
  CHECK(test::floatAbsLess(evaluator, "sin(pi(80) / 2) - 1", "1e-50"));
  CHECK(test::floatAbsLess(evaluator, "cos(pi(80)) + 1", "1e-50"));
  CHECK(test::floatAbsLess(evaluator, "sin(pi(80))", "1e-50"));
  CHECK(test::floatAbsLess(evaluator, "sin(1e6)^2 + cos(1e6)^2 - 1", "1e-50"));
  CHECK_THROWS_WITH(evaluator.evaluate("sin(1e1000000 * 1e1000000)"), "too large");
}
