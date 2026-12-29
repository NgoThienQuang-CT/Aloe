#include <array>
#include <bit>
#include <charconv>
#include <ranges>
#include <system_error>

#include "aloe_parser.h"

namespace aloe::internal {

namespace {

[[nodiscard]] constexpr auto token_to_infix_op(TokenType type) -> std::optional<InfixOp> {
  switch (type) {
#define FROM_TOKEN(op, _, tok) \
  case TokenType::tok:         \
    return InfixOp::op;
    INFIX_OP(FROM_TOKEN)
#undef FROM_TOKEN
    default:
      return std::nullopt;
  }
}

[[nodiscard]] constexpr auto token_to_prefix_op(TokenType type) -> std::optional<PrefixOp> {
  switch (type) {
#define FROM_TOKEN(op, _, tok) \
  case TokenType::tok:         \
    return PrefixOp::op;
    PREFIX_OP(FROM_TOKEN)
#undef FROM_TOKEN
    default:
      return std::nullopt;
  }
}

}  // namespace

Parser::Parser(const Source& source, Lexer lexer, Token token) : source(source), lexer(std::move(lexer)), token(token) {}

auto Parser::init(const Source& source) -> CompileResult<Parser> {
  auto lexer = Lexer::init(source.text());
  auto first = unwrap(lexer.next());
  return Parser{ source, std::move(lexer), first };
}

auto Parser::infix_bp(TokenType type) -> std::optional<std::pair<U8, U8>> {
  switch (type) {
    case TokenType::Orelse:
      return { { 15, 16 } };
    case TokenType::Or:
      return { { 20, 21 } };
    case TokenType::And:
      return { { 30, 31 } };
    case TokenType::Deq:
    case TokenType::Neq:
      return { { 40, 41 } };
    case TokenType::Lss:
    case TokenType::Leq:
    case TokenType::Gtr:
    case TokenType::Geq:
      return { { 50, 51 } };
    case TokenType::Add:
    case TokenType::Sub:
    case TokenType::Concat:
      return { { 60, 61 } };
    case TokenType::Mul:
    case TokenType::Div:
    case TokenType::Mod:
      return { { 70, 71 } };
    default:
      return std::nullopt;
  }
}

auto Parser::peek() const -> const Token& {
  return token;
}

auto Parser::advance() -> CompileResult<Token> {
  if (token.type == TokenType::Eof) {
    return token;
  }
  return std::exchange(token, unwrap(lexer.next()));
}

template <typename... Args>
auto Parser::expect(TokenType type, std::format_string<Args...> fmt, Args&&... args) -> CompileResult<Token> {
  if (token.type != type) [[unlikely]] {
    return CompileErr({ std::format(fmt, std::forward<Args>(args)...), token.span });
  }
  return advance();
}

auto Parser::at(TokenType type) const -> bool {
  return peek().type == type;
}

auto Parser::consume(TokenType type) -> CompileResult<bool> {
  if (!at(type)) {
    return false;
  }
  unwrap(advance());
  return true;
}

template <std::same_as<ExprIdx>>
auto Parser::open_buffer() -> Usize {
  return expr_buffer.size();
}

template <std::same_as<StmtIdx>>
auto Parser::open_buffer() -> Usize {
  return stmt_buffer.size();
}

auto Parser::push_buffer(ExprIdx idx) -> void {
  expr_buffer.push_back(idx);
}

auto Parser::push_buffer(StmtIdx idx) -> void {
  stmt_buffer.push_back(idx);
}

template <std::same_as<ExprIdx>>
auto Parser::close_buffer(Usize m) -> ExprExt {
  auto pos = static_cast<U32>(ast.expr_extra.size());
  auto len = static_cast<U32>(expr_buffer.size() - m);

  ast.push(std::span(expr_buffer).subspan(m));
  expr_buffer.resize(m);

  return ExprExt{ .pos = pos, .len = len };
}

template <std::same_as<StmtIdx>>
auto Parser::close_buffer(Usize m) -> StmtExt {
  auto pos = static_cast<U32>(ast.stmt_extra.size());
  auto len = static_cast<U32>(stmt_buffer.size() - m);

  ast.push(std::span(stmt_buffer).subspan(m));
  stmt_buffer.resize(m);

  return StmtExt{ .pos = pos, .len = len };
}

template <typename T, typename F>
  requires std::same_as<T, ExprIdx> or std::same_as<T, StmtIdx>
auto Parser::with_buffer(F&& f) {
  auto m = open_buffer<T>();
  return f().transform([&](Unit) { return close_buffer<T>(m); });
}

template <typename T>
  requires std::same_as<T, ExprIdx> or std::same_as<T, StmtIdx>
auto Parser::list(TokenType sep, TokenType end, CompileResult<T> (Parser::*item)()) -> CompileResult<decltype(close_buffer<T>(0))> {
  return with_buffer<T>([&] -> CompileResult<Unit> {
    if (peek().type != end) {
      do {
        push_buffer(unwrap((this->*item)()));
        if (peek().type != sep)
          break;
        unwrap(advance());
      } while (peek().type != end);
    }
    return Unit{};
  });
}

auto Parser::parse() -> CompileResult<Syntax> {
  ast.root = unwrap(list<StmtIdx>(TokenType::Semicolon, TokenType::Eof, &Parser::parse_stmt));
  unwrap(expect(TokenType::Eof, "expected EOF, got '{}'", peek().lexeme()));
  return ast;
}

auto Parser::parse_stmt() -> CompileResult<StmtIdx> {
  switch (peek().type) {
    case TokenType::Let:
      return parse_define();
    case TokenType::Def:
      return parse_define_function();
    case TokenType::With:
      return parse_with();
    default: {
      auto expr = unwrap(parse_expr());
      if (unwrap(consume(TokenType::Walrus))) {
        auto rhs = unwrap(parse_expr());
        return ast.push(Stmt::Assign{ .target = expr, .expr = rhs }, Span::join(ast.at(expr).span, ast.at(rhs).span));
      }
      return ast.push(Stmt::Expr{ .expr = expr }, ast.at(expr).span);
    }
  }
}

auto Parser::parse_define() -> CompileResult<StmtIdx> {
  auto let_token = unwrap(advance());

  if (unwrap(consume(TokenType::Lparen))) {
    auto name_list = unwrap(list(TokenType::Comma, TokenType::Rparen, &Parser::parse_name));
    unwrap(expect(TokenType::Rparen, "expected ')' after name list in declaration, got '{}'", peek().lexeme()));
    if (name_list.len < 2) [[unlikely]] {
      return CompileErr({ "expected at least 2 names in destructuring declaration", Span::join(let_token.span, peek().span) });
    }
    unwrap(expect(TokenType::Eql, "expected '=' after name list in declaration, got '{}'", peek().lexeme()));
    auto expr = unwrap(parse_expr());

    return ast.push(
      Stmt::DefineDestruct{
        .name_list = name_list,
        .expr      = expr,
      },
      Span::join(let_token.span, ast.at(expr).span)
    );
  }

  auto name = unwrap(parse_symbol([&] { return std::format("expected name after 'let' in declaration, got '{}'", peek().lexeme()); }));
  unwrap(expect(TokenType::Eql, "expected '=' after name in declaration, got '{}'", peek().lexeme()));
  auto expr = unwrap(parse_expr());

  return ast.push(
    Stmt::Define{
      .name = name,
      .expr = expr,
    },
    Span::join(let_token.span, ast.at(expr).span)
  );
}

auto Parser::parse_define_function() -> CompileResult<StmtIdx> {
  auto def_token = unwrap(advance());
  auto name      = unwrap(parse_symbol([&] { return std::format("expected name after 'def' in declaration, got '{}'", peek().lexeme()); }));
  unwrap(expect(TokenType::Lparen, "expected '(' after function name in 'def', got '{}'", peek().lexeme()));
  auto params = unwrap(list<ExprIdx>(TokenType::Comma, TokenType::Rparen, &Parser::parse_param));
  unwrap(expect(TokenType::Rparen, "expected ')' after parameters in 'def', got '{}'", peek().lexeme()));

  ExprIdx body = ExprIdx::None;
  if (at(TokenType::Lcurly)) {
    body = unwrap(parse_sequence());
  }
  else {
    unwrap(expect(TokenType::Rarrow, "expected '->' or '{{' after parameters in 'def', got '{}'", peek().lexeme()));
    body = unwrap(parse_expr());
  }

  auto span = Span::join(def_token.span, ast.at(body).span);
  auto func = ast.push(Expr::Function{ .params = params, .body = body }, span);
  return ast.push(Stmt::Define{ .name = name, .expr = func }, span);
}

auto Parser::parse_with() -> CompileResult<StmtIdx> {
  auto with_token = unwrap(advance());
  auto params     = unwrap(list<ExprIdx>(TokenType::Comma, TokenType::Larrow, &Parser::parse_param));
  unwrap(expect(TokenType::Larrow, "expected '<-' after 'with' bindings, got '{}'", peek().lexeme()));
  auto rhs = unwrap(parse_expr());
  unwrap(consume(TokenType::Semicolon));

  auto stmt_list = unwrap(with_buffer<StmtIdx>([&] -> CompileResult<Unit> {
    if (!at(TokenType::Rcurly) and !at(TokenType::Eof)) {
      do {
        push_buffer(unwrap(parse_stmt()));
      } while (unwrap(consume(TokenType::Semicolon)) and !at(TokenType::Rcurly) and !at(TokenType::Eof));
    }
    return Unit{};
  }));
  if (stmt_list.len == 0) [[unlikely]] {
    return CompileErr({ "expected at least one statement after 'with'", with_token.span });
  }

  auto body_span = Span::join(ast.at(ast.at(stmt_list).front()).span, ast.at(ast.at(stmt_list).back()).span);
  auto body      = ast.push(Expr::Sequence{ .stmt_list = stmt_list }, body_span);
  auto func      = ast.push(Expr::Function{ .params = params, .body = body }, Span::join(with_token.span, body_span));
  auto span      = Span::join(with_token.span, body_span);
  return ast.push(
    Stmt::Expr{
      .expr = std::visit(
        Overload{
          [&](const Expr::Call& call) {
            return ast.push(
              Expr::Call{
                .func = call.func,
                .args = *with_buffer<ExprIdx>([&] -> CompileResult<Unit> {
                  expr_buffer.append_range(ast.at(call.args));
                  push_buffer(func);
                  return Unit{};
                }),
              },
              span
            );
          },
          [&](const auto&) {
            //>
            return ast.push(Expr::Call{ .func = rhs, .args = ast.push(std::array{ func }) }, span);
          },
        },
        ast.at(rhs).type
      ),
    },
    span
  );
}

auto Parser::parse_expr() -> CompileResult<ExprIdx> {
  return parse_expr(0);
}

auto Parser::parse_expr(U8 min_bp) -> CompileResult<ExprIdx> {
  auto lhs = unwrap(parse_primary());

  for (;;) {
    switch (peek().type) {
      case TokenType::Lparen:
        if (call_bp < min_bp) {
          return lhs;
        }
        lhs = unwrap(parse_call(lhs));
        break;
      case TokenType::Lbrack:
        if (index_bp < min_bp) {
          return lhs;
        }
        lhs = unwrap(parse_index(lhs));
        break;
      case TokenType::Dot:
        if (field_bp < min_bp) {
          return lhs;
        }
        lhs = unwrap(parse_field(lhs));
        break;
      case TokenType::Question:
        if (existential_bp < min_bp) {
          return lhs;
        }
        lhs = unwrap(parse_existential(lhs));
        break;
      case TokenType::Pipeline:
        if (pipeline_bp < min_bp) {
          return lhs;
        }
        lhs = unwrap(parse_pipeline(lhs));
        break;
      default:
        if (auto bp = infix_bp(peek().type); !bp) {
          return lhs;
        }
        else if (auto [lbp, rbp] = *bp; lbp < min_bp) {
          return lhs;
        }
        else {
          auto op_token = unwrap(advance());
          auto rhs      = unwrap(parse_expr(rbp));

          lhs = ast.push(
            Expr::Infix{
              .op  = *token_to_infix_op(op_token.type),
              .lhs = lhs,
              .rhs = rhs,
            },
            Span::join(ast.at(lhs).span, ast.at(rhs).span)
          );
        }
    }
  }
}

auto Parser::parse_call(ExprIdx lhs) -> CompileResult<ExprIdx> {
  unwrap(advance());
  auto args   = unwrap(list<ExprIdx>(TokenType::Comma, TokenType::Rparen, &Parser::parse_expr));
  auto rparen = unwrap(expect(TokenType::Rparen, "expected ')' after call's arguments, got '{}'", peek().lexeme()));
  return ast.push(Expr::Call{ .func = lhs, .args = args }, Span::join(ast.at(lhs).span, rparen.span));
}

auto Parser::parse_index(ExprIdx lhs) -> CompileResult<ExprIdx> {
  unwrap(advance());
  auto index  = unwrap(parse_expr());
  auto rbrack = unwrap(expect(TokenType::Rbrack, "expected ']' after index expression, got '{}'", peek().lexeme()));
  return ast.push(Expr::Index{ .target = lhs, .index = index }, Span::join(ast.at(lhs).span, rbrack.span));
}

auto Parser::parse_field(ExprIdx lhs) -> CompileResult<ExprIdx> {
  unwrap(advance());
  auto name = unwrap(parse_symbol([&] { return std::format("expected field name after '.', got '{}'", peek().lexeme()); }));
  return ast.push(Expr::Field{ .target = lhs, .name = name }, Span::join(ast.at(lhs).span, ast.at(name).span));
}

auto Parser::parse_existential(ExprIdx lhs) -> CompileResult<ExprIdx> {
  auto q    = unwrap(advance());
  auto null = ast.push(Expr::Atom{ .value = std::numeric_limits<U8>::max() }, q.span);
  return ast.push(Expr::Infix{ .op = InfixOp::Neq, .lhs = lhs, .rhs = null }, Span::join(ast.at(lhs).span, q.span));
}

auto Parser::parse_pipeline(ExprIdx lhs) -> CompileResult<ExprIdx> {
  unwrap(advance());
  auto rhs  = unwrap(parse_expr(call_bp));
  auto span = Span::join(ast.at(lhs).span, ast.at(rhs).span);

  return std::visit(
    Overload{
      [&](const Expr::Call& call) {
        return ast.push(
          Expr::Call{
            .func = call.func,
            .args = *with_buffer<ExprIdx>([&] -> CompileResult<Unit> {
              push_buffer(lhs);
              expr_buffer.append_range(ast.at(call.args));
              return Unit{};
            }),
          },
          span
        );
      },
      [&](const auto&) {
        //>
        return ast.push(Expr::Call{ .func = rhs, .args = ast.push(std::array{ lhs }) }, span);
      },
    },
    ast.at(rhs).type
  );
}

auto Parser::parse_primary() -> CompileResult<ExprIdx> {
  switch (peek().type) {
    case TokenType::Null: {
      auto token = unwrap(advance());
      return ast.push(Expr::Atom{ .value = std::numeric_limits<U8>::max() }, token.span);
    }
    case TokenType::False: {
      auto token = unwrap(advance());
      return ast.push(Expr::Atom{ .value = 0 }, token.span);
    }
    case TokenType::True: {
      auto token = unwrap(advance());
      return ast.push(Expr::Atom{ .value = 1 }, token.span);
    }
    case TokenType::Integer:
      return parse_integer();
    case TokenType::Double:
      return parse_double();
    case TokenType::String: {
      auto token = unwrap(advance());
      return ast.push(Expr::String{}, token.span);
    }
    case TokenType::Symbol: {
      auto token = unwrap(advance());
      return ast.push(Expr::Symbol{}, token.span);
    }
    case TokenType::Extern: {
      auto token = unwrap(advance());
      return ast.push(Expr::Extern{}, token.span);
    }
    case TokenType::Lparen:
      return parse_pair();
    case TokenType::Lbrack:
      return parse_vector();
    case TokenType::HashLcurly:
      return parse_hash();
    case TokenType::Sub:
    case TokenType::Not:
      return parse_prefix();
    case TokenType::Ref:
      return parse_refcell();
    case TokenType::Lcurly:
      return parse_sequence();
    case TokenType::If:
      return parse_cond();
    case TokenType::Case:
      return parse_case();
    case TokenType::Bar:
      return parse_function();
    default:
      return CompileErr({ std::format("expected expression, got '{}'", peek().lexeme()), peek().span });
  }
}

auto Parser::parse_integer() -> CompileResult<ExprIdx> {
  auto token = unwrap(advance());
  auto slice = source[token.span];
  I64  value{};
  auto [ptr, errc] = std::from_chars(slice.data(), slice.data() + slice.size(), value);
  if (errc != std::errc{} or ptr != slice.data() + slice.size()) [[unlikely]] {
    return CompileErr({ std::format("invalid integer '{}'", slice), token.span });
  }
  return ast.push(Expr::Integer{ .value = std::bit_cast<std::array<U8, 8>>(value) }, token.span);
}

auto Parser::parse_double() -> CompileResult<ExprIdx> {
  auto token = unwrap(advance());
  auto slice = source[token.span];
  F64  value{};
  auto [ptr, errc] = std::from_chars(slice.data(), slice.data() + slice.size(), value);
  if (errc != std::errc{} or ptr != slice.data() + slice.size()) [[unlikely]] {
    return CompileErr({ std::format("invalid double '{}'", slice), token.span });
  }
  return ast.push(Expr::Double{ .value = std::bit_cast<std::array<U8, 8>>(value) }, token.span);
}

auto Parser::parse_prefix() -> CompileResult<ExprIdx> {
  auto op_token = unwrap(advance());
  auto expr     = unwrap(parse_expr(prefix_bp));
  return ast.push(
    Expr::Prefix{
      .op   = *token_to_prefix_op(op_token.type),
      .expr = expr,
    },
    Span::join(op_token.span, ast.at(expr).span)
  );
}

auto Parser::parse_refcell() -> CompileResult<ExprIdx> {
  auto ref_token = unwrap(advance());
  auto expr      = unwrap(parse_expr());
  return ast.push(Expr::Refcell{ .expr = expr }, Span::join(ref_token.span, ast.at(expr).span));
}

auto Parser::parse_pair() -> CompileResult<ExprIdx> {
  auto lparen = unwrap(advance());

  auto fst = unwrap(parse_expr());
  if (!unwrap(consume(TokenType::Comma))) {
    unwrap(expect(TokenType::Rparen, "expected ')' after expression, got '{}'", peek().lexeme()));
    return fst;
  }

  auto lst = Vec<ExprIdx>{ fst };
  do {
    lst.push_back(unwrap(parse_expr()));
  } while (unwrap(consume(TokenType::Comma)));

  auto rparen = unwrap(expect(TokenType::Rparen, "expected ')' after pair elements, got '{}'", peek().lexeme()));

  auto acc = lst.back();
  lst.pop_back();
  for (const auto& elt : lst | std::views::reverse) {
    acc = ast.push(Expr::Pair{ .fst = elt, .snd = acc }, Span::join(ast.at(elt).span, rparen.span));
  }

  ast.at(acc).span = Span::join(lparen.span, rparen.span);
  return acc;
}

auto Parser::parse_vector() -> CompileResult<ExprIdx> {
  auto lbrack = unwrap(advance());
  auto elts   = unwrap(list<ExprIdx>(TokenType::Comma, TokenType::Rbrack, &Parser::parse_expr));
  auto rbrack = unwrap(expect(TokenType::Rbrack, "expected ']' after vector elements, got '{}'", peek().lexeme()));
  return ast.push(Expr::Vector{ .elts = elts }, Span::join(lbrack.span, rbrack.span));
}

auto Parser::parse_hash() -> CompileResult<ExprIdx> {
  auto lcurly = unwrap(advance());
  auto elts   = unwrap(with_buffer<ExprIdx>([&] -> CompileResult<Unit> {
    if (!at(TokenType::Rcurly)) {
      do {
        push_buffer(unwrap(parse_hash_key()));
        unwrap(expect(TokenType::Colon, "expected ':' after hash key, got '{}'", peek().lexeme()));
        push_buffer(unwrap(parse_expr()));
        if (peek().type != TokenType::Comma) {
          break;
        }
        unwrap(advance());
      } while (!at(TokenType::Rcurly));
    }
    return Unit{};
  }));
  auto rcurly = unwrap(expect(TokenType::Rcurly, "expected '}}' after hash entries, got '{}'", peek().lexeme()));
  return ast.push(Expr::Hash{ .elts = elts }, Span::join(lcurly.span, rcurly.span));
}

auto Parser::parse_hash_key() -> CompileResult<ExprIdx> {
  if (at(TokenType::Symbol)) {
    auto tok = unwrap(advance());
    return ast.push(Expr::String{}, tok.span);
  }
  return parse_expr();
}

auto Parser::parse_sequence() -> CompileResult<ExprIdx> {
  auto lcurly = unwrap(expect(TokenType::Lcurly, "expected '{{' for block, got '{}'", peek().lexeme()));
  auto stmts  = unwrap(list<StmtIdx>(TokenType::Semicolon, TokenType::Rcurly, &Parser::parse_stmt));
  auto rcurly = unwrap(expect(TokenType::Rcurly, "expected '}}' after block, got '{}'", peek().lexeme()));
  return ast.push(Expr::Sequence{ .stmt_list = stmts }, Span::join(lcurly.span, rcurly.span));
}

auto Parser::parse_cond() -> CompileResult<ExprIdx> {
  auto if_token = unwrap(advance());
  auto cond     = unwrap(parse_expr());
  auto then_    = unwrap(parse_sequence());
  auto else_    = ExprIdx::None;
  if (unwrap(consume(TokenType::Else))) {
    switch (peek().type) {
      case TokenType::If:
        else_ = unwrap(parse_cond());
        break;
      case TokenType::Lcurly:
        else_ = unwrap(parse_sequence());
        break;
      default:
        return CompileErr({ std::format("expected 'if' or '{{' after 'else', got '{}'", peek().lexeme()), peek().span });
    }
  }

  return ast.push(
    Expr::Cond{
      .cond  = cond,
      .then_ = then_,
      .else_ = else_,
    },
    Span::join(if_token.span, ast.at(else_ != ExprIdx::None ? else_ : then_).span)
  );
}

auto Parser::parse_case() -> CompileResult<ExprIdx> {
  auto case_token = unwrap(advance());
  auto subject    = at(TokenType::Lcurly) ? ExprIdx::None : unwrap(parse_expr());
  unwrap(expect(TokenType::Lcurly, "expected '{{' after 'case', got '{}'", peek().lexeme()));

  auto fallback = ExprIdx::None;

  auto arms = unwrap(with_buffer<ExprIdx>([&] -> CompileResult<Unit> {
    while (!at(TokenType::Rcurly)) {
      switch (peek().type) {
        case TokenType::When: {
          if (fallback != ExprIdx::None) [[unlikely]] {
            return CompileErr({ "unexpected 'when' after 'else' in case", peek().span });
          }
          unwrap(advance());
          auto lhs = unwrap(parse_expr());
          unwrap(expect(TokenType::Rarrow, "expected '->' after 'when' condition, got '{}'", peek().lexeme()));
          auto rhs = unwrap(parse_expr());
          push_buffer(lhs);
          push_buffer(rhs);
          break;
        }
        case TokenType::Else: {
          if (fallback != ExprIdx::None) [[unlikely]] {
            return CompileErr({ "duplicate 'else' in case", peek().span });
          }
          unwrap(advance());
          unwrap(expect(TokenType::Rarrow, "expected '->' after 'else' in case, got '{}'", peek().lexeme()));
          fallback = unwrap(parse_expr());
          break;
        }
        default:
          return CompileErr({ std::format("expected 'when' or 'else' in case, got '{}'", peek().lexeme()), peek().span });
      }
      unwrap(consume(TokenType::Semicolon));
    }

    return Unit{};
  }));

  auto rcurly = unwrap(expect(TokenType::Rcurly, "expected '}}' after case, got '{}'", peek().lexeme()));
  return ast.push(
    Expr::Case{
      .subject  = subject,
      .arms     = arms,
      .fallback = fallback,
    },
    Span::join(case_token.span, rcurly.span)
  );
}

auto Parser::parse_function() -> CompileResult<ExprIdx> {
  auto bar_token = unwrap(advance());
  auto params    = unwrap(list<ExprIdx>(TokenType::Comma, TokenType::Bar, &Parser::parse_param));
  unwrap(expect(TokenType::Bar, "expected '|' after function parameters, got '{}'", peek().lexeme()));
  auto body = unwrap(parse_expr());

  return ast.push(
    Expr::Function{
      .params = params,
      .body   = body,
    },
    Span::join(bar_token.span, ast.at(body).span)
  );
}

auto Parser::parse_name() -> CompileResult<ExprIdx> {
  return parse_symbol([&] { return std::format("expected name in declaration, got '{}'", peek().lexeme()); });
}

auto Parser::parse_param() -> CompileResult<ExprIdx> {
  return parse_symbol([&] { return std::format("expected parameter name in function, got '{}'", peek().lexeme()); });
}

auto Parser::parse_symbol(auto&& on_error) -> CompileResult<ExprIdx> {
  if (!at(TokenType::Symbol)) [[unlikely]] {
    return CompileErr({ on_error(), token.span });
  }
  auto symbol = unwrap(advance());
  return ast.push(Expr::Symbol{}, symbol.span);
}

}  // namespace aloe::internal
