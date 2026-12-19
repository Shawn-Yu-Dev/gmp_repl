#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "gmp_repl/value.hpp"

namespace gmp_repl {

// Built-in functions:
//   sqrt(x) abs(x) pow(x, n) fact(n) gcd(a, b) lcm(a, b) mod(a, b)
//   floor(x) ceil(x) pi([digits]) exp(x) ln(x) sin(x) cos(x)
//
// All arguments are converted to ctx.mode / ctx.bits() first. Results are
// returned in ctx.mode. Unknown functions, wrong arity, domain errors and
// non-integer arguments where integers are required throw CalcError.
Value callBuiltin(const std::string& name, const std::vector<Value>& args,
                  const CalcContext& ctx);

bool isBuiltinFunction(std::string_view name) noexcept;

const std::vector<std::string>& builtinFunctionNames();

}  // namespace gmp_repl
