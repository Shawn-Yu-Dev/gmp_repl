#pragma once

#include <string>

#include "gmp_repl/value.hpp"

namespace gmp_repl {

// Rationals are canonicalized before printing: integers lose "/1", fractions
// are printed as "num/den" in lowest terms.
std::string formatRational(const mpq_class& value);

// Fixed-point decimal output with significantDigits significant decimal
// digits, trailing zeros removed.
std::string formatFloatDecimal(const mpf_class& value,
                               unsigned long significantDigits);

// Scientific notation "d.dddde+XX" with significantDigits significant digits.
std::string formatFloatScientific(const mpf_class& value,
                                  unsigned long significantDigits);

// Uses fixed-point notation for ordinary magnitudes and switches to
// scientific notation for very small (exponent <= -4) or very large
// (more than significantDigits integer digits) values.
std::string formatFloatAuto(const mpf_class& value,
                            unsigned long significantDigits);

// Formats a Value. Float values use Value::displayDigits() when non-zero,
// otherwise defaultSignificantDigits. Rational values are printed exactly.
std::string formatValue(const Value& value,
                        unsigned long defaultSignificantDigits);

}  // namespace gmp_repl
