#pragma once

#include "aloe_crate.h"
#include "aloe_file.h"
#include "aloe_opcode.h"
#include "aloe_syntax.h"
#include "aloe_utils.h"

namespace aloe::internal {

struct FnScope {
  struct Local {
    Str name;
    U8  reg;
  };

  FnScope*     outer   = nullptr;
  ProtoBuilder proto   = {};
  U8           nextreg = {};
  Vec<Local>   locals  = {};
  Vec<Str>     upvals  = {};

  template <typename F>
  auto with_temps(F&& f) -> std::invoke_result_t<F>;
  template <typename F>
  auto into_block(F&& f) -> std::invoke_result_t<F>;
  auto reg_alloc(Span span) -> CompileResult<U8>;
  auto extend_symbol(Str name, U8 reg) -> void;
  auto extend_upval(Str name, Upval upval, Span span) -> CompileResult<U8>;
  auto lookup_upval(Str name, Span span) -> CompileResult<U8>;
  auto lookup_symbol(Str name, Span span) -> CompileResult<Upval>;
};

class CodeGenerator {
 public:
  CodeGenerator(const Syntax& ast, const Source& source);

  auto generate() -> CompileResult<CrateBuilder>;

 private:
  [[nodiscard]] auto text(ExprIdx idx) const -> Str;

  auto generate_expr(FnScope& scope, ExprIdx expr, U8 dest, bool tail = false) -> CompileResult<Unit>;
  auto generate_func(FnScope& scope, const Expr::Function& func, U8 dest, Span span) -> CompileResult<Unit>;
  auto generate_func(FnScope& scope, const Expr::Function& func, Str name, U8 dest, Span span) -> CompileResult<Unit>;
  auto generate_stmt(FnScope& scope, StmtIdx stmt, U8 dest, bool tail = false) -> CompileResult<Unit>;
  auto generate_stmt_list(FnScope& scope, StmtExt stmt_list, U8 dest, Span span, bool tail = false) -> CompileResult<Unit>;

  const Syntax& pool;
  const Source& source;
  CrateBuilder  crate = {};
};

}  // namespace aloe::internal
