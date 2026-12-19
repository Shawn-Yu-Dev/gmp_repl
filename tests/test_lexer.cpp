#include "test_harness.hpp"

#include <string>
#include <vector>

#include "gmp_repl/lexer.hpp"

namespace {

using gmp_repl::Lexer;
using gmp_repl::TokenType;

std::vector<gmp_repl::Token> lex(const std::string& text) {
  return Lexer(text).tokenize();
}

}  // namespace

TEST_CASE(lexer, numbers_and_scientific_notation) {
  const auto tokens = lex("12.5e-2 + .5 * 5. - 1.2E+3 / 0e0");
  CHECK_EQ(tokens.size(), std::size_t{10});
  CHECK(tokens[0].type == TokenType::Number);
  CHECK_EQ(tokens[0].text, std::string("12.5e-2"));
  CHECK(tokens[1].type == TokenType::Plus);
  CHECK(tokens[2].type == TokenType::Number);
  CHECK_EQ(tokens[2].text, std::string(".5"));
  CHECK(tokens[3].type == TokenType::Star);
  CHECK(tokens[4].type == TokenType::Number);
  CHECK_EQ(tokens[4].text, std::string("5."));
  CHECK(tokens[5].type == TokenType::Minus);
  CHECK_EQ(tokens[6].text, std::string("1.2E+3"));
  CHECK(tokens[7].type == TokenType::Slash);
  CHECK_EQ(tokens[8].text, std::string("0e0"));
  CHECK(tokens[9].type == TokenType::End);
}

TEST_CASE(lexer, identifiers_operators_and_parentheses) {
  const auto tokens = lex("x_1 = sqrt(alpha2, (beta - 3) ^ +2)");
  CHECK(tokens[0].type == TokenType::Identifier);
  CHECK_EQ(tokens[0].text, std::string("x_1"));
  CHECK(tokens[1].type == TokenType::Equal);
  CHECK(tokens[2].type == TokenType::Identifier);
  CHECK_EQ(tokens[2].text, std::string("sqrt"));
  CHECK(tokens[3].type == TokenType::LParen);
  CHECK(tokens[4].type == TokenType::Identifier);
  CHECK_EQ(tokens[4].text, std::string("alpha2"));
  CHECK(tokens[5].type == TokenType::Comma);
  CHECK(tokens[6].type == TokenType::LParen);
  CHECK(tokens[7].type == TokenType::Identifier);
  CHECK_EQ(tokens[7].text, std::string("beta"));
  CHECK(tokens[8].type == TokenType::Minus);
  CHECK(tokens[9].type == TokenType::Number);
  CHECK(tokens[10].type == TokenType::RParen);
  CHECK(tokens[11].type == TokenType::Caret);
  CHECK(tokens[12].type == TokenType::Plus);
  CHECK(tokens[13].type == TokenType::Number);
  CHECK(tokens[14].type == TokenType::RParen);
  CHECK(tokens[15].type == TokenType::End);
}

TEST_CASE(lexer, columns_and_empty_input) {
  const auto empty = lex("   ");
  CHECK_EQ(empty.size(), std::size_t{1});
  CHECK(empty[0].type == TokenType::End);
  CHECK_EQ(empty[0].column, std::size_t{4});

  const auto tokens = lex("  12 + abc");
  CHECK_EQ(tokens[0].column, std::size_t{3});
  CHECK_EQ(tokens[2].column, std::size_t{8});
}

TEST_CASE(lexer, rejects_malformed_input) {
  CHECK_THROWS_WITH(lex("1e"), "expected exponent digits");
  CHECK_THROWS_WITH(lex("1e+"), "expected exponent digits");
  CHECK_THROWS_WITH(lex("1e- 2"), "expected exponent digits");
  CHECK_THROWS_WITH(lex("."), "invalid character '.'");
  CHECK_THROWS_WITH(lex("1 @ 2"), "invalid character '@'");
  CHECK_THROWS_WITH(lex("2 + :prec"), "invalid character ':'");
}
