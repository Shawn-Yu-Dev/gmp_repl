#include "gmp_repl/builtins.hpp"

#include <algorithm>
#include <climits>
#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gmp_repl {
namespace {

constexpr unsigned long kMaxFactorial = 100000UL;
constexpr unsigned long kMaxIntegerBits = 1000000UL;
constexpr unsigned long kMaxExpReduction = 1000000000000000L;
constexpr unsigned long kMaxReductionBits = 4000000UL;
constexpr double kLn2Double = 0.693147180559945309417232121458176568;

void requireArity(const std::string& name, const std::vector<Value>& args,
                  std::size_t expected) {
  if (args.size() != expected) {
    throw CalcError(name + "() expects " + std::to_string(expected) +
                    (expected == 1 ? " argument" : " arguments") + ", got " +
                    std::to_string(args.size()));
  }
}

void requireFloatMode(const std::string& name, const CalcContext& ctx) {
  if (ctx.mode != ValueMode::Float) {
    throw CalcError(name + "() is only available in float mode (use :mode float)");
  }
}

// Number of bits in |value|, computed without overflowing on LONG_MIN.
unsigned long bitLengthOfLongMagnitude(long value) {
  unsigned long magnitude = 0;
  if (value < 0) {
    magnitude = static_cast<unsigned long>(-(value + 1)) + 1UL;
  } else {
    magnitude = static_cast<unsigned long>(value);
  }
  unsigned long bits = 0;
  while (magnitude != 0) {
    ++bits;
    magnitude >>= 1;
  }
  return bits;
}

// Approximate number of decimal digits represented by `bits` binary bits,
// rounded up and with a small margin.
unsigned long decimalDigitsForBits(unsigned long bits) {
  return (bits / 100000UL) * 30103UL +
         ((bits % 100000UL) * 30103UL) / 100000UL + 2UL;
}

// Converts a Value that must hold an integer into an exact mpz_class.
mpz_class integerFromValue(const Value& value, const std::string& errorMessage) {
  if (value.mode() == ValueMode::Rational) {
    const mpq_class& q = value.rationalRef();
    if (mpz_cmp_ui(mpq_denref(q.get_mpq_t()), 1UL) != 0) {
      throw CalcError(errorMessage);
    }
    mpz_class result;
    mpz_set(result.get_mpz_t(), mpq_numref(q.get_mpq_t()));
    return result;
  }

  const mpf_class& f = value.floatRef();
  if (mpf_integer_p(f.get_mpf_t()) == 0) {
    throw CalcError(errorMessage);
  }
  if (mpf_sgn(f.get_mpf_t()) != 0) {
    long exponent = 0;
    (void)mpf_get_d_2exp(&exponent, f.get_mpf_t());
    if (exponent > static_cast<long>(kMaxIntegerBits)) {
      throw CalcError("integer operand is too large");
    }
  }
  mpz_class result;
  mpz_set_f(result.get_mpz_t(), f.get_mpf_t());
  return result;
}

Value integerToValue(const mpz_class& value, const CalcContext& ctx) {
  if (ctx.mode == ValueMode::Rational) {
    mpq_class result;
    mpq_set_z(result.get_mpq_t(), value.get_mpz_t());
    result.canonicalize();
    return Value::fromRational(result);
  }
  const unsigned long bits = ctx.bits();
  mpf_class result(0, bits);
  mpf_set_z(result.get_mpf_t(), value.get_mpz_t());
  return Value::fromFloat(result, bits);
}

// ---------------------------------------------------------------------------
// Power series helpers (all operate at the requested working precision)
// ---------------------------------------------------------------------------

// ln(2) = 2 * atanh(1/3). The series gains about log2(9) bits per term.
mpf_class computeLn2(unsigned long bits) {
  const unsigned long workBits = bits + 32UL;
  mpf_class z(0, workBits);
  mpf_set_ui(z.get_mpf_t(), 1UL);
  mpf_div_ui(z.get_mpf_t(), z.get_mpf_t(), 3UL);

  mpf_class zSquared(0, workBits);
  mpf_mul(zSquared.get_mpf_t(), z.get_mpf_t(), z.get_mpf_t());

  mpf_class sum(0, workBits);
  mpf_class term(0, workBits);
  mpf_class addend(0, workBits);
  mpf_class previous(0, workBits);
  mpf_set(sum.get_mpf_t(), z.get_mpf_t());
  mpf_set(term.get_mpf_t(), z.get_mpf_t());

  const unsigned long maxIterations = workBits + 1000UL;
  bool converged = false;
  for (unsigned long n = 1; n <= maxIterations; ++n) {
    mpf_mul(term.get_mpf_t(), term.get_mpf_t(), zSquared.get_mpf_t());
    mpf_set(addend.get_mpf_t(), term.get_mpf_t());
    mpf_div_ui(addend.get_mpf_t(), addend.get_mpf_t(), 2UL * n + 1UL);
    mpf_set(previous.get_mpf_t(), sum.get_mpf_t());
    mpf_add(sum.get_mpf_t(), sum.get_mpf_t(), addend.get_mpf_t());
    if (mpf_cmp(sum.get_mpf_t(), previous.get_mpf_t()) == 0) {
      converged = true;
      break;
    }
  }
  if (!converged) {
    throw CalcError("ln(2) series failed to converge");
  }

  mpf_class doubled(0, workBits);
  mpf_mul_2exp(doubled.get_mpf_t(), sum.get_mpf_t(), 1UL);
  mpf_class result(0, bits);
  mpf_set(result.get_mpf_t(), doubled.get_mpf_t());
  return result;
}

// exp(r) = sum r^n / n!, intended for |r| <= ln(2)/2 after range reduction.
mpf_class taylorExp(const mpf_class& r, unsigned long bits) {
  mpf_class sum(0, bits);
  mpf_class term(0, bits);
  mpf_class previous(0, bits);
  mpf_set_ui(sum.get_mpf_t(), 1UL);
  mpf_set_ui(term.get_mpf_t(), 1UL);
  if (mpf_sgn(r.get_mpf_t()) == 0) {
    return sum;
  }

  const unsigned long maxIterations = bits + 1000UL;
  bool converged = false;
  for (unsigned long n = 1; n <= maxIterations; ++n) {
    mpf_mul(term.get_mpf_t(), term.get_mpf_t(), r.get_mpf_t());
    mpf_div_ui(term.get_mpf_t(), term.get_mpf_t(), n);
    mpf_set(previous.get_mpf_t(), sum.get_mpf_t());
    mpf_add(sum.get_mpf_t(), sum.get_mpf_t(), term.get_mpf_t());
    if (mpf_cmp(sum.get_mpf_t(), previous.get_mpf_t()) == 0) {
      converged = true;
      break;
    }
  }
  if (!converged) {
    throw CalcError("exp() series failed to converge");
  }
  return sum;
}

// atanh(z) = z + z^3/3 + z^5/5 + ...; |z| <= 1/3 for ln() reductions.
mpf_class atanhSeries(const mpf_class& z, unsigned long bits) {
  mpf_class sum(0, bits);
  if (mpf_sgn(z.get_mpf_t()) == 0) {
    return sum;
  }

  mpf_class zSquared(0, bits);
  mpf_mul(zSquared.get_mpf_t(), z.get_mpf_t(), z.get_mpf_t());
  mpf_class term(0, bits);
  mpf_class addend(0, bits);
  mpf_class previous(0, bits);
  mpf_set(sum.get_mpf_t(), z.get_mpf_t());
  mpf_set(term.get_mpf_t(), z.get_mpf_t());

  const unsigned long maxIterations = bits + 1000UL;
  bool converged = false;
  for (unsigned long n = 1; n <= maxIterations; ++n) {
    mpf_mul(term.get_mpf_t(), term.get_mpf_t(), zSquared.get_mpf_t());
    mpf_set(addend.get_mpf_t(), term.get_mpf_t());
    mpf_div_ui(addend.get_mpf_t(), addend.get_mpf_t(), 2UL * n + 1UL);
    mpf_set(previous.get_mpf_t(), sum.get_mpf_t());
    mpf_add(sum.get_mpf_t(), sum.get_mpf_t(), addend.get_mpf_t());
    if (mpf_cmp(sum.get_mpf_t(), previous.get_mpf_t()) == 0) {
      converged = true;
      break;
    }
  }
  if (!converged) {
    throw CalcError("ln() series failed to converge");
  }
  return sum;
}

mpf_class computeExp(const mpf_class& x, unsigned long bits) {
  const double estimated =
      mpf_get_d(x.get_mpf_t()) / kLn2Double;
  if (!std::isfinite(estimated) ||
      std::fabs(estimated) >
          static_cast<double>(kMaxExpReduction)) {
    throw CalcError("exp() argument is out of range");
  }
  const long k = std::lround(estimated);

  // Extra bits keep k*ln(2) subtraction accurate when |k| is large.
  const unsigned long workBits =
      bits + kGuardBits + bitLengthOfLongMagnitude(k) + 16UL;
  mpf_class xx(0, workBits);
  mpf_set(xx.get_mpf_t(), x.get_mpf_t());

  mpf_class reduced(0, workBits);
  if (k == 0) {
    mpf_set(reduced.get_mpf_t(), xx.get_mpf_t());
  } else {
    const mpf_class ln2 = computeLn2(workBits);
    mpf_class kk(0, workBits);
    mpf_set_si(kk.get_mpf_t(), k);
    mpf_class product(0, workBits);
    mpf_mul(product.get_mpf_t(), kk.get_mpf_t(), ln2.get_mpf_t());
    mpf_sub(reduced.get_mpf_t(), xx.get_mpf_t(), product.get_mpf_t());
  }

  const mpf_class series = taylorExp(reduced, workBits);
  mpf_class scaled(0, workBits);
  if (k > 0) {
    mpf_mul_2exp(scaled.get_mpf_t(), series.get_mpf_t(),
                 static_cast<unsigned long>(k));
  } else if (k < 0) {
    mpf_div_2exp(scaled.get_mpf_t(), series.get_mpf_t(),
                 static_cast<unsigned long>(-k));
  } else {
    mpf_set(scaled.get_mpf_t(), series.get_mpf_t());
  }
  return mpf_class(scaled, bits);
}

mpf_class computeLn(const mpf_class& x, unsigned long bits) {
  // Use the direct atanh series near 1 to avoid cancellation. For other
  // arguments, factor x = m * 2^e with m in [0.5, 1).
  const unsigned long workBase = bits + kGuardBits;
  mpf_class half(0, workBase);
  mpf_class two(0, workBase);
  mpf_set_ui(half.get_mpf_t(), 1UL);
  mpf_div_2exp(half.get_mpf_t(), half.get_mpf_t(), 1UL);
  mpf_set_ui(two.get_mpf_t(), 2UL);
  const bool direct = (mpf_cmp(x.get_mpf_t(), half.get_mpf_t()) >= 0 &&
                       mpf_cmp(x.get_mpf_t(), two.get_mpf_t()) <= 0);

  long binaryExponent = 0;
  unsigned long workBits = workBase;
  if (!direct) {
    (void)mpf_get_d_2exp(&binaryExponent, x.get_mpf_t());
    workBits += bitLengthOfLongMagnitude(binaryExponent) + 16UL;
  }

  mpf_class xx(0, workBits);
  mpf_set(xx.get_mpf_t(), x.get_mpf_t());
  mpf_class reduced(0, workBits);

  if (direct) {
    mpf_set(reduced.get_mpf_t(), xx.get_mpf_t());
    binaryExponent = 0;
  } else {
    if (binaryExponent >= 0) {
      mpf_div_2exp(reduced.get_mpf_t(), xx.get_mpf_t(),
                   static_cast<unsigned long>(binaryExponent));
    } else {
      if (binaryExponent == LONG_MIN) {
        throw CalcError("ln() argument is out of range");
      }
      mpf_mul_2exp(reduced.get_mpf_t(), xx.get_mpf_t(),
                   static_cast<unsigned long>(-binaryExponent));
    }

    mpf_class one(0, workBits);
    mpf_class halfWork(0, workBits);
    mpf_set_ui(one.get_mpf_t(), 1UL);
    mpf_set_ui(halfWork.get_mpf_t(), 1UL);
    mpf_div_2exp(halfWork.get_mpf_t(), halfWork.get_mpf_t(), 1UL);

    mpf_class shifted(0, workBits);
    while (mpf_cmp(reduced.get_mpf_t(), one.get_mpf_t()) >= 0) {
      mpf_div_2exp(shifted.get_mpf_t(), reduced.get_mpf_t(), 1UL);
      mpf_set(reduced.get_mpf_t(), shifted.get_mpf_t());
      ++binaryExponent;
    }
    while (mpf_cmp(reduced.get_mpf_t(), halfWork.get_mpf_t()) < 0) {
      mpf_mul_2exp(shifted.get_mpf_t(), reduced.get_mpf_t(), 1UL);
      mpf_set(reduced.get_mpf_t(), shifted.get_mpf_t());
      --binaryExponent;
    }
  }

  // ln(m) = 2 * atanh((m - 1) / (m + 1)), with |(m-1)/(m+1)| <= 1/3.
  mpf_class one(0, workBits);
  mpf_set_ui(one.get_mpf_t(), 1UL);
  mpf_class numerator(0, workBits);
  mpf_class denominator(0, workBits);
  mpf_class z(0, workBits);
  mpf_sub(numerator.get_mpf_t(), reduced.get_mpf_t(), one.get_mpf_t());
  mpf_add(denominator.get_mpf_t(), reduced.get_mpf_t(), one.get_mpf_t());
  mpf_div(z.get_mpf_t(), numerator.get_mpf_t(), denominator.get_mpf_t());

  const mpf_class atanh = atanhSeries(z, workBits);
  mpf_class twiceAtanh(0, workBits);
  mpf_mul_2exp(twiceAtanh.get_mpf_t(), atanh.get_mpf_t(), 1UL);

  mpf_class result(0, workBits);
  if (binaryExponent == 0) {
    mpf_set(result.get_mpf_t(), twiceAtanh.get_mpf_t());
  } else {
    const mpf_class ln2 = computeLn2(workBits);
    mpf_class exponentValue(0, workBits);
    mpf_set_si(exponentValue.get_mpf_t(), binaryExponent);
    mpf_class exponentTerm(0, workBits);
    mpf_mul(exponentTerm.get_mpf_t(), exponentValue.get_mpf_t(),
            ln2.get_mpf_t());
    mpf_add(result.get_mpf_t(), exponentTerm.get_mpf_t(),
            twiceAtanh.get_mpf_t());
  }
  return mpf_class(result, bits);
}

mpf_class computePiFloatAtBits(unsigned long bits);

// sin and cos of r for |r| <= pi/4, at the given working precision.
void taylorSinCos(const mpf_class& r, unsigned long bits, mpf_class& sinOut,
                  mpf_class& cosOut) {
  if (mpf_sgn(r.get_mpf_t()) == 0) {
    mpf_set_ui(sinOut.get_mpf_t(), 0UL);
    mpf_set_ui(cosOut.get_mpf_t(), 1UL);
    return;
  }

  mpf_class rSquared(0, bits);
  mpf_mul(rSquared.get_mpf_t(), r.get_mpf_t(), r.get_mpf_t());
  const unsigned long maxIterations = bits + 1000UL;

  // sin(r) = r - r^3/3! + r^5/5! - ...
  mpf_class sinSum(0, bits);
  mpf_class sinTerm(0, bits);
  mpf_class previous(0, bits);
  mpf_set(sinSum.get_mpf_t(), r.get_mpf_t());
  mpf_set(sinTerm.get_mpf_t(), r.get_mpf_t());
  bool converged = false;
  for (unsigned long n = 1; n <= maxIterations; ++n) {
    mpf_mul(sinTerm.get_mpf_t(), sinTerm.get_mpf_t(), rSquared.get_mpf_t());
    mpf_div_ui(sinTerm.get_mpf_t(), sinTerm.get_mpf_t(), 2UL * n);
    mpf_div_ui(sinTerm.get_mpf_t(), sinTerm.get_mpf_t(), 2UL * n + 1UL);
    mpf_neg(sinTerm.get_mpf_t(), sinTerm.get_mpf_t());
    mpf_set(previous.get_mpf_t(), sinSum.get_mpf_t());
    mpf_add(sinSum.get_mpf_t(), sinSum.get_mpf_t(), sinTerm.get_mpf_t());
    if (mpf_cmp(sinSum.get_mpf_t(), previous.get_mpf_t()) == 0) {
      converged = true;
      break;
    }
  }
  if (!converged) {
    throw CalcError("sin() series failed to converge");
  }

  // cos(r) = 1 - r^2/2! + r^4/4! - ...
  mpf_class cosSum(0, bits);
  mpf_class cosTerm(0, bits);
  mpf_set_ui(cosSum.get_mpf_t(), 1UL);
  mpf_set_ui(cosTerm.get_mpf_t(), 1UL);
  converged = false;
  for (unsigned long n = 1; n <= maxIterations; ++n) {
    mpf_mul(cosTerm.get_mpf_t(), cosTerm.get_mpf_t(), rSquared.get_mpf_t());
    mpf_div_ui(cosTerm.get_mpf_t(), cosTerm.get_mpf_t(), 2UL * n - 1UL);
    mpf_div_ui(cosTerm.get_mpf_t(), cosTerm.get_mpf_t(), 2UL * n);
    mpf_neg(cosTerm.get_mpf_t(), cosTerm.get_mpf_t());
    mpf_set(previous.get_mpf_t(), cosSum.get_mpf_t());
    mpf_add(cosSum.get_mpf_t(), cosSum.get_mpf_t(), cosTerm.get_mpf_t());
    if (mpf_cmp(cosSum.get_mpf_t(), previous.get_mpf_t()) == 0) {
      converged = true;
      break;
    }
  }
  if (!converged) {
    throw CalcError("cos() series failed to converge");
  }

  mpf_set(sinOut.get_mpf_t(), sinSum.get_mpf_t());
  mpf_set(cosOut.get_mpf_t(), cosSum.get_mpf_t());
}

std::pair<mpf_class, mpf_class> computeSinCos(const mpf_class& x,
                                              unsigned long bits) {
  if (mpf_sgn(x.get_mpf_t()) == 0) {
    mpf_class zero(0, bits);
    mpf_class one(0, bits);
    mpf_set_ui(one.get_mpf_t(), 1UL);
    return {zero, one};
  }

  const unsigned long workBits = bits + kGuardBits;
  long magnitudeExponent = 0;
  (void)mpf_get_d_2exp(&magnitudeExponent, x.get_mpf_t());

  const unsigned long fixedOverhead = workBits + 32UL;
  if (fixedOverhead >= kMaxReductionBits) {
    throw CalcError("sin()/cos() precision is too high for range reduction");
  }
  const unsigned long maxExtra = kMaxReductionBits - fixedOverhead;
  unsigned long extraBits = 0;
  if (magnitudeExponent > 0) {
    if (static_cast<unsigned long>(magnitudeExponent) > maxExtra) {
      throw CalcError(
          "sin()/cos() argument is too large for accurate range reduction");
    }
    extraBits = static_cast<unsigned long>(magnitudeExponent);
  }

  // Extra bits in pi keep n*(pi/2) accurate enough to cancel the integer
  // part of x when x is large.
  const unsigned long piBits = workBits + extraBits + 32UL;
  const mpf_class pi = computePiFloatAtBits(piBits);
  mpf_class halfPi(0, piBits);
  mpf_div_2exp(halfPi.get_mpf_t(), pi.get_mpf_t(), 1UL);

  mpf_class xx(0, piBits);
  mpf_set(xx.get_mpf_t(), x.get_mpf_t());
  mpf_class quotient(0, piBits);
  mpf_div(quotient.get_mpf_t(), xx.get_mpf_t(), halfPi.get_mpf_t());

  mpf_class half(0, piBits);
  mpf_set_d(half.get_mpf_t(), 0.5);
  mpf_class adjusted(0, piBits);
  mpf_add(adjusted.get_mpf_t(), quotient.get_mpf_t(), half.get_mpf_t());
  mpf_class nearest(0, piBits);
  mpf_floor(nearest.get_mpf_t(), adjusted.get_mpf_t());

  mpz_class nearestInteger;
  mpz_set_f(nearestInteger.get_mpz_t(), nearest.get_mpf_t());
  const unsigned long quadrant =
      mpz_fdiv_ui(nearestInteger.get_mpz_t(), 4UL);

  mpf_class product(0, piBits);
  mpf_class reducedFull(0, piBits);
  mpf_mul(product.get_mpf_t(), nearest.get_mpf_t(), halfPi.get_mpf_t());
  mpf_sub(reducedFull.get_mpf_t(), xx.get_mpf_t(), product.get_mpf_t());

  mpf_class reduced(0, workBits);
  mpf_set(reduced.get_mpf_t(), reducedFull.get_mpf_t());
  mpf_class sinReduced(0, workBits);
  mpf_class cosReduced(0, workBits);
  taylorSinCos(reduced, workBits, sinReduced, cosReduced);

  mpf_class sinWork(0, workBits);
  mpf_class cosWork(0, workBits);
  switch (quadrant) {
    case 0:
      mpf_set(sinWork.get_mpf_t(), sinReduced.get_mpf_t());
      mpf_set(cosWork.get_mpf_t(), cosReduced.get_mpf_t());
      break;
    case 1:
      mpf_set(sinWork.get_mpf_t(), cosReduced.get_mpf_t());
      mpf_neg(cosWork.get_mpf_t(), sinReduced.get_mpf_t());
      break;
    case 2:
      mpf_neg(sinWork.get_mpf_t(), sinReduced.get_mpf_t());
      mpf_neg(cosWork.get_mpf_t(), cosReduced.get_mpf_t());
      break;
    default:
      mpf_neg(sinWork.get_mpf_t(), cosReduced.get_mpf_t());
      mpf_set(cosWork.get_mpf_t(), sinReduced.get_mpf_t());
      break;
  }

  mpf_class sinResult(0, bits);
  mpf_class cosResult(0, bits);
  mpf_set(sinResult.get_mpf_t(), sinWork.get_mpf_t());
  mpf_set(cosResult.get_mpf_t(), cosWork.get_mpf_t());
  return {sinResult, cosResult};
}

// ---------------------------------------------------------------------------
// Chudnovsky pi with binary splitting
// ---------------------------------------------------------------------------

struct BinarySplittingResult {
  mpz_class p;
  mpz_class q;
  mpz_class t;
};

const mpz_class& c3Over24() {
  static const mpz_class value = []() {
    mpz_class cube;
    mpz_ui_pow_ui(cube.get_mpz_t(), 640320UL, 3UL);
    mpz_class result;
    mpz_divexact_ui(result.get_mpz_t(), cube.get_mpz_t(), 24UL);
    return result;
  }();
  return value;
}

// Binary splitting for sum_{k} (6k)! (13591409 + 545140134 k) /
// ((3k)! (k!)^3 (-640320)^{3k}). C3_OVER_24 = 640320^3 / 24.
BinarySplittingResult binarySplit(unsigned long a, unsigned long b) {
  if (b - a == 1UL) {
    BinarySplittingResult result;
    mpz_class index;
    mpz_set_ui(index.get_mpz_t(), a);

    if (a == 0UL) {
      mpz_set_ui(result.p.get_mpz_t(), 1UL);
      mpz_set_ui(result.q.get_mpz_t(), 1UL);
    } else {
      mpz_class factor1;
      mpz_class factor2;
      mpz_class factor3;
      mpz_mul_ui(factor1.get_mpz_t(), index.get_mpz_t(), 6UL);
      mpz_sub_ui(factor1.get_mpz_t(), factor1.get_mpz_t(), 5UL);
      mpz_mul_ui(factor2.get_mpz_t(), index.get_mpz_t(), 2UL);
      mpz_sub_ui(factor2.get_mpz_t(), factor2.get_mpz_t(), 1UL);
      mpz_mul_ui(factor3.get_mpz_t(), index.get_mpz_t(), 6UL);
      mpz_sub_ui(factor3.get_mpz_t(), factor3.get_mpz_t(), 1UL);

      mpz_mul(result.p.get_mpz_t(), factor1.get_mpz_t(), factor2.get_mpz_t());
      mpz_mul(result.p.get_mpz_t(), result.p.get_mpz_t(), factor3.get_mpz_t());

      mpz_class indexCubed;
      mpz_pow_ui(indexCubed.get_mpz_t(), index.get_mpz_t(), 3UL);
      mpz_mul(result.q.get_mpz_t(), indexCubed.get_mpz_t(),
              c3Over24().get_mpz_t());
    }

    // Linear term: 13591409 + 545140134 * k.
    mpz_class linear;
    mpz_mul_ui(linear.get_mpz_t(), index.get_mpz_t(), 545140134UL);
    mpz_add_ui(linear.get_mpz_t(), linear.get_mpz_t(), 13591409UL);
    mpz_mul(result.t.get_mpz_t(), result.p.get_mpz_t(), linear.get_mpz_t());
    if ((a & 1UL) != 0UL) {
      mpz_neg(result.t.get_mpz_t(), result.t.get_mpz_t());
    }
    return result;
  }

  const unsigned long middle = a + (b - a) / 2UL;
  const BinarySplittingResult left = binarySplit(a, middle);
  const BinarySplittingResult right = binarySplit(middle, b);

  BinarySplittingResult result;
  mpz_mul(result.p.get_mpz_t(), left.p.get_mpz_t(), right.p.get_mpz_t());
  mpz_mul(result.q.get_mpz_t(), left.q.get_mpz_t(), right.q.get_mpz_t());
  mpz_class first;
  mpz_class second;
  mpz_mul(first.get_mpz_t(), left.t.get_mpz_t(), right.q.get_mpz_t());
  mpz_mul(second.get_mpz_t(), left.p.get_mpz_t(), right.t.get_mpz_t());
  mpz_add(result.t.get_mpz_t(), first.get_mpz_t(), second.get_mpz_t());
  return result;
}

// Computes pi rounded to `bits` binary bits.
mpf_class computePiFloatAtBits(unsigned long bits) {
  const unsigned long workBits = bits + kGuardBits;
  const unsigned long decimalDigits = decimalDigitsForBits(workBits);
  // Each Chudnovsky term contributes about 14.18 decimal digits.
  const unsigned long terms = decimalDigits / 14UL + 3UL;
  const BinarySplittingResult split = binarySplit(0UL, terms);

  // pi = Q * 426880 * sqrt(10005) / T
  mpf_class sqrtValue(0, workBits);
  mpf_sqrt_ui(sqrtValue.get_mpf_t(), 10005UL);

  mpf_class qValue(0, workBits);
  mpf_class tValue(0, workBits);
  mpf_set_z(qValue.get_mpf_t(), split.q.get_mpz_t());
  mpf_set_z(tValue.get_mpf_t(), split.t.get_mpz_t());

  mpf_class product(0, workBits);
  mpf_class numerator(0, workBits);
  mpf_mul_ui(product.get_mpf_t(), qValue.get_mpf_t(), 426880UL);
  mpf_mul(numerator.get_mpf_t(), product.get_mpf_t(), sqrtValue.get_mpf_t());

  mpf_class result(0, workBits);
  mpf_div(result.get_mpf_t(), numerator.get_mpf_t(), tValue.get_mpf_t());
  return mpf_class(result, bits);
}

// ---------------------------------------------------------------------------
// Built-in implementations
// ---------------------------------------------------------------------------

Value builtinSqrt(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("sqrt", args, 1);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);

