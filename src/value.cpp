#include "gmp_repl/value.hpp"

#include <cctype>
#include <cmath>
#include <string>

namespace gmp_repl {
namespace {

constexpr unsigned long kMaxDecimalExponent = 1000000UL;
constexpr unsigned long kMaxPowerExponent = 1000000UL;

struct DecimalParts {
  bool negative = false;
  std::string digits;              // mantissa digits with the point removed
  unsigned long fractionalDigits = 0;
  long effectiveExponent = 0;      // power of ten applied to `digits`
};

[[noreturn]] void invalidNumber(const std::string& text,
                                const std::string& reason) {
  throw CalcError("invalid number '" + text + "': " + reason);
}

// Parses a decimal/scientific literal. This performs the syntax and range
// checks for both modes; rationals are built exactly from the digits, floats
// are delegated to mpf_set_str after the exponent has been validated.
DecimalParts parseDecimal(const std::string& text) {
  DecimalParts parts;
  if (text.empty()) {
    invalidNumber(text, "empty literal");
  }

  std::size_t i = 0;
  if (text[i] == '+' || text[i] == '-') {
    parts.negative = (text[i] == '-');
    ++i;
  }

  std::string integerDigits;
  std::string fractionDigits;
  while (i < text.size() &&
         std::isdigit(static_cast<unsigned char>(text[i])) != 0) {
    integerDigits.push_back(text[i]);
    ++i;
  }
  if (i < text.size() && text[i] == '.') {
    ++i;
    while (i < text.size() &&
           std::isdigit(static_cast<unsigned char>(text[i])) != 0) {
      fractionDigits.push_back(text[i]);
      ++i;
    }
  }
  if (integerDigits.empty() && fractionDigits.empty()) {
    invalidNumber(text, "expected digits");
  }

  long explicitExponent = 0;
  if (i < text.size() && (text[i] == 'e' || text[i] == 'E')) {
    ++i;
    bool exponentNegative = false;
    if (i < text.size() && (text[i] == '+' || text[i] == '-')) {
      exponentNegative = (text[i] == '-');
      ++i;
    }
    if (i >= text.size() ||
        std::isdigit(static_cast<unsigned char>(text[i])) == 0) {
      invalidNumber(text, "expected exponent digits");
    }
    unsigned long exponentMagnitude = 0;
    while (i < text.size() &&
           std::isdigit(static_cast<unsigned char>(text[i])) != 0) {
      const unsigned long digit =
          static_cast<unsigned long>(text[i] - '0');
      if (exponentMagnitude >
          (kMaxDecimalExponent - digit) / 10UL) {
        throw CalcError("number exponent is too large: '" + text + "'");
      }
      exponentMagnitude = exponentMagnitude * 10UL + digit;
      ++i;
    }
    explicitExponent = exponentNegative
                           ? -static_cast<long>(exponentMagnitude)
                           : static_cast<long>(exponentMagnitude);
  }

  if (i != text.size()) {
    invalidNumber(text, "unexpected character");
  }

  parts.digits = integerDigits + fractionDigits;
  parts.fractionalDigits = fractionDigits.size();
  const long effective =
      explicitExponent - static_cast<long>(parts.fractionalDigits);
  if (effective > static_cast<long>(kMaxDecimalExponent) ||
      effective < -static_cast<long>(kMaxDecimalExponent)) {
    throw CalcError("number exponent is too large: '" + text + "'");
  }
  parts.effectiveExponent = effective;
  return parts;
}

Value rationalFromParts(const DecimalParts& parts) {
  mpz_class numerator;
  if (mpz_set_str(numerator.get_mpz_t(), parts.digits.c_str(), 10) != 0) {
    throw CalcError("invalid decimal literal");
  }
  if (parts.negative) {
    mpz_neg(numerator.get_mpz_t(), numerator.get_mpz_t());
  }
  if (mpz_sgn(numerator.get_mpz_t()) == 0) {
    return Value::zero(ValueMode::Rational, 64UL);
  }

  mpz_class denominator;
  mpz_set_ui(denominator.get_mpz_t(), 1UL);
  if (parts.effectiveExponent > 0) {
    mpz_class scale;
    mpz_ui_pow_ui(scale.get_mpz_t(), 10UL,
                  static_cast<unsigned long>(parts.effectiveExponent));
    mpz_mul(numerator.get_mpz_t(), numerator.get_mpz_t(), scale.get_mpz_t());
  } else if (parts.effectiveExponent < 0) {
    mpz_ui_pow_ui(denominator.get_mpz_t(), 10UL,
                  static_cast<unsigned long>(-parts.effectiveExponent));
  }

  mpq_class value(numerator, denominator);
  value.canonicalize();
  return Value::fromRational(value);
}

Value makeFloatResult(const mpf_class& value, unsigned long bits) {
  return Value::fromFloat(value, bits);
}

Value makeRationalResult(const mpq_class& value) {
  return Value::fromRational(value);
}

struct ParsedExponent {
  bool negative = false;
  unsigned long magnitude = 0;
};

// Extracts an integer exponent from either numeric mode. Only small
// non-negative magnitudes are accepted; the sign is returned separately.
ParsedExponent parseIntegerExponent(const Value& exponent) {
  mpz_class integer;

  if (exponent.mode() == ValueMode::Rational) {
    const mpq_class& q = exponent.rationalRef();
    if (mpz_cmp_ui(mpq_denref(q.get_mpq_t()), 1UL) != 0) {
      throw CalcError("exponent must be an integer");
    }
    mpz_set(integer.get_mpz_t(), mpq_numref(q.get_mpq_t()));
  } else {
    const mpf_class& f = exponent.floatRef();
    if (mpf_integer_p(f.get_mpf_t()) == 0) {
      throw CalcError("exponent must be an integer");
    }
    if (mpf_sgn(f.get_mpf_t()) != 0) {
      const double approximate = mpf_get_d(f.get_mpf_t());
      if (!std::isfinite(approximate) ||
          std::fabs(approximate) >
              static_cast<double>(kMaxPowerExponent) + 1.0) {
        throw CalcError("exponent is too large (maximum " +
                        std::to_string(kMaxPowerExponent) + ")");
      }
    }
    mpz_set_f(integer.get_mpz_t(), f.get_mpf_t());
  }

  ParsedExponent result;
  result.negative = (mpz_sgn(integer.get_mpz_t()) < 0);
  mpz_class magnitude;
  mpz_abs(magnitude.get_mpz_t(), integer.get_mpz_t());
  if (mpz_fits_ulong_p(magnitude.get_mpz_t()) == 0) {
    throw CalcError("exponent is too large (maximum " +
                    std::to_string(kMaxPowerExponent) + ")");
  }
  result.magnitude = mpz_get_ui(magnitude.get_mpz_t());
  if (result.magnitude > kMaxPowerExponent) {
    throw CalcError("exponent is too large (maximum " +
                    std::to_string(kMaxPowerExponent) + ")");
  }
  return result;
}

}  // namespace

unsigned long decimalDigitsToBits(unsigned long digits) noexcept {
  if (digits == 0) {
    digits = 1;
  }
  // ceil(digits * 3.322) + 64. 3.322 is slightly above log2(10) = 3.321928...
  const unsigned long whole = digits / 1000UL;
  const unsigned long remainder = digits % 1000UL;
  return whole * 3322UL + (remainder * 3322UL + 999UL) / 1000UL +
         kGuardBits;
}

Value::Value()
    : mode_(ValueMode::Float),
      float_(0, decimalDigitsToBits(kDefaultPrecision)),
      rational_(0),
      displayDigits_(0) {}

Value::Value(ValueMode mode, const mpf_class& floatValue,
             const mpq_class& rationalValue, unsigned long displayDigits)
    : mode_(mode),
      float_(floatValue),
      rational_(rationalValue),
      displayDigits_(displayDigits) {}

Value Value::fromFloat(const mpf_class& value, unsigned long bits,
                       unsigned long displayDigits) {
  if (bits == 0) {
    bits = kGuardBits;
  }
  mpf_class rounded(0, bits);
  mpf_set(rounded.get_mpf_t(), value.get_mpf_t());
  mpq_class rationalZero;
  return Value(ValueMode::Float, rounded, rationalZero, displayDigits);
}

Value Value::fromRational(const mpq_class& value) {
  mpq_class canonical(value);
  canonical.canonicalize();
  mpf_class unused(0, kGuardBits);
  return Value(ValueMode::Rational, unused, canonical, 0);
}

Value Value::fromFloatString(const std::string& text, unsigned long bits,
                             unsigned long displayDigits) {
  (void)parseDecimal(text);
  if (bits == 0) {
    bits = kGuardBits;
  }
  mpf_class parsed(0, bits);
  if (mpf_set_str(parsed.get_mpf_t(), text.c_str(), 10) != 0) {
    throw CalcError("invalid number '" + text + "'");
  }
  return fromFloat(parsed, bits, displayDigits);
}

Value Value::fromRationalString(const std::string& text) {
  const DecimalParts parts = parseDecimal(text);
  return rationalFromParts(parts);
}

Value Value::fromDecimalString(const std::string& text, ValueMode mode,
                               unsigned long bits) {
  if (mode == ValueMode::Float) {
    return fromFloatString(text, bits);
  }
  return fromRationalString(text);
}

Value Value::fromInteger(long value, ValueMode mode, unsigned long bits) {
  if (mode == ValueMode::Float) {
    if (bits == 0) {
      bits = kGuardBits;
    }
    mpf_class result(0, bits);
    mpf_set_si(result.get_mpf_t(), value);
    return fromFloat(result, bits);
  }
  mpq_class result;
  mpq_set_si(result.get_mpq_t(), value, 1UL);
  return fromRational(result);
}

Value Value::zero(ValueMode mode, unsigned long bits) {
  return fromInteger(0L, mode, bits);
}

Value Value::one(ValueMode mode, unsigned long bits) {
  return fromInteger(1L, mode, bits);
}

Value convert(const Value& value, ValueMode mode, unsigned long bits) {
  if (mode == ValueMode::Float) {
    if (bits == 0) {
      bits = kGuardBits;
    }
    if (value.mode() == ValueMode::Float) {
      return Value::fromFloat(value.floatRef(), bits, value.displayDigits());
    }
    mpf_class converted(0, bits);
    mpf_set_q(converted.get_mpf_t(), value.rationalRef().get_mpq_t());
    return Value::fromFloat(converted, bits, 0);
  }

  if (value.mode() == ValueMode::Rational) {
    return value;
  }
  mpq_class converted;
  mpq_set_f(converted.get_mpq_t(), value.floatRef().get_mpf_t());
  converted.canonicalize();
  return Value::fromRational(converted);
}

Value addValues(const Value& lhs, const Value& rhs, const CalcContext& ctx) {
  const unsigned long bits = ctx.bits();
  if (ctx.mode == ValueMode::Float) {
    const Value a = convert(lhs, ValueMode::Float, bits);
    const Value b = convert(rhs, ValueMode::Float, bits);
    mpf_class result(0, bits);
    mpf_add(result.get_mpf_t(), a.floatRef().get_mpf_t(),
            b.floatRef().get_mpf_t());
    return makeFloatResult(result, bits);
  }
  const Value a = convert(lhs, ValueMode::Rational, bits);
  const Value b = convert(rhs, ValueMode::Rational, bits);
  mpq_class result;
  mpq_add(result.get_mpq_t(), a.rationalRef().get_mpq_t(),
          b.rationalRef().get_mpq_t());
  result.canonicalize();
  return makeRationalResult(result);
}

Value subValues(const Value& lhs, const Value& rhs, const CalcContext& ctx) {
  const unsigned long bits = ctx.bits();
  if (ctx.mode == ValueMode::Float) {
    const Value a = convert(lhs, ValueMode::Float, bits);
    const Value b = convert(rhs, ValueMode::Float, bits);
    mpf_class result(0, bits);
    mpf_sub(result.get_mpf_t(), a.floatRef().get_mpf_t(),
            b.floatRef().get_mpf_t());
    return makeFloatResult(result, bits);
  }
  const Value a = convert(lhs, ValueMode::Rational, bits);
  const Value b = convert(rhs, ValueMode::Rational, bits);
  mpq_class result;
  mpq_sub(result.get_mpq_t(), a.rationalRef().get_mpq_t(),
          b.rationalRef().get_mpq_t());
  result.canonicalize();
  return makeRationalResult(result);
}

Value mulValues(const Value& lhs, const Value& rhs, const CalcContext& ctx) {
  const unsigned long bits = ctx.bits();
  if (ctx.mode == ValueMode::Float) {
    const Value a = convert(lhs, ValueMode::Float, bits);
    const Value b = convert(rhs, ValueMode::Float, bits);
    mpf_class result(0, bits);
    mpf_mul(result.get_mpf_t(), a.floatRef().get_mpf_t(),
            b.floatRef().get_mpf_t());
    return makeFloatResult(result, bits);
  }
  const Value a = convert(lhs, ValueMode::Rational, bits);
  const Value b = convert(rhs, ValueMode::Rational, bits);
  mpq_class result;
  mpq_mul(result.get_mpq_t(), a.rationalRef().get_mpq_t(),
          b.rationalRef().get_mpq_t());
  result.canonicalize();
  return makeRationalResult(result);
}

Value divValues(const Value& lhs, const Value& rhs, const CalcContext& ctx) {
  const unsigned long bits = ctx.bits();
  if (ctx.mode == ValueMode::Float) {
    const Value a = convert(lhs, ValueMode::Float, bits);
    const Value b = convert(rhs, ValueMode::Float, bits);
    if (mpf_sgn(b.floatRef().get_mpf_t()) == 0) {
      throw CalcError("division by zero");
    }
    mpf_class result(0, bits);
    mpf_div(result.get_mpf_t(), a.floatRef().get_mpf_t(),
            b.floatRef().get_mpf_t());
    return makeFloatResult(result, bits);
  }
  const Value a = convert(lhs, ValueMode::Rational, bits);
  const Value b = convert(rhs, ValueMode::Rational, bits);
  if (mpq_sgn(b.rationalRef().get_mpq_t()) == 0) {
    throw CalcError("division by zero");
  }
  mpq_class result;
  mpq_div(result.get_mpq_t(), a.rationalRef().get_mpq_t(),
          b.rationalRef().get_mpq_t());
  result.canonicalize();
  return makeRationalResult(result);
}

Value negateValue(const Value& value, const CalcContext& ctx) {
  const unsigned long bits = ctx.bits();
  if (ctx.mode == ValueMode::Float) {
    const Value converted = convert(value, ValueMode::Float, bits);
    mpf_class result(0, bits);
    mpf_neg(result.get_mpf_t(), converted.floatRef().get_mpf_t());
    return makeFloatResult(result, bits);
  }
  const Value converted = convert(value, ValueMode::Rational, bits);
  mpq_class result;
  mpq_neg(result.get_mpq_t(), converted.rationalRef().get_mpq_t());
  result.canonicalize();
  return makeRationalResult(result);
}

Value powerValue(const Value& base, const Value& exponent,
                 const CalcContext& ctx) {
  const unsigned long bits = ctx.bits();
  const ParsedExponent power = parseIntegerExponent(exponent);

  if (ctx.mode == ValueMode::Rational) {
    const Value b = convert(base, ValueMode::Rational, bits);
    const mpq_class& q = b.rationalRef();
    const mpz_srcptr numerator = mpq_numref(q.get_mpq_t());
    const mpz_srcptr denominator = mpq_denref(q.get_mpq_t());

    if (power.magnitude == 0) {
      return Value::one(ValueMode::Rational, bits);
    }
    if (power.negative && mpq_sgn(q.get_mpq_t()) == 0) {
      throw CalcError("division by zero: zero cannot be raised to a negative power");
    }

    // For a negative exponent, raise the reciprocal to the positive power.
    // Keep the denominator positive by moving any sign to the numerator.
    mpz_class baseNumerator;
    mpz_class baseDenominator;
    if (power.negative) {
      if (mpz_sgn(numerator) < 0) {
        mpz_neg(baseNumerator.get_mpz_t(), denominator);
        mpz_neg(baseDenominator.get_mpz_t(), numerator);
      } else {
        mpz_set(baseNumerator.get_mpz_t(), denominator);
        mpz_set(baseDenominator.get_mpz_t(), numerator);
      }
    } else {
      mpz_set(baseNumerator.get_mpz_t(), numerator);
      mpz_set(baseDenominator.get_mpz_t(), denominator);
    }

    mpz_class resultNumerator;
    mpz_class resultDenominator;
    mpz_pow_ui(resultNumerator.get_mpz_t(), baseNumerator.get_mpz_t(),
               power.magnitude);
    mpz_pow_ui(resultDenominator.get_mpz_t(), baseDenominator.get_mpz_t(),
               power.magnitude);
    mpq_class result(resultNumerator, resultDenominator);
    result.canonicalize();
    return makeRationalResult(result);
  }

  const Value b = convert(base, ValueMode::Float, bits);
  if (power.magnitude == 0) {
    return Value::one(ValueMode::Float, bits);
  }
  if (power.negative && mpf_sgn(b.floatRef().get_mpf_t()) == 0) {
    throw CalcError("division by zero: zero cannot be raised to a negative power");
  }

  mpf_class positivePower(0, bits);
  mpf_pow_ui(positivePower.get_mpf_t(), b.floatRef().get_mpf_t(),
             power.magnitude);
  mpf_class result(0, bits);
  if (power.negative) {
    mpf_ui_div(result.get_mpf_t(), 1UL, positivePower.get_mpf_t());
  } else {
    mpf_set(result.get_mpf_t(), positivePower.get_mpf_t());
  }
  return makeFloatResult(result, bits);
}

}  // namespace gmp_repl
