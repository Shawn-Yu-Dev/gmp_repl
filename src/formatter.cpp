#include "gmp_repl/formatter.hpp"

#include <cstdlib>
#include <string>

namespace gmp_repl {
namespace {

struct RawDigits {
  bool negative = false;
  std::string digits;  // no sign, no decimal point; empty for zero
  long exponent = 0;   // value = 0.digits * 10^exponent
};

RawDigits extractDigits(const mpf_class& value, unsigned long significantDigits) {
  RawDigits result;
  if (mpf_sgn(value.get_mpf_t()) == 0) {
    return result;
  }

  unsigned long digits = significantDigits == 0 ? 1UL : significantDigits;
  mp_exp_t exponent = 0;
  char* raw = mpf_get_str(nullptr, &exponent, 10,
                          static_cast<std::size_t>(digits),
                          value.get_mpf_t());
  if (raw == nullptr) {
    throw CalcError("failed to format floating-point value");
  }
  std::string text(raw);
  std::free(raw);

  if (!text.empty() && text.front() == '-') {
    result.negative = true;
    text.erase(text.begin());
  }
  result.digits = std::move(text);
  result.exponent = static_cast<long>(exponent);
  return result;
}

std::string trimTrailingZeros(std::string digits) {
  while (!digits.empty() && digits.back() == '0') {
    digits.pop_back();
  }
  return digits;
}

std::string renderDecimal(const RawDigits& raw) {
  if (raw.digits.empty()) {
    return "0";
  }
  std::string mantissa = trimTrailingZeros(raw.digits);
  if (mantissa.empty()) {
    return "0";
  }

  const long exponent = raw.exponent;
  std::string text;
  if (exponent <= 0) {
    text = "0.";
    text.append(static_cast<std::size_t>(-exponent), '0');
    text += mantissa;
  } else if (static_cast<std::size_t>(exponent) >= mantissa.size()) {
    text = mantissa;
    text.append(static_cast<std::size_t>(exponent) - mantissa.size(), '0');
  } else {
    const std::size_t split = static_cast<std::size_t>(exponent);
    text = mantissa.substr(0, split);
    text += '.';
    text += mantissa.substr(split);
  }

  if (raw.negative) {
    text.insert(text.begin(), '-');
  }
  return text;
}

std::string renderScientific(const RawDigits& raw) {
  if (raw.digits.empty()) {
    return "0";
  }
  std::string mantissa = trimTrailingZeros(raw.digits);
  if (mantissa.empty()) {
    return "0";
  }

  std::string text;
  if (raw.negative) {
    text += '-';
  }
  text += mantissa.front();
  if (mantissa.size() > 1) {
    text += '.';
    text += mantissa.substr(1);
  }
  text += 'e';

  long exponent = raw.exponent - 1;
  if (exponent < 0) {
    text += '-';
    exponent = -exponent;
  } else {
    text += '+';
  }
  std::string exponentDigits = std::to_string(exponent);
  if (exponentDigits.size() < 2) {
    text += '0';
  }
  text += exponentDigits;
  return text;
}

}  // namespace

std::string formatRational(const mpq_class& value) {
  mpq_class canonical(value);
  canonical.canonicalize();
  const std::string numerator = canonical.get_num().get_str(10);
  if (mpz_cmp_ui(mpq_denref(canonical.get_mpq_t()), 1UL) == 0) {
    return numerator;
  }
  return numerator + "/" + canonical.get_den().get_str(10);
}

std::string formatFloatDecimal(const mpf_class& value,
                               unsigned long significantDigits) {
  return renderDecimal(extractDigits(value, significantDigits));
}

std::string formatFloatScientific(const mpf_class& value,
                                  unsigned long significantDigits) {
  return renderScientific(extractDigits(value, significantDigits));
}

std::string formatFloatAuto(const mpf_class& value,
                            unsigned long significantDigits) {
  const unsigned long digits =
      significantDigits == 0 ? 1UL : significantDigits;
  const RawDigits raw = extractDigits(value, digits);
  if (raw.digits.empty()) {
    return "0";
  }

  bool useScientific = false;
  if (raw.exponent <= -4) {
    useScientific = true;
  } else if (raw.exponent > 0 &&
             static_cast<unsigned long>(raw.exponent) > digits) {
    useScientific = true;
  }
  if (useScientific) {
    return renderScientific(raw);
  }
  return renderDecimal(raw);
}

std::string formatValue(const Value& value,
                        unsigned long defaultSignificantDigits) {
  if (value.mode() == ValueMode::Rational) {
    return formatRational(value.rationalRef());
  }
  unsigned long digits = value.displayDigits();
  if (digits == 0) {
    digits = defaultSignificantDigits;
  }
  if (digits == 0) {
    digits = 1;
  }
  return formatFloatAuto(value.floatRef(), digits);
}

}  // namespace gmp_repl