  if (ctx.mode == ValueMode::Float) {
    if (mpf_sgn(x.floatRef().get_mpf_t()) < 0) {
      throw CalcError("sqrt() argument must be non-negative");
    }
    mpf_class result(0, bits);
    mpf_sqrt(result.get_mpf_t(), x.floatRef().get_mpf_t());
    return Value::fromFloat(result, bits);
  }

  const mpq_class& q = x.rationalRef();
  if (mpq_sgn(q.get_mpq_t()) < 0) {
    throw CalcError("sqrt() argument must be non-negative");
  }
  mpz_class numeratorRoot;
  mpz_class denominatorRoot;
  mpz_class remainder;
  mpz_sqrtrem(numeratorRoot.get_mpz_t(), remainder.get_mpz_t(),
              mpq_numref(q.get_mpq_t()));
  if (mpz_sgn(remainder.get_mpz_t()) != 0) {
    throw CalcError("sqrt() is not rational for this argument (use :mode float)");
  }
  mpz_sqrtrem(denominatorRoot.get_mpz_t(), remainder.get_mpz_t(),
              mpq_denref(q.get_mpq_t()));
  if (mpz_sgn(remainder.get_mpz_t()) != 0) {
    throw CalcError("sqrt() is not rational for this argument (use :mode float)");
  }
  mpq_class result(numeratorRoot, denominatorRoot);
  result.canonicalize();
  return Value::fromRational(result);
}

