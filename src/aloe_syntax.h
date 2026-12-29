#pragma once

#include <array>

#include "aloe_file.h"
#include "aloe_utils.h"

namespace aloe::internal {

// clang-format off
#define INFIX_OP(X)          \
  X(Orelse, "orelse", Orelse) \
  X(Or,     "or",     Or)     \
  X(And,    "and", And)     \
  X(Eql,    "==",  Deq)     \
  X(Neq,    "!=",  Neq)     \
  X(Lss,    "<",   Lss)     \
  X(Gtr,    ">",   Gtr)     \
  X(Leq,    "<=",  Leq)     \
  X(Geq,    ">=",  Geq)     \
  X(Add,    "+",   Add)     \
  X(Sub,    "-",   Sub)     \
  X(Concat, "++",  Concat)  \
  X(Mul,    "*",   Mul)     \
  X(Div,    "/",   Div)     \
  X(Mod,    "%",   Mod)

#define PREFIX_OP(X) \
  X(Neg, "-", Sub)   \
  X(Not, "!", Not)
// clang-format on

enum class ExprIdx : U32 {
  None = std::numeric_limits<U32>::max(),
};

struct ExprExt {
  U32 pos;
  U32 len;
};

enum class StmtIdx : U32 {
  None = std::numeric_limits<U32>::max(),
};

struct StmtExt {
  U32 pos;
  U32 len;
};

enum class InfixOp : U8 {
#define DECLARE(op, ...) op,
  INFIX_OP(DECLARE)
#undef DECLARE
};

enum class PrefixOp : U8 {
#define DECLARE(op, ...) op,
  PREFIX_OP(DECLARE)
#undef DECLARE
};

struct Expr {
  struct Atom {
    U8 value;
  };

  struct Integer {
    std::array<U8, 8> value;
  };

  struct Double {
    std::array<U8, 8> value;
  };

  struct String {};
  struct Symbol {};
  struct Extern {};

  struct Refcell {
    ExprIdx expr;
  };

  struct Infix {
    InfixOp op;
    ExprIdx lhs;
    ExprIdx rhs;
  };

  struct Prefix {
    PrefixOp op;
    ExprIdx  expr;
  };

  struct Cond {
    ExprIdx cond;
    ExprIdx then_;
    ExprIdx else_;
  };

  struct Case {
    ExprIdx subject;
    ExprExt arms;
    ExprIdx fallback;
  };

  struct Sequence {
    StmtExt stmt_list;
  };

  struct Function {
    ExprExt params;
    ExprIdx body;
  };

  struct Call {
    ExprIdx func;
    ExprExt args;
  };

  struct Pair {
    ExprIdx fst;
    ExprIdx snd;
  };

  struct Vector {
    ExprExt elts;
  };

  struct Hash {
    ExprExt elts;
  };

  struct Index {
    ExprIdx target;
    ExprIdx index;
  };

  struct Field {
    ExprIdx target;
    ExprIdx name;
  };

  using Type = std::variant<
    Atom,
    Integer,
    Double,
    String,
    Symbol,
    Extern,
    Refcell,
    Infix,
    Prefix,
    Cond,
    Case,
    Sequence,
    Function,
    Call,
    Pair,
    Vector,
    Hash,
    Index,
    Field
  >;

  Type type;
  Span span;
};

struct Stmt {
  struct Expr {
    ExprIdx expr;
  };

  struct Define {
    ExprIdx name;
    ExprIdx expr;
  };

  struct DefineDestruct {
    ExprExt name_list;
    ExprIdx expr;
  };

  struct Assign {
    ExprIdx target;
    ExprIdx expr;
  };

  using Type = std::variant<Expr, Define, DefineDestruct, Assign>;

  Type type;
  Span span;
};

struct Syntax {
  StmtExt root = {};

  Vec<Stmt>    stmts;
  Vec<Expr>    exprs;
  Vec<StmtIdx> stmt_extra;
  Vec<ExprIdx> expr_extra;

  [[maybe_unused]] static auto render(const Syntax& pool, const Source& source) -> String;

  auto               push(Expr::Type type, Span span) -> ExprIdx;
  auto               push(Stmt::Type type, Span span) -> StmtIdx;
  auto               push(std::span<const ExprIdx> list) -> ExprExt;
  auto               push(std::span<const StmtIdx> list) -> StmtExt;
  [[nodiscard]] auto at(ExprIdx idx) -> Expr&;
  [[nodiscard]] auto at(StmtIdx idx) -> Stmt&;
  [[nodiscard]] auto at(ExprExt ext) -> std::span<ExprIdx>;
  [[nodiscard]] auto at(StmtExt ext) -> std::span<StmtIdx>;
  [[nodiscard]] auto at(ExprIdx idx) const -> const Expr&;
  [[nodiscard]] auto at(StmtIdx idx) const -> const Stmt&;
  [[nodiscard]] auto at(ExprExt ext) const -> std::span<const ExprIdx>;
  [[nodiscard]] auto at(StmtExt ext) const -> std::span<const StmtIdx>;
};

}  // namespace aloe::internal
