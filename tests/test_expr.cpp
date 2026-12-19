#include "test_harness.hpp"

#include <string>

#include "gmp_repl/formatter.hpp"
#include "gmp_repl/lexer.hpp"
#include "gmp_repl/parser.hpp"

namespace {

using gmp_repl::CalcContext;
using gmp_repl::Evaluator;
using gmp_repl::Value;
using gmp_repl::ValueMode;

mpf_class makeFloat(const std::string& text, unsigned long bits) {
  return Value::fromFloatString(text, bits).floatRef();
}

}  // namespace

TEST_CASE(expr, precedence_and_associativity_in_rational_mode) {
  Evaluator evaluator;
  evaluator.setMode(ValueMode::Rational);

  CHECK_EQ(test::evaluateText(evaluator, "1 + 2 * 3"), std::string("7"));
  CHECK_EQ(test::evaluateText(evaluator, "(1 + 2) * 3"), std::string("9"));
  CHECK_EQ(test::evaluateText(evaluator, "10 - 3 - 2"), std::string("5"));
  CHECK_EQ(test::evaluateText(evaluator, "8 / 4 / 2"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "1 + 8 / 4 / 2"), std::string("2"));
  CHECK_EQ(test::evaluateText(evaluator, "2 * 3 + 4 * 5"), std::string("26"));

  // Unary minus binds looser than '^', and '^' is right-associative.
  CHECK_EQ(test::evaluateText(evaluator, "-2^2"), std::string("-4"));
  CHECK_EQ(test::evaluateText(evaluator, "(-2)^2"), std::string("4"));
  CHECK_EQ(test::evaluateText(evaluator, "(-2)^3"), std::string("-8"));
  CHECK_EQ(test::evaluateText(evaluator, "2^3^2"), std::string("512"));
  CHECK_EQ(test::evaluateText(evaluator, "(2^3)^2"), std::string("64"));
  CHECK_EQ(test::evaluateText(evaluator, "2^-3"), std::string("1/8"));
  CHECK_EQ(test::evaluateText(evaluator, "-2^-2"), std::string("-1/4"));
  CHECK_EQ(test::evaluateText(evaluator, "2^+3"), std::string("8"));
  CHECK_EQ(test::evaluateText(evaluator, "+5"), std::string("5"));
  CHECK_EQ(test::evaluateText(evaluator, "2^0"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "0^0"), std::string("1"));
  CHECK_EQ(test::evaluateText(evaluator, "2^100"), std::string("1267650600228229401496703205376"));
}

TEST_CASE(expr, rational_reduction_and_exact_decimals) {
  Evaluator evaluator;
  evaluator.setMode(ValueMode::Rational);

  CHECK_EQ(test::evaluateText(evaluator, "1/3 + 1/6"), std::string("1/2"));
  CHECK_EQ(test::evaluateText(evaluator, "2/4"), std::string("1/2"));
  CHECK_EQ(test::evaluateText(evaluator, "2/4 + 1/4"), std::string("3/4"));
  CHECK_EQ(test::evaluateText(evaluator, "-6/8"), std::string("-3/4"));
  CHECK_EQ(test::evaluateText(evaluator, "100/50"), std::string("2"));
  CHECK_EQ(test::evaluateText(evaluator, "0.1 + 0.2"), std::string("3/10"));
  CHECK_EQ(test::evaluateText(evaluator, "1.5e-2"), std::string("3/200"));
  CHECK_EQ(test::evaluateText(evaluator, "1e3"), std::string("1000"));
  CHECK_EQ(test::evaluateText(evaluator, ".5"), std::string("1/2"));
  CHECK_EQ(test::evaluateText(evaluator, "5."), std::string("5"));
  CHECK_EQ(test::evaluateText(evaluator, "1.25e2"), std::string("125"));
  CHECK_EQ(test::evaluateText(evaluator, "-0.0"), std::string("0"));

  // formatRational canonicalizes even a non-canonical input.
  mpq_class raw;
  mpq_set_si(raw.get_mpq_t(), 6L, 8UL);
  CHECK_EQ(gmp_repl::formatRational(raw), std::string("3/4"));
  mpq_class integer;
  mpq_set_si(integer.get_mpq_t(), -4L, 2UL);
  CHECK_EQ(gmp_repl::formatRational(integer), std::string("-2"));
}