Value builtinAbs(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("abs", args, 1);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);

  if (ctx.mode == ValueMode::Float) {
    mpf_class result(0, bits);
    mpf_abs(result.get_mpf_t(), x.floatRef().get_mpf_t());
    return Value::fromFloat(result, bits);
  }
  mpq_class result;
  mpq_abs(result.get_mpq_t(), x.rationalRef().get_mpq_t());
  result.canonicalize();
  return Value::fromRational(result);
}

Value builtinPow(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("pow", args, 2);
  return powerValue(args[0], args[1], ctx);
}

Value builtinFact(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("fact", args, 1);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);
  const mpz_class n =
      integerFromValue(x, "fact() argument must be a non-negative integer");
  if (mpz_sgn(n.get_mpz_t()) < 0) {
    throw CalcError("fact() argument must be a non-negative integer");
  }
  if (mpz_fits_ulong_p(n.get_mpz_t()) == 0) {
    throw CalcError("fact() argument is too large (maximum " +
                    std::to_string(kMaxFactorial) + ")");
  }
  const unsigned long count = mpz_get_ui(n.get_mpz_t());
  if (count > kMaxFactorial) {
    throw CalcError("fact() argument is too large (maximum " +
                    std::to_string(kMaxFactorial) + ")");
  }
  mpz_class result;
  mpz_fac_ui(result.get_mpz_t(), count);
  return integerToValue(result, ctx);
}

