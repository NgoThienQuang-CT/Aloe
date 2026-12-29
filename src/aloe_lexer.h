#pragma once

#include <optional>

#include "aloe_file.h"
#include "aloe_utils.h"

namespace aloe::internal {

// clang-format off
#define TOKEN_TYPE(X)    \
  X(Dot,       ".")      \
  X(Comma,     ",")      \
  X(Colon,     ":")      \
  X(Walrus,    ":=")     \
  X(Semicolon, ";")      \
  X(Lparen,    "(")      \
  X(Rparen,    ")")      \
  X(Lcurly,    "{")      \
  X(Rcurly,    "}")      \
  X(HashLcurly,"#{")     \
  X(Lbrack,    "[")      \
  X(Rbrack,    "]")      \
  X(Add,       "+")      \
  X(Sub,       "-")      \
  X(Mul,       "*")      \
  X(Div,       "/")      \
  X(Mod,       "%")      \
  X(Not,       "!")      \
  X(Question,  "?")      \
  X(Eql,       "=")      \
  X(Deq,       "==")     \
  X(Neq,       "!=")     \
  X(Lss,       "<")      \
  X(Gtr,       ">")      \
  X(Leq,       "<=")     \
  X(Geq,       ">=")     \
  X(Bar,       "|")      \
  X(Concat,    "++")     \
  X(Rarrow,    "->")     \
  X(Larrow,    "<-")     \
  X(Pipeline,  "|>")     \
  X(And,       "and")    \
  X(Case,      "case")   \
  X(Def,       "def")    \
  X(Else,      "else")   \
  X(False,     "false")  \
  X(If,        "if")     \
  X(Let,       "let")    \
  X(Ref,       "ref")    \
  X(Null,      "null")   \
  X(Or,        "or")     \
  X(Orelse,    "orelse") \
  X(True,      "true")   \
  X(When,      "when")   \
  X(With,      "with")   \
  X(Integer,   "integer")\
  X(Double,    "double") \
  X(String,    "string") \
  X(Symbol,    "symbol") \
  X(Extern,    "extern") \
  X(Eof,       "EOF")
// clang-format on

enum class TokenType : U8 {
#define DECLARE(type, ...) type,
  TOKEN_TYPE(DECLARE)
#undef DECLARE
};

struct Token {
  TokenType type = TokenType::Eof;
  Span      span = {};

  [[nodiscard]] auto lexeme() const -> Str;
  [[nodiscard]] auto is_one_of(std::same_as<TokenType> auto... typelist) const -> bool;
};

enum class Enclosure : U8 { Empty, Paren, Block, Bracket, Hash };

class Lexer {
 public:
  static auto init(Str text) -> Lexer;

  [[nodiscard]] auto next() -> CompileResult<Token>;

 private:
  explicit Lexer(Str text);

  [[nodiscard]] static auto can_insert_semi_before(Token token) -> bool;
  [[nodiscard]] static auto can_insert_semi_after(Token token) -> bool;

  [[nodiscard]] auto scan() -> CompileResult<Token>;
  [[nodiscard]] auto can_insert_semi_in_current_enclosure() const -> bool;
  [[nodiscard]] auto has_newline_between(Span fst, Span snd) const -> bool;
  [[nodiscard]] auto accept(Token token, std::optional<Token> next) -> Token;

  Str                  text;
  Usize                index           = 0;
  Token                prev            = { .type = TokenType::Semicolon };
  std::optional<Token> curr            = {};
  Vec<Enclosure>       enclosure_stack = { Enclosure::Empty };
};

auto Token::is_one_of(std::same_as<TokenType> auto... typelist) const -> bool {
  return ((type == typelist) or ...);
}

}  // namespace aloe::internal
