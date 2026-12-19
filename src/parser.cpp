#include "gmp_repl/parser.hpp"

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "gmp_repl/builtins.hpp"
#include "gmp_repl/lexer.hpp"

namespace gmp_repl {

class Parser {
public:
  Parser(std::vector<Token> tokens, Evaluator& evaluator)
      : tokens_(std::move(tokens)), evaluator_(evaluator), position_(0) {}

  EvaluationResult parse() {
    if (check(TokenType::End)) {
      throw CalcError("empty expression");
    }

    EvaluationResult result;
    if (check(TokenType::Identifier) &&
        peek(1).type == TokenType::Equal) {
      const Token nameToken = advance();
      advance();  // '='
      if (isBuiltinFunction(nameToken.text)) {
        errorAt(nameToken, "cannot assign to builtin function '" +
                               nameToken.text + "'");
      }
      result.value = parseExpression();
      if (!check(TokenType::End)) {
        errorAt(current(), "unexpected " + describe(current()) +
                               " after assignment");
      }
      result.assignedVariable = nameToken.text;
    } else {
      result.value = parseExpression();
      if (!check(TokenType::End)) {
        errorAt(current(), "unexpected " + describe(current()));
      }
    }

    // Commit state only after the whole statement parsed and evaluated.
    if (result.assignedVariable.has_value()) {
      evaluator_.variables_[*result.assignedVariable] = result.value;
    }
    evaluator_.variables_["ans"] = result.value;
    return result;
  }

private:
  const Token& current() const { return tokens_[position_]; }

  const Token& peek(std::size_t offset) const {
    const std::size_t index = position_ + offset;
    if (index >= tokens_.size()) {
      return tokens_.back();
    }
    return tokens_[index];
  }

  bool check(TokenType type) const { return current().type == type; }

  const Token& advance() {
    const Token& token = tokens_[position_];
    if (position_ + 1 < tokens_.size()) {
      ++position_;
    }
    return token;
  }

  bool match(TokenType type) {
    if (!check(type)) {
      return false;
    }
    advance();
    return true;
  }

  [[noreturn]] void errorAt(const Token& token, const std::string& message) const {
    throw CalcError(message + " at column " + std::to_string(token.column));
  }

  std::string describe(const Token& token) const {
    switch (token.type) {
      case TokenType::End:
        return "end of input";
      case TokenType::Number:
        return "number '" + token.text + "'";
      case TokenType::Identifier:
        return "identifier '" + token.text + "'";
      default:
        return "'" + token.text + "'";
    }
  }

  void expect(TokenType type, const std::string& message) {
    if (!check(type)) {
      errorAt(current(), message + ", found " + describe(current()));
    }
    advance();
  }

  Value parseExpression() { return parseAdditive(); }

  Value parseAdditive() {
    Value left = parseMultiplicative();
    while (check(TokenType::Plus) || check(TokenType::Minus)) {
      const TokenType operation = current().type;
      advance();
      const Value right = parseMultiplicative();
      if (operation == TokenType::Plus) {
        left = addValues(left, right, evaluator_.context_);
      } else {
        left = subValues(left, right, evaluator_.context_);
      }
    }
    return left;
  }

  Value parseMultiplicative() {
    Value left = parseUnary();
    while (check(TokenType::Star) || check(TokenType::Slash)) {
      const TokenType operation = current().type;
      advance();
      const Value right = parseUnary();
      if (operation == TokenType::Star) {
        left = mulValues(left, right, evaluator_.context_);
      } else {
        left = divValues(left, right, evaluator_.context_);
      }
    }
    return left;
  }

  Value parseUnary() {
    if (match(TokenType::Plus)) {
      // Unary plus still normalizes the operand to the current context.
      return convert(parseUnary(), evaluator_.context_.mode,
                     evaluator_.context_.bits());
    }
    if (match(TokenType::Minus)) {
      const Value operand = parseUnary();
      return negateValue(operand, evaluator_.context_);
    }
    return parsePower();
  }

  Value parsePower() {
    const Value base = parsePrimary();
    if (match(TokenType::Caret)) {
      // parseUnary makes the exponent right-associative and also accepts
      // negative integer exponents such as 2^-3.
      const Value exponent = parseUnary();
      return powerValue(base, exponent, evaluator_.context_);
    }
    return base;
  }

  Value parsePrimary() {
    if (check(TokenType::Number)) {
      const Token token = advance();
      const CalcContext& ctx = evaluator_.context_;
      return Value::fromDecimalString(token.text, ctx.mode, ctx.bits());
    }

    if (check(TokenType::Identifier)) {
      const Token nameToken = advance();
      if (match(TokenType::LParen)) {
        if (!isBuiltinFunction(nameToken.text)) {
          errorAt(nameToken, "unknown function '" + nameToken.text + "'");
        }
        std::vector<Value> arguments;
        if (!match(TokenType::RParen)) {
          for (;;) {
            arguments.push_back(parseExpression());
            if (match(TokenType::Comma)) {
              continue;
            }
            if (!check(TokenType::RParen)) {
              errorAt(current(), "expected ')' to close call to '" +
                                     nameToken.text + "', found " +
                                     describe(current()));
            }
            advance();
            break;
          }
        }
        return callBuiltin(nameToken.text, arguments, evaluator_.context_);
      }
      return evaluator_.lookupVariable(nameToken.text);
    }

    if (match(TokenType::LParen)) {
      const Value value = parseExpression();
      if (!check(TokenType::RParen)) {
        errorAt(current(), "expected ')', found " + describe(current()));
      }
      advance();
      return value;
    }

    errorAt(current(), "expected expression, found " + describe(current()));
  }

  std::vector<Token> tokens_;
  Evaluator& evaluator_;
  std::size_t position_;
};

Evaluator::Evaluator(CalcContext context) : context_(context) {
  if (context_.decimalDigits < kMinPrecision ||
      context_.decimalDigits > kMaxPrecision) {
    throw CalcError("precision must be between " +
                    std::to_string(kMinPrecision) + " and " +
                    std::to_string(kMaxPrecision));
  }
}

void Evaluator::setPrecision(unsigned long decimalDigits) {
  if (decimalDigits < kMinPrecision || decimalDigits > kMaxPrecision) {
    throw CalcError("precision must be between " +
                    std::to_string(kMinPrecision) + " and " +
                    std::to_string(kMaxPrecision));
  }
  context_.decimalDigits = decimalDigits;
}

void Evaluator::setMode(ValueMode mode) {
  context_.mode = mode;
}

Value Evaluator::lookupVariable(const std::string& name) const {
  const auto it = variables_.find(name);
  if (it == variables_.end()) {
    if (isBuiltinFunction(name)) {
      throw CalcError("undefined variable '" + name +
                      "' (built-in functions require parentheses)");
    }
    throw CalcError("undefined variable '" + name + "'");
  }
  return convert(it->second, context_.mode, context_.bits());
}

bool Evaluator::removeVariable(const std::string& name) {
  return variables_.erase(name) > 0;
}

void Evaluator::clearVariables() {
  variables_.clear();
}

EvaluationResult Evaluator::evaluate(std::string_view input) {
  Lexer lexer(input);
  std::vector<Token> tokens = lexer.tokenize();
  Parser parser(std::move(tokens), *this);
  return parser.parse();
}

}  // namespace gmp_repl