Value builtinGcdOrLcm(const std::string& name,
                      const std::vector<Value>& args, const CalcContext& ctx,
                      bool leastCommonMultiple) {
  requireArity(name, args, 2);
  const unsigned long bits = ctx.bits();
  const Value a = convert(args[0], ctx.mode, bits);
  const Value b = convert(args[1], ctx.mode, bits);
  const std::string error = name + "() arguments must be integers";
  const mpz_class integerA = integerFromValue(a, error);
  const mpz_class integerB = integerFromValue(b, error);
  mpz_class result;
  if (leastCommonMultiple) {
    mpz_lcm(result.get_mpz_t(), integerA.get_mpz_t(), integerB.get_mpz_t());
  } else {
    mpz_gcd(result.get_mpz_t(), integerA.get_mpz_t(), integerB.get_mpz_t());
  }
  return integerToValue(result, ctx);
}

Value builtinGcd(const std::vector<Value>& args, const CalcContext& ctx) {
  return builtinGcdOrLcm("gcd", args, ctx, false);
}

Value builtinLcm(const std::vector<Value>& args, const CalcContext& ctx) {
  return builtinGcdOrLcm("lcm", args, ctx, true);
}

Value builtinMod(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("mod", args, 2);
  const unsigned long bits = ctx.bits();
  const Value a = convert(args[0], ctx.mode, bits);
  const Value b = convert(args[1], ctx.mode, bits);
  const std::string error = "mod() arguments must be integers";
  const mpz_class integerA = integerFromValue(a, error);
  const mpz_class integerB = integerFromValue(b, error);
  if (mpz_sgn(integerB.get_mpz_t()) == 0) {
    throw CalcError("modulo by zero");
  }
  mpz_class result;
  mpz_mod(result.get_mpz_t(), integerA.get_mpz_t(), integerB.get_mpz_t());
  return integerToValue(result, ctx);
}