TEST_CASE(expr, float_precision_and_formatter) {
  Evaluator evaluator;
  evaluator.setPrecision(50);
  CHECK_EQ(test::evaluateText(evaluator, "1/3"),
           std::string("0.") + std::string(50, '3'));
  CHECK_EQ(test::evaluateText(evaluator, "0.1 + 0.2"), std::string("0.3"));
  CHECK_EQ(test::evaluateText(evaluator, "sqrt(2) * sqrt(2)"), std::string("2"));

  const unsigned long bits = evaluator.context().bits();
  const mpf_class x = makeFloat("123.456", bits);
  CHECK_EQ(gmp_repl::formatFloatDecimal(x, 6), std::string("123.456"));
  CHECK_EQ(gmp_repl::formatFloatDecimal(x, 4), std::string("123.5"));
  CHECK_EQ(gmp_repl::formatFloatDecimal(x, 2), std::string("120"));
  CHECK_EQ(gmp_repl::formatFloatScientific(x, 2), std::string("1.2e+02"));
  CHECK_EQ(gmp_repl::formatFloatScientific(x, 5), std::string("1.2346e+02"));

  const mpf_class small = makeFloat("0.0001234", bits);
  CHECK_EQ(gmp_repl::formatFloatAuto(small, 4), std::string("0.0001234"));
  CHECK_EQ(gmp_repl::formatFloatAuto(makeFloat("0.0001", bits), 10),
           std::string("0.0001"));
  CHECK_EQ(gmp_repl::formatFloatAuto(makeFloat("1e-5", bits), 10),
           std::string("1e-05"));
  CHECK_EQ(gmp_repl::formatFloatAuto(makeFloat("1e100", bits), 10),
           std::string("1e+100"));
  CHECK_EQ(gmp_repl::formatFloatAuto(makeFloat("-1.5e-7", bits), 10),
           std::string("-1.5e-07"));
  CHECK_EQ(gmp_repl::formatFloatAuto(makeFloat("123456789", bits), 5),
           std::string("1.2346e+08"));
  CHECK_EQ(gmp_repl::formatFloatAuto(makeFloat("0", bits), 10),
           std::string("0"));
  CHECK_EQ(gmp_repl::formatFloatScientific(makeFloat("-0.0", bits), 10),
           std::string("0"));
}

TEST_CASE(expr, variables_and_automatic_ans) {
  Evaluator evaluator;
  evaluator.setMode(ValueMode::Rational);

  const gmp_repl::EvaluationResult assignment = evaluator.evaluate("x = 2");
  CHECK(assignment.assignedVariable.has_value());
  CHECK_EQ(*assignment.assignedVariable, std::string("x"));
  CHECK_EQ(gmp_repl::formatValue(assignment.value, 100), std::string("2"));
  CHECK_EQ(test::evaluateText(evaluator, "ans"), std::string("2"));

  CHECK_EQ(test::evaluateText(evaluator, "x^10"), std::string("1024"));
  CHECK_EQ(test::evaluateText(evaluator, "ans"), std::string("1024"));

  CHECK_EQ(test::evaluateText(evaluator, "y = ans + x"), std::string("1026"));
  CHECK_EQ(test::evaluateText(evaluator, "ans"), std::string("1026"));
  CHECK_EQ(test::evaluateText(evaluator, "x"), std::string("2"));

  // A failed evaluation must not overwrite ans or create a partial variable.
  // Evaluating "x" above updated ans to 2; failures below must leave it at 2.
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "1/0"), "division by zero");
  CHECK_EQ(test::evaluateText(evaluator, "ans"), std::string("2"));
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "z = missing + 1"),
                    "undefined variable 'missing'");
  CHECK(evaluator.variables().find("z") == evaluator.variables().end());
  CHECK_EQ(test::evaluateText(evaluator, "ans"), std::string("2"));

  CHECK(evaluator.variables().count("x") == 1);
  CHECK(evaluator.removeVariable("x"));
  CHECK(!evaluator.removeVariable("x"));
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "x"),
                    "undefined variable 'x'");

  evaluator.clearVariables();
  CHECK(evaluator.variables().empty());
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "ans"),
                    "undefined variable 'ans'");
}

