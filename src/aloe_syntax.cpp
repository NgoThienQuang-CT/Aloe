#include <bit>
#include <format>
#include <iterator>
#include <ranges>

#include "aloe_syntax.h"

namespace aloe::internal {

namespace {

[[maybe_unused]] auto string_of_op(InfixOp op) -> Str {
  switch (op) {
#define TOSTRING(op, str, ...) \
  case InfixOp::op:            \
    return str;
    INFIX_OP(TOSTRING)
#undef TOSTRING
  }
}

[[maybe_unused]] auto string_of_op(PrefixOp op) -> Str {
  switch (op) {
#define TOSTRING(op, str, ...) \
  case PrefixOp::op:           \
    return str;
    PREFIX_OP(TOSTRING)
#undef TOSTRING
  }
}

}  // namespace

auto Syntax::push(Expr::Type type, Span span) -> ExprIdx {
  auto idx = static_cast<ExprIdx>(exprs.size());
  exprs.emplace_back(type, span);
  return idx;
}

auto Syntax::push(Stmt::Type type, Span span) -> StmtIdx {
  auto idx = static_cast<StmtIdx>(stmts.size());
  stmts.emplace_back(type, span);
  return idx;
}

auto Syntax::push(std::span<const ExprIdx> list) -> ExprExt {
  auto ext = ExprExt{
    .pos = static_cast<U32>(expr_extra.size()),
    .len = static_cast<U32>(list.size()),
  };
  expr_extra.append_range(list);
  return ext;
}

auto Syntax::push(std::span<const StmtIdx> list) -> StmtExt {
  auto ext = StmtExt{
    .pos = static_cast<U32>(stmt_extra.size()),
    .len = static_cast<U32>(list.size()),
  };
  stmt_extra.append_range(list);
  return ext;
}

auto Syntax::at(ExprIdx idx) -> Expr& {
  return exprs[std::to_underlying(idx)];
}

auto Syntax::at(StmtIdx idx) -> Stmt& {
  return stmts[std::to_underlying(idx)];
}

auto Syntax::at(ExprExt ext) -> std::span<ExprIdx> {
  return { expr_extra.data() + ext.pos, ext.len };
}

auto Syntax::at(StmtExt ext) -> std::span<StmtIdx> {
  return { stmt_extra.data() + ext.pos, ext.len };
}

auto Syntax::at(ExprIdx idx) const -> const Expr& {
  return exprs[std::to_underlying(idx)];
}

auto Syntax::at(StmtIdx idx) const -> const Stmt& {
  return stmts[std::to_underlying(idx)];
}

auto Syntax::at(ExprExt ext) const -> std::span<const ExprIdx> {
  return { expr_extra.data() + ext.pos, ext.len };
}

auto Syntax::at(StmtExt ext) const -> std::span<const StmtIdx> {
  return { stmt_extra.data() + ext.pos, ext.len };
}

auto Syntax::render(const Syntax& pool, const Source& source) -> String {
  String out;
  out.reserve(source.text().size());
  Usize depth = 0;

  auto newline = [&] {
    out += '\n';
    out.append(depth * 2, ' ');
  };

  auto into_indent = [&](auto&& fn) {
    depth++;
    fn();
    depth--;
  };

  auto is_seq = [&](ExprIdx idx) {
    return std::holds_alternative<Expr::Sequence>(pool.at(idx).type);
  };

  auto render_stmt = [&](auto&& stmt_fn, auto&& expr_fn, StmtIdx idx) -> void {
    auto expr = [&](ExprIdx e) {
      expr_fn(stmt_fn, expr_fn, e);
    };

    const auto& [type, _] = pool.at(idx);
    std::visit(
      Overload{
        [&](const Stmt::Expr& s) {
          out += "(expr ";
          expr(s.expr);
          out += ')';
        },
        [&](const Stmt::Define& s) {
          out += "(define ";
          expr(s.name);
          out += ' ';
          expr(s.expr);
          out += ')';
        },
        [&](const Stmt::DefineDestruct& s) {
          out += "(define (";
          for (auto i = 0; const auto& name : pool.at(s.name_list)) {
            if (i++ != 0) {
              out += ' ';
            }
            expr(name);
          }
          out += ") ";
          expr(s.expr);
          out += ')';
        },
        [&](const Stmt::Assign& s) {
          out += "(assign ";
          expr(s.target);
          out += ' ';
          expr(s.expr);
          out += ')';
        },
      },
      type
    );
  };

  auto render_expr = [&](auto&& stmt_fn, auto&& expr_fn, ExprIdx idx) -> void {
    auto stmt = [&](StmtIdx s) {
      stmt_fn(stmt_fn, expr_fn, s);
    };
    auto expr = [&](ExprIdx e) {
      expr_fn(stmt_fn, expr_fn, e);
    };

    const auto& [type, span] = pool.at(idx);
    std::visit(
      Overload{
        [&](const Expr::Atom&) {
          //>
          out += source[span];
        },
        [&](const Expr::Symbol&) {
          //>
          out += source[span];
        },
        [&](const Expr::Extern&) {
          out += "(extern ";
          out += source[span];
          out += ')';
        },
        [&](const Expr::Refcell& e) {
          out += "(refcell ";
          expr(e.expr);
          out += ')';
        },
        [&](const Expr::String&) {
          out += '"';
          out += source[span];
          out += '"';
        },
        [&](const Expr::Integer& e) {
          //>
          std::format_to(std::back_inserter(out), "{}", std::bit_cast<I64>(e.value));
        },
        [&](const Expr::Double& e) {
          //>
          std::format_to(std::back_inserter(out), "{}", std::bit_cast<F64>(e.value));
        },
        [&](const Expr::Prefix& e) {
          out += '(';
          out += string_of_op(e.op);
          out += ' ';
          expr(e.expr);
          out += ')';
        },
        [&](const Expr::Infix& e) {
          out += '(';
          out += string_of_op(e.op);
          out += ' ';
          expr(e.lhs);
          out += ' ';
          expr(e.rhs);
          out += ')';
        },
        [&](const Expr::Cond& e) {
          out += "(if ";
          expr(e.cond);
          if (!is_seq(e.then_) and e.else_ == ExprIdx::None) {
            out += ' ';
            expr(e.then_);
            out += ')';
            return;
          }
          into_indent([&] {
            newline();
            expr(e.then_);
            if (e.else_ != ExprIdx::None) {
              newline();
              expr(e.else_);
            }
          });
          out += ')';
        },
        [&](const Expr::Case& e) {
          out += "(case";
          if (e.subject != ExprIdx::None) {
            out += ' ';
            expr(e.subject);
          }
          into_indent([&] {
            for (auto arm : pool.at(e.arms) | std::views::chunk(2)) {
              newline();
              out += "(when ";
              expr(arm[0]);
              out += ' ';
              expr(arm[1]);
              out += ')';
            }
            if (e.fallback != ExprIdx::None) {
              newline();
              out += "(else ";
              expr(e.fallback);
              out += ')';
            }
          });
          out += ')';
        },
        [&](const Expr::Pair& e) {
          out += "(pair ";
          expr(e.fst);
          out += ' ';
          expr(e.snd);
          out += ')';
        },
        [&](const Expr::Vector& e) {
          out += "(vector";
          for (auto elt : pool.at(e.elts)) {
            out += ' ';
            expr(elt);
          }
          out += ')';
        },
        [&](const Expr::Hash& e) {
          auto elts = pool.at(e.elts);
          out += "(hash";
          if (elts.size() <= 2) {
            for (auto pair : elts | std::views::chunk(2)) {
              out += " (";
              expr(pair[0]);
              out += ' ';
              expr(pair[1]);
              out += ')';
            }
            out += ')';
            return;
          }
          into_indent([&] {
            for (auto pair : elts | std::views::chunk(2)) {
              newline();
              out += '(';
              expr(pair[0]);
              out += ' ';
              expr(pair[1]);
              out += ')';
            }
          });
          out += ')';
        },
        [&](const Expr::Index& e) {
          out += "(index ";
          expr(e.target);
          out += ' ';
          expr(e.index);
          out += ')';
        },
        [&](const Expr::Field& e) {
          out += "(field ";
          expr(e.target);
          out += ' ';
          expr(e.name);
          out += ')';
        },
        [&](const Expr::Sequence& e) {
          auto stmts = pool.at(e.stmt_list);
          out += "(seq";
          if (stmts.size() <= 1) {
            for (auto s : stmts) {
              out += ' ';
              stmt(s);
            }
            out += ')';
            return;
          }
          into_indent([&] {
            for (auto s : stmts) {
              newline();
              stmt(s);
            }
          });
          out += ')';
        },
        [&](const Expr::Function& e) {
          out += "(func (";
          for (auto i = 0; auto param : pool.at(e.params)) {
            if (i++ != 0) {
              out += ' ';
            }
            expr(param);
          }
          out += ')';
          if (!is_seq(e.body) or pool.at(std::get<Expr::Sequence>(pool.at(e.body).type).stmt_list).size() <= 1) {
            out += ' ';
            expr(e.body);
            out += ')';
            return;
          }
          into_indent([&] {
            newline();
            expr(e.body);
          });
          out += ')';
        },
        [&](const Expr::Call& e) {
          out += '(';
          expr(e.func);
          for (auto arg : pool.at(e.args)) {
            out += ' ';
            expr(arg);
          }
          out += ')';
        },
      },
      type
    );
  };

  for (auto i = 0; auto idx : pool.at(pool.root)) {
    if (i++ != 0) {
      out += '\n';
    }
    render_stmt(render_stmt, render_expr, idx);
  }

  return out;
}

}  // namespace aloe::internal