Value builtinFloorOrCeil(const std::string& name,
                         const std::vector<Value>& args,
                         const CalcContext& ctx, bool floorMode) {
  requireArity(name, args, 1);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);

  if (ctx.mode == ValueMode::Float) {
    mpf_class result(0, bits);
    if (floorMode) {
      mpf_floor(result.get_mpf_t(), x.floatRef().get_mpf_t());
    } else {
      mpf_ceil(result.get_mpf_t(), x.floatRef().get_mpf_t());
    }
    return Value::fromFloat(result, bits);
  }

  const mpq_class& q = x.rationalRef();
  mpz_class integer;
  if (floorMode) {
    mpz_fdiv_q(integer.get_mpz_t(), mpq_numref(q.get_mpq_t()),
               mpq_denref(q.get_mpq_t()));
  } else {
    mpz_cdiv_q(integer.get_mpz_t(), mpq_numref(q.get_mpq_t()),
               mpq_denref(q.get_mpq_t()));
  }
  return integerToValue(integer, ctx);
}

Value builtinFloor(const std::vector<Value>& args, const CalcContext& ctx) {
  return builtinFloorOrCeil("floor", args, ctx, true);
}

Value builtinCeil(const std::vector<Value>& args, const CalcContext& ctx) {
  return builtinFloorOrCeil("ceil", args, ctx, false);
}