TEST_CASE(expr, mode_switch_and_precision_change) {
  Evaluator evaluator;
  evaluator.setPrecision(30);
  CHECK_EQ(test::evaluateText(evaluator, "1/3"),
           std::string("0.") + std::string(30, '3'));

  evaluator.setMode(ValueMode::Rational);
  CHECK_EQ(test::evaluateText(evaluator, "1/3 + 1/6"), std::string("1/2"));

  evaluator.setMode(ValueMode::Float);
  evaluator.setPrecision(10);
  CHECK_EQ(test::evaluateText(evaluator, "1/3"),
           std::string("0.") + std::string(10, '3'));

  CHECK_THROWS_WITH(evaluator.setPrecision(0), "precision must be");
  CHECK_THROWS_WITH(evaluator.setPrecision(gmp_repl::kMaxPrecision + 1),
                    "precision must be");
  CHECK_THROWS_WITH(Evaluator(CalcContext{ValueMode::Float, 0}),
                    "precision must be");
}

TEST_CASE(expr, division_by_zero_and_invalid_input) {
  Evaluator evaluator;

  CHECK_THROWS_WITH(test::evaluateText(evaluator, "1 / 0"), "division by zero");
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "0 / (2 - 2)"),
                    "division by zero");
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "0^-1"), "division by zero");
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "2^(1/2)"),
                    "exponent must be an integer");
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "2^1000001"),
                    "exponent is too large");

  evaluator.setMode(ValueMode::Rational);
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "1 / 0"), "division by zero");
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "0^-2"), "division by zero");
  CHECK_THROWS_WITH(test::evaluateText(evaluator, "2^(3/2)"),
                    "exponent must be an integer");

  evaluator.setMode(ValueMode::Float);
  CHECK_THROWS_WITH(evaluator.evaluate(""), "empty expression");
  CHECK_THROWS_WITH(evaluator.evaluate("1 +"), "expected expression");
  CHECK_THROWS_WITH(evaluator.evaluate("1 + * 2"), "expected expression");
  CHECK_THROWS_WITH(evaluator.evaluate("2 3"), "unexpected number");
  CHECK_THROWS_WITH(evaluator.evaluate("(1 + 2"), "expected ')'");
  CHECK_THROWS_WITH(evaluator.evaluate("1, 2"), "unexpected ','");
  CHECK_THROWS_WITH(evaluator.evaluate("x = "), "expected expression");
  CHECK_THROWS_WITH(evaluator.evaluate("1 = 2"), "unexpected '='");
  CHECK_THROWS_WITH(evaluator.evaluate("foo(2)"), "unknown function 'foo'");
  CHECK_THROWS_WITH(evaluator.evaluate("sqrt(4, 5)"),
                    "sqrt() expects 1 argument, got 2");
  CHECK_THROWS_WITH(evaluator.evaluate("1e"), "expected exponent digits");
  CHECK_THROWS_WITH(evaluator.evaluate("2 @ 3"), "invalid character '@'");
  CHECK_THROWS_WITH(evaluator.evaluate("sqrt = 3"),
                    "cannot assign to builtin function 'sqrt'");
  CHECK_THROWS_WITH(evaluator.evaluate("missing + 1"),
                    "undefined variable 'missing'");
  CHECK_THROWS_WITH(evaluator.evaluate("sqrt + 1"),
                    "built-in functions require parentheses");
}
