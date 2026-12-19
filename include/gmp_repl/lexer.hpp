#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace gmp_repl {

enum class TokenType {
  Number,
  Identifier,
  Plus,
  Minus,
  Star,
  Slash,
  Caret,
  LParen,
  RParen,
  Comma,
  Equal,
  End,
};

struct Token {
  TokenType type;
  std::string text;
  std::size_t column;  // 1-based column in the input line
};

const char* tokenTypeName(TokenType type) noexcept;

// Lexer for a single REPL line. Supports decimal numbers (including ".5",
// "5." and scientific notation), identifiers, + - * / ^ = ( ) , and returns
// an End token at the end. Invalid characters or malformed numbers throw
// CalcError.
class Lexer {
public:
  explicit Lexer(std::string_view input);

  std::vector<Token> tokenize() const;

private:
  std::string_view input_;
};

}  // namespace gmp_repl