Value builtinPi(const std::vector<Value>& args, const CalcContext& ctx) {
  if (args.size() > 1) {
    throw CalcError("pi() expects 0 or 1 argument, got " +
                    std::to_string(args.size()));
  }
  if (ctx.mode != ValueMode::Float) {
    throw CalcError("pi() is only available in float mode (use :mode float)");
  }

  unsigned long digits = ctx.decimalDigits;
  if (args.size() == 1) {
    const unsigned long bits = ctx.bits();
    const Value argument = convert(args[0], ctx.mode, bits);
    const mpz_class count =
        integerFromValue(argument, "pi() digits must be a positive integer");
    if (mpz_sgn(count.get_mpz_t()) <= 0) {
      throw CalcError("pi() digits must be a positive integer");
    }
    if (mpz_fits_ulong_p(count.get_mpz_t()) == 0) {
      throw CalcError("pi() digits must be between 1 and " +
                      std::to_string(kMaxPrecision));
    }
    const unsigned long requested = mpz_get_ui(count.get_mpz_t());
    if (requested > kMaxPrecision) {
      throw CalcError("pi() digits must be between 1 and " +
                      std::to_string(kMaxPrecision));
    }
    digits = requested;
  }

  // Compute internally at least as precisely as the session precision, even
  // when pi(n) requests fewer displayed digits; displayDigits records n.
  const unsigned long precisionBits =
      std::max(ctx.bits(), decimalDigitsToBits(digits));
  const mpf_class piValue = computePiFloatAtBits(precisionBits);
  return Value::fromFloat(piValue, precisionBits, digits);
}

