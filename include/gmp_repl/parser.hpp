#pragma once

#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "gmp_repl/value.hpp"

namespace gmp_repl {

struct EvaluationResult {
  Value value;
  std::optional<std::string> assignedVariable;
};

// Holds the evaluation context, variables and the automatic "ans" variable.
// Expressions are parsed and evaluated by the recursive-descent parser in
// parser.cpp.
//
// Grammar:
//   statement   := IDENT '=' expression | expression
//   expression  := additive
//   additive    := multiplicative (('+' | '-') multiplicative)*
//   multiplicative := unary (('*' | '/') unary)*
//   unary       := ('+' | '-') unary | power
//   power       := primary ('^' unary)?          (right-associative)
//   primary     := NUMBER | IDENT | IDENT '(' arguments? ')' | '(' expression ')'
//   arguments   := expression (',' expression)*
//
// Assignment is only recognized as the whole statement. Every successful
// evaluation updates "ans". Failed evaluations leave all state unchanged.
class Evaluator {
public:
  explicit Evaluator(CalcContext context = CalcContext{});

  EvaluationResult evaluate(std::string_view input);

  void setPrecision(unsigned long decimalDigits);
  void setMode(ValueMode mode);

  const CalcContext& context() const noexcept { return context_; }
  const std::map<std::string, Value>& variables() const noexcept {
    return variables_;
  }

  bool removeVariable(const std::string& name);
  void clearVariables();

private:
  friend class Parser;

  Value lookupVariable(const std::string& name) const;

  CalcContext context_;
  std::map<std::string, Value> variables_;
};

}  // namespace gmp_repl
