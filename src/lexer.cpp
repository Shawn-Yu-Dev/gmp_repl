#include "gmp_repl/lexer.hpp"

#include <cctype>
#include <string>

#include "gmp_repl/value.hpp"

namespace gmp_repl {
namespace {

bool isDigit(char c) noexcept {
  return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

bool isIdentifierStart(char c) noexcept {
  return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool isIdentifierPart(char c) noexcept {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

std::string columnText(std::size_t column) {
  return " at column " + std::to_string(column);
}

}  // namespace

const char* tokenTypeName(TokenType type) noexcept {
  switch (type) {
    case TokenType::Number:
      return "number";
    case TokenType::Identifier:
      return "identifier";
    case TokenType::Plus:
      return "'+'";
    case TokenType::Minus:
      return "'-'";
    case TokenType::Star:
      return "'*'";
    case TokenType::Slash:
      return "'/'";
    case TokenType::Caret:
      return "'^'";
    case TokenType::LParen:
      return "'('";
    case TokenType::RParen:
      return "')'";
    case TokenType::Comma:
      return "','";
    case TokenType::Equal:
      return "'='";
    case TokenType::End:
      return "end of input";
  }
  return "token";
}

Lexer::Lexer(std::string_view input) : input_(input) {}

std::vector<Token> Lexer::tokenize() const {
  std::vector<Token> tokens;
  const std::size_t n = input_.size();
  std::size_t i = 0;

  while (i < n) {
    const char c = input_[i];
    if (std::isspace(static_cast<unsigned char>(c)) != 0) {
      ++i;
      continue;
    }

    const std::size_t start = i;

    if (isDigit(c) || (c == '.' && i + 1 < n && isDigit(input_[i + 1]))) {
      while (i < n && isDigit(input_[i])) {
        ++i;
      }
      if (i < n && input_[i] == '.') {
        ++i;
        while (i < n && isDigit(input_[i])) {
          ++i;
        }
      }
      if (i < n && (input_[i] == 'e' || input_[i] == 'E')) {
        ++i;
        if (i < n && (input_[i] == '+' || input_[i] == '-')) {
          ++i;
        }
        if (i >= n || !isDigit(input_[i])) {
          throw CalcError("invalid number: expected exponent digits" +
                          columnText(start + 1));
        }
        while (i < n && isDigit(input_[i])) {
          ++i;
        }
      }
      tokens.push_back(Token{TokenType::Number,
                             std::string(input_.substr(start, i - start)),
                             start + 1});
      continue;
    }

    if (isIdentifierStart(c)) {
      ++i;
      while (i < n && isIdentifierPart(input_[i])) {
        ++i;
      }
      tokens.push_back(Token{TokenType::Identifier,
                             std::string(input_.substr(start, i - start)),
                             start + 1});
      continue;
    }

    TokenType type = TokenType::End;
    switch (c) {
      case '+':
        type = TokenType::Plus;
        break;
      case '-':
        type = TokenType::Minus;
        break;
      case '*':
        type = TokenType::Star;
        break;
      case '/':
        type = TokenType::Slash;
        break;
      case '^':
        type = TokenType::Caret;
        break;
      case '(':
        type = TokenType::LParen;
        break;
      case ')':
        type = TokenType::RParen;
        break;
      case ',':
        type = TokenType::Comma;
        break;
      case '=':
        type = TokenType::Equal;
        break;
      default:
        throw CalcError("invalid character '" + std::string(1, c) + "'" +
                        columnText(start + 1));
    }
    tokens.push_back(Token{type, std::string(1, c), start + 1});
    ++i;
  }

  tokens.push_back(Token{TokenType::End, "", n + 1});
  return tokens;
}

}  // namespace gmp_repl