Value builtinExp(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("exp", args, 1);
  requireFloatMode("exp", ctx);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);
  const mpf_class result = computeExp(x.floatRef(), bits);
  return Value::fromFloat(result, bits);
}

Value builtinLn(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("ln", args, 1);
  requireFloatMode("ln", ctx);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);
  if (mpf_sgn(x.floatRef().get_mpf_t()) <= 0) {
    throw CalcError("ln() argument must be positive");
  }
  const mpf_class result = computeLn(x.floatRef(), bits);
  return Value::fromFloat(result, bits);
}

Value builtinSin(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("sin", args, 1);
  requireFloatMode("sin", ctx);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);
  const auto result = computeSinCos(x.floatRef(), bits);
  return Value::fromFloat(result.first, bits);
}

Value builtinCos(const std::vector<Value>& args, const CalcContext& ctx) {
  requireArity("cos", args, 1);
  requireFloatMode("cos", ctx);
  const unsigned long bits = ctx.bits();
  const Value x = convert(args[0], ctx.mode, bits);
  const auto result = computeSinCos(x.floatRef(), bits);
  return Value::fromFloat(result.second, bits);
}

using BuiltinFunction = Value (*)(const std::vector<Value>&,
                                  const CalcContext&);

const std::map<std::string, BuiltinFunction, std::less<>>& builtinTable() {
  static const std::map<std::string, BuiltinFunction, std::less<>> table = {
      {"sqrt", &builtinSqrt},   {"abs", &builtinAbs},
      {"pow", &builtinPow},     {"fact", &builtinFact},
      {"gcd", &builtinGcd},     {"lcm", &builtinLcm},
      {"mod", &builtinMod},     {"floor", &builtinFloor},
      {"ceil", &builtinCeil},   {"pi", &builtinPi},
      {"exp", &builtinExp},     {"ln", &builtinLn},
      {"sin", &builtinSin},     {"cos", &builtinCos},
  };
  return table;
}

}  // namespace

Value callBuiltin(const std::string& name, const std::vector<Value>& args,
                  const CalcContext& ctx) {
  const auto& table = builtinTable();
  const auto it = table.find(name);
  if (it == table.end()) {
    throw CalcError("unknown function '" + name + "'");
  }
  return it->second(args, ctx);
}

bool isBuiltinFunction(std::string_view name) noexcept {
  const auto& table = builtinTable();
  return table.find(name) != table.end();
}

const std::vector<std::string>& builtinFunctionNames() {
  static const std::vector<std::string> names = []() {
    std::vector<std::string> result;
    result.reserve(builtinTable().size());
    for (const auto& entry : builtinTable()) {
      result.push_back(entry.first);
    }
    return result;
  }();
  return names;
}

}  // namespace gmp_repl
