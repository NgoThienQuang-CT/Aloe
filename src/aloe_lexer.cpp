#include "aloe_lexer.h"

namespace aloe::internal {

namespace {

auto token_lexeme(TokenType type) -> Str {
  switch (type) {
#define LEXEME(type, lexeme) \
  case TokenType::type:      \
    return lexeme;
    TOKEN_TYPE(LEXEME)
#undef LEXEME
  }
}

[[nodiscard]] auto token_lookup(Str symbol) -> TokenType {
  auto check = [&](Usize start, Str rest, TokenType type) {
    return symbol.size() == start + rest.size() and symbol.substr(start) == rest ? type : TokenType::Symbol;
  };

  switch (symbol[0]) {
    case 'a':
      return check(1, "nd", TokenType::And);
    case 'c':
      return check(1, "ase", TokenType::Case);
    case 'd':
      return check(1, "ef", TokenType::Def);
    case 'e':
      return check(1, "lse", TokenType::Else);
    case 'f':
      return check(1, "alse", TokenType::False);
    case 'i':
      return check(1, "f", TokenType::If);
    case 'l':
      return check(1, "et", TokenType::Let);
    case 'n':
      return check(1, "ull", TokenType::Null);
    case 'o':
      switch (symbol.size()) {
        case 2:
          return check(1, "r", TokenType::Or);
        case 6:
          return check(1, "relse", TokenType::Orelse);
        default:
          return TokenType::Symbol;
      }
    case 'r':
      return check(1, "ef", TokenType::Ref);
    case 't':
      return check(1, "rue", TokenType::True);
    case 'w':
      switch (symbol.size()) {
        case 4:
          switch (symbol[1]) {
            case 'h':
              return check(2, "en", TokenType::When);
            case 'i':
              return check(2, "th", TokenType::With);
            default:
              return TokenType::Symbol;
          }
        default:
          return TokenType::Symbol;
      }
    default:
      return TokenType::Symbol;
  }
}

}  // namespace

auto Token::lexeme() const -> Str {
  return token_lexeme(type);
}

Lexer::Lexer(Str text) : text(text) {}

auto Lexer::init(Str text) -> Lexer {
  return Lexer{ text };
}

auto Lexer::scan() -> CompileResult<Token> {
  auto start = static_cast<U32>(index);

  auto lookahead = [&](Usize n = 0) {
    return index + n >= text.size() ? '\0' : text[index + n];
  };

  auto make_token = [&](TokenType type) {
    return Token{ .type = type, .span = { .pos = start, .end = static_cast<U32>(index) } };
  };

  auto make_error = [&](String message) {
    auto end = static_cast<U32>(index);
    return CompileErr(std::pair(std::move(message), Span{ .pos = start, .end = end }));
  };

lex_start:
  start = index;
  switch (lookahead()) {
    case '\0':
      if (index >= text.size())
        return make_token(TokenType::Eof);
      index++;
      return make_error("unexpected symbol");
    case ' ':
    case '\t':
    case '\r':
    case '\n':
      index++;
      goto lex_start;
    case '"':
      goto lex_str;
    case 'A' ... 'Z':
    case 'a' ... 'z':
    case '_':
      goto lex_sym;
    case '@':
      goto lex_ext;
    case '0' ... '9':
      goto lex_num;
    case '#':
      goto lex_hash;
    case '+':
      goto lex_add;
    case '-':
      goto lex_sub;
    case '*':
      index++;
      return make_token(TokenType::Mul);
    case '/':
      goto lex_div;
    case '%':
      index++;
      return make_token(TokenType::Mod);
    case '=':
      goto lex_eql;
    case '!':
      goto lex_not;
    case '?':
      index++;
      return make_token(TokenType::Question);
    case '<':
      goto lex_lss;
    case '>':
      goto lex_gtr;
    case '|':
      goto lex_bar;
    case '.':
      index++;
      return make_token(TokenType::Dot);
    case ',':
      index++;
      return make_token(TokenType::Comma);
    case ':':
      goto lex_colon;
    case ';':
      index++;
      return make_token(TokenType::Semicolon);
    case '(':
      index++;
      return make_token(TokenType::Lparen);
    case ')':
      index++;
      return make_token(TokenType::Rparen);
    case '{':
      index++;
      return make_token(TokenType::Lcurly);
    case '}':
      index++;
      return make_token(TokenType::Rcurly);
    case '[':
      index++;
      return make_token(TokenType::Lbrack);
    case ']':
      index++;
      return make_token(TokenType::Rbrack);
    default:
      index++;
      return make_error("unexpected symbol");
  }
lex_str:
  index++;
  for (;;) {
    switch (lookahead()) {
      case '\0':
      case '\n':
        return make_error("unterminated string");
      case '\\':
        index++;
        switch (lookahead()) {
          case 'n':
          case 'r':
          case 't':
          case '"':
          case '\\':
          case '\n':
            index++;
            break;
          case '\r':
            if (lookahead(1) == '\n') {
              index++;
            }
            index++;
            break;
          case '\0':
            return make_error("unterminated string");
          default:
            return make_error("unknown escape sequence");
        }
        break;
      case '"':
        index++;
        return ({
          auto result = make_token(TokenType::String);
          result.span.pos += 1;
          result.span.end -= 1;
          result;
        });
      default:
        index++;
        break;
    }
  }
lex_str2:
  index++;
  for (;;) {
    switch (lookahead()) {
      case 'A' ... 'Z':
      case 'a' ... 'z':
      case '0' ... '9':
      case '_':
        index++;
        break;
      default:
        return make_token(TokenType::String);
    }
  }
lex_sym:
  index++;
  for (;;) {
    switch (lookahead()) {
      case 'A' ... 'Z':
      case 'a' ... 'z':
      case '0' ... '9':
      case '_':
        index++;
        break;
      case '!':
        if (lookahead(1) != '=') {
          index++;
        }
        [[fallthrough]];
      default:
        return make_token(token_lookup(text.substr(start, index - start)));
    }
  }
lex_ext:
  index++;
  switch (lookahead()) {
    case 'A' ... 'Z':
    case 'a' ... 'z':
    case '_':
      start = index;
      index++;
      for (;;) {
        switch (lookahead()) {
          case 'A' ... 'Z':
          case 'a' ... 'z':
          case '0' ... '9':
          case '_':
            index++;
            break;
          default:
            return make_token(TokenType::Extern);
        }
      }
    default:
      return make_error("unexpected symbol");
  }
lex_num:
  index++;
  for (;;) {
    switch (lookahead()) {
      case '0' ... '9':
        index++;
        break;
      case '.':
        switch (lookahead(1)) {
          case '0' ... '9':
            index++;
            goto lex_num2;
          default:
            return make_token(TokenType::Integer);
        }
      default:
        return make_token(TokenType::Integer);
    }
  }
lex_num2:
  index++;
  for (;;) {
    switch (lookahead()) {
      case '0' ... '9':
        index++;
        break;
      default:
        return make_token(TokenType::Double);
    }
  }
lex_bar:
  index++;
  switch (lookahead()) {
    case '>':
      index++;
      return make_token(TokenType::Pipeline);
    default:
      return make_token(TokenType::Bar);
  }
lex_add:
  index++;
  switch (lookahead()) {
    case '+':
      index++;
      return make_token(TokenType::Concat);
    default:
      return make_token(TokenType::Add);
  }
lex_sub:
  index++;
  switch (lookahead()) {
    case '>':
      index++;
      return make_token(TokenType::Rarrow);
    default:
      return make_token(TokenType::Sub);
  }
lex_eql:
  index++;
  switch (lookahead()) {
    case '=':
      index++;
      return make_token(TokenType::Deq);
    default:
      return make_token(TokenType::Eql);
  }
lex_not:
  index++;
  switch (lookahead()) {
    case '=':
      index++;
      return make_token(TokenType::Neq);
    default:
      return make_token(TokenType::Not);
  }
lex_colon:
  index++;
  switch (lookahead()) {
    case 'A' ... 'Z':
    case 'a' ... 'z':
    case '_':
      start = index;
      goto lex_str2;
    case '=':
      index++;
      return make_token(TokenType::Walrus);
    default:
      return make_token(TokenType::Colon);
  }
lex_lss:
  index++;
  switch (lookahead()) {
    case '=':
      index++;
      return make_token(TokenType::Leq);
    case '-':
      index++;
      return make_token(TokenType::Larrow);
    default:
      return make_token(TokenType::Lss);
  }
lex_gtr:
  index++;
  switch (lookahead()) {
    case '=':
      index++;
      return make_token(TokenType::Geq);
    default:
      return make_token(TokenType::Gtr);
  }
lex_div:
  index++;
  switch (lookahead()) {
    case '/':
      goto lex_comment;
    default:
      return make_token(TokenType::Div);
  }
lex_comment:
  index++;
  for (;;) {
    switch (lookahead()) {
      case '\0':
        return make_token(TokenType::Eof);
      case '\n':
        index++;
        goto lex_start;
      default:
        index++;
        break;
    }
  }
lex_hash:
  index++;
  switch (lookahead()) {
    case '{':
      index++;
      return make_token(TokenType::HashLcurly);
    default:
      return make_error("unexpected symbol");
  }
}

auto Lexer::can_insert_semi_before(Token token) -> bool {
  return !token.is_one_of(TokenType::Else, TokenType::Pipeline);
}

auto Lexer::can_insert_semi_after(Token token) -> bool {
  return token.is_one_of(
    TokenType::Symbol,
    TokenType::Extern,
    TokenType::Integer,
    TokenType::Double,
    TokenType::String,
    TokenType::Null,
    TokenType::True,
    TokenType::False,
    TokenType::Rparen,
    TokenType::Rcurly,
    TokenType::Rbrack,
    TokenType::Question
  );
}

auto Lexer::can_insert_semi_in_current_enclosure() const -> bool {
  switch (enclosure_stack.back()) {
    case Enclosure::Empty:
    case Enclosure::Block:
      return true;
    default:
      return false;
  }
}

auto Lexer::has_newline_between(Span fst, Span snd) const -> bool {
  return text.substr(fst.end, snd.pos - fst.end).contains('\n');
}

auto Lexer::accept(Token token, std::optional<Token> next) -> Token {
  prev = token;
  curr = next;

  switch (token.type) {
    case TokenType::Lparen:
      enclosure_stack.push_back(Enclosure::Paren);
      break;
    case TokenType::Lcurly:
      enclosure_stack.push_back(Enclosure::Block);
      break;
    case TokenType::HashLcurly:
      enclosure_stack.push_back(Enclosure::Hash);
      break;
    case TokenType::Lbrack:
      enclosure_stack.push_back(Enclosure::Bracket);
      break;
    case TokenType::Rparen:
      if (enclosure_stack.back() == Enclosure::Paren) {
        enclosure_stack.pop_back();
      }
      break;
    case TokenType::Rcurly:
      if (enclosure_stack.back() == Enclosure::Block or enclosure_stack.back() == Enclosure::Hash) {
        enclosure_stack.pop_back();
      }
      break;
    case TokenType::Rbrack:
      if (enclosure_stack.back() == Enclosure::Bracket) {
        enclosure_stack.pop_back();
      }
      break;
    default:
  }

  return token;
}

auto Lexer::next() -> CompileResult<Token> {
  if (curr) {
    return accept(curr.value(), std::nullopt);
  }

  auto curr_token      = unwrap(scan());
  auto can_insert_semi =                             //>
    has_newline_between(prev.span, curr_token.span)  //>
    and can_insert_semi_in_current_enclosure()       //>
    and can_insert_semi_after(prev)                  //>
    and can_insert_semi_before(curr_token);          //>

  if (can_insert_semi) {
    auto semi_token = Token{
      .type = TokenType::Semicolon,
      .span = {
        .pos = prev.span.end,
        .end = prev.span.end,
      },
    };
    return accept(semi_token, curr_token);
  }

  return accept(curr_token, std::nullopt);
}

}  // namespace aloe::internal
