#pragma once

#include <format>
#include <optional>

#include "aloe_file.h"
#include "aloe_lexer.h"
#include "aloe_syntax.h"
#include "aloe_utils.h"

namespace aloe::internal {

class Parser {
 public:
  static auto init(const Source& source) -> CompileResult<Parser>;

  auto parse() -> CompileResult<Syntax>;

 private:
  static constexpr U8 pipeline_bp    = 10;
  static constexpr U8 prefix_bp      = 80;
  static constexpr U8 call_bp        = 90;
  static constexpr U8 index_bp       = call_bp;
  static constexpr U8 field_bp       = call_bp;
  static constexpr U8 existential_bp = call_bp;

  Parser(const Source& source, Lexer lexer, Token token);

  [[nodiscard]] static auto infix_bp(TokenType type) -> std::optional<std::pair<U8, U8>>;

  [[nodiscard]] auto peek() const -> const Token&;
  [[nodiscard]] auto advance() -> CompileResult<Token>;
  template <typename... Args>
  auto               expect(TokenType type, std::format_string<Args...> fmt, Args&&... args) -> CompileResult<Token>;
  [[nodiscard]] auto at(TokenType type) const -> bool;
  auto               consume(TokenType type) -> CompileResult<bool>;

  template <std::same_as<ExprIdx>>
  [[nodiscard]] auto open_buffer() -> Usize;
  template <std::same_as<StmtIdx>>
  [[nodiscard]] auto open_buffer() -> Usize;
  auto               push_buffer(ExprIdx idx) -> void;
  auto               push_buffer(StmtIdx idx) -> void;
  template <std::same_as<ExprIdx>>
  [[nodiscard]] auto close_buffer(Usize m) -> ExprExt;
  template <std::same_as<StmtIdx>>
  [[nodiscard]] auto close_buffer(Usize m) -> StmtExt;
  template <typename T, typename F>
    requires std::same_as<T, ExprIdx> or std::same_as<T, StmtIdx>
  auto with_buffer(F&& f);
  template <typename T>
    requires std::same_as<T, ExprIdx> or std::same_as<T, StmtIdx>
  auto list(TokenType sep, TokenType end, CompileResult<T> (Parser::*item)()) -> CompileResult<decltype(close_buffer<T>(0))>;

  auto parse_stmt() -> CompileResult<StmtIdx>;
  auto parse_define() -> CompileResult<StmtIdx>;
  auto parse_define_function() -> CompileResult<StmtIdx>;
  auto parse_with() -> CompileResult<StmtIdx>;
  auto parse_expr() -> CompileResult<ExprIdx>;
  auto parse_expr(U8 min_bp) -> CompileResult<ExprIdx>;
  auto parse_call(ExprIdx lhs) -> CompileResult<ExprIdx>;
  auto parse_index(ExprIdx lhs) -> CompileResult<ExprIdx>;
  auto parse_field(ExprIdx lhs) -> CompileResult<ExprIdx>;
  auto parse_existential(ExprIdx lhs) -> CompileResult<ExprIdx>;
  auto parse_pipeline(ExprIdx lhs) -> CompileResult<ExprIdx>;
  auto parse_primary() -> CompileResult<ExprIdx>;
  auto parse_integer() -> CompileResult<ExprIdx>;
  auto parse_double() -> CompileResult<ExprIdx>;
  auto parse_prefix() -> CompileResult<ExprIdx>;
  auto parse_refcell() -> CompileResult<ExprIdx>;
  auto parse_pair() -> CompileResult<ExprIdx>;
  auto parse_vector() -> CompileResult<ExprIdx>;
  auto parse_hash() -> CompileResult<ExprIdx>;
  auto parse_hash_key() -> CompileResult<ExprIdx>;
  auto parse_sequence() -> CompileResult<ExprIdx>;
  auto parse_cond() -> CompileResult<ExprIdx>;
  auto parse_case() -> CompileResult<ExprIdx>;
  auto parse_function() -> CompileResult<ExprIdx>;
  auto parse_name() -> CompileResult<ExprIdx>;
  auto parse_param() -> CompileResult<ExprIdx>;
  auto parse_symbol(auto&& on_error) -> CompileResult<ExprIdx>;

  const Source& source;
  Lexer         lexer;
  Token         token;
  Syntax        ast         = {};
  Vec<ExprIdx>  expr_buffer = {};
  Vec<StmtIdx>  stmt_buffer = {};
};

}  // namespace aloe::internal
