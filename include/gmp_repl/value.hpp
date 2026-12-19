#pragma once

#include <gmpxx.h>

#include <stdexcept>
#include <string>

namespace gmp_repl {

enum class ValueMode {
  Float,
  Rational,
};

inline constexpr unsigned long kDefaultPrecision = 100UL;
inline constexpr unsigned long kMinPrecision = 1UL;
inline constexpr unsigned long kMaxPrecision = 1000000UL;
inline constexpr unsigned long kGuardBits = 64UL;

// All calculator failures (lexing, parsing, evaluation, commands) use this type.
class CalcError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

// Converts decimal digits to binary precision:
// ceil(digits * log2(10)) rounded up + 64 guard bits.
unsigned long decimalDigitsToBits(unsigned long digits) noexcept;

struct CalcContext {
  ValueMode mode = ValueMode::Float;
  unsigned long decimalDigits = kDefaultPrecision;

  unsigned long bits() const noexcept {
    return decimalDigitsToBits(decimalDigits);
  }
};

// A unified numeric value. Only the member matching mode() is meaningful.
// displayDigits() is an optional hint (used by pi(n)) that records how many
// significant decimal digits should be shown; 0 means "use the session
// precision".
class Value {
public:
  Value();

  static Value fromFloat(const mpf_class& value, unsigned long bits,
                         unsigned long displayDigits = 0);
  static Value fromRational(const mpq_class& value);

  static Value fromFloatString(const std::string& text, unsigned long bits,
                               unsigned long displayDigits = 0);
  static Value fromRationalString(const std::string& text);
  static Value fromDecimalString(const std::string& text, ValueMode mode,
                                 unsigned long bits);

  static Value fromInteger(long value, ValueMode mode, unsigned long bits);
  static Value zero(ValueMode mode, unsigned long bits);
  static Value one(ValueMode mode, unsigned long bits);

  ValueMode mode() const noexcept { return mode_; }
  unsigned long displayDigits() const noexcept { return displayDigits_; }

  const mpf_class& floatRef() const noexcept { return float_; }
  const mpq_class& rationalRef() const noexcept { return rational_; }

private:
  Value(ValueMode mode, const mpf_class& floatValue,
        const mpq_class& rationalValue, unsigned long displayDigits);

  ValueMode mode_;
  mpf_class float_;
  mpq_class rational_;
  unsigned long displayDigits_;
};

// Converts a value to the requested mode at the requested float precision.
// Converting float -> rational uses the exact binary value of the mpf.
Value convert(const Value& value, ValueMode mode, unsigned long bits);

// Arithmetic in the mode/precision described by ctx. Operands of the other
// mode are converted first. Division by zero and invalid powers throw
// CalcError.
Value addValues(const Value& lhs, const Value& rhs, const CalcContext& ctx);
Value subValues(const Value& lhs, const Value& rhs, const CalcContext& ctx);
Value mulValues(const Value& lhs, const Value& rhs, const CalcContext& ctx);
Value divValues(const Value& lhs, const Value& rhs, const CalcContext& ctx);
Value negateValue(const Value& value, const CalcContext& ctx);
Value powerValue(const Value& base, const Value& exponent, const CalcContext& ctx);

}  // namespace gmp_repl
