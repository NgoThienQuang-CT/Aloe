#include <algorithm>
#include <bit>
#include <format>
#include <optional>
#include <ranges>

#include "aloe_codegen.h"

namespace aloe::internal {

namespace {

auto unescape_string(Str raw) -> String {
  String out;
  out.reserve(raw.size());
  Usize index = 0;

  auto lookahead = [&](Usize n = 0) {
    return index + n >= raw.size() ? '\0' : raw[index + n];
  };

  for (;;) {
    switch (lookahead()) {
      case '\0':
        if (index >= raw.size()) {
          return out;
        }
        out.push_back('\0');
        index++;
        break;
      case '\\':
        index++;
        switch (lookahead()) {
          case 'n':
            out.push_back('\n');
            index++;
            break;
          case 'r':
            out.push_back('\r');
            index++;
            break;
          case 't':
            out.push_back('\t');
            index++;
            break;
          case '"':
            out.push_back('"');
            index++;
            break;
          case '\\':
            out.push_back('\\');
            index++;
            break;
          case '\n':
            index++;
            break;
          case '\r':
            if (lookahead(1) == '\n') {
              index++;
            }
            index++;
            break;
          default:
            std::unreachable();
        }
        break;
      default:
        out.push_back(lookahead());
        index++;
        break;
    }
  }
}

}  // namespace

template <typename F>
auto FnScope::with_temps(F&& f) -> std::invoke_result_t<F> {
  auto nextreg_saved = nextreg;
  auto result        = f();
  nextreg            = nextreg_saved;
  return result;
}

template <typename F>
auto FnScope::into_block(F&& f) -> std::invoke_result_t<F> {
  auto nextreg_saved = nextreg;
  auto localsz_saved = locals.size();
  auto result        = f();
  nextreg            = nextreg_saved;
  locals.resize(localsz_saved);
  return result;
}

auto FnScope::reg_alloc(Span span) -> CompileResult<U8> {
  if (nextreg >= std::numeric_limits<U8>::max()) [[unlikely]] {
    return CompileErr({ "register overflow", span });
  }

  auto currreg  = nextreg++;
  proto.peakreg = std::max(proto.peakreg, nextreg);
  return currreg;
}

auto FnScope::extend_symbol(Str name, U8 reg) -> void {
  if (name == "_") {
    return;
  }
  locals.emplace_back(name, reg);
}

auto FnScope::extend_upval(Str name, Upval upval, Span span) -> CompileResult<U8> {
  if (auto it = std::ranges::find(upvals, name); it != upvals.end()) {
    return static_cast<U8>(std::distance(upvals.begin(), it));
  }

  if (upvals.size() >= std::numeric_limits<U8>::max()) [[unlikely]] {
    return CompileErr({ "upvalue overflow", span });
  }

  auto idx = static_cast<U8>(upvals.size());
  upvals.push_back(name);
  proto.upvals.push_back(upval);
  return idx;
}

auto FnScope::lookup_upval(Str name, Span span) -> CompileResult<U8> {
  if (!outer) [[unlikely]] {
    return CompileErr({ std::format("variable '{}' is not defined", name), span });
  }

  auto outer_locals = std::views::reverse(outer->locals);  //> find start from the recent added symbols
  if (auto it = std::ranges::find(outer_locals, name, &Local::name); it != outer_locals.end()) {
    return extend_upval(name, { .instack = true, .idx = it->reg }, span);
  }

  return extend_upval(name, { .instack = false, .idx = unwrap(outer->lookup_upval(name, span)) }, span);
}

auto FnScope::lookup_symbol(Str name, Span span) -> CompileResult<Upval> {
  auto inner_locals = std::views::reverse(locals);
  if (auto it = std::ranges::find(inner_locals, name, &Local::name); it != inner_locals.end()) {
    return Upval{ .instack = true, .idx = it->reg };
  }

  return Upval{ .instack = false, .idx = unwrap(lookup_upval(name, span)) };
}

CodeGenerator::CodeGenerator(const Syntax& pool, const Source& source) : pool(pool), source(source) {}

auto CodeGenerator::text(ExprIdx idx) const -> Str {
  return source[pool.at(idx).span];
}

auto CodeGenerator::generate_expr(FnScope& scope, ExprIdx expr, U8 dest, bool tail) -> CompileResult<Unit> {
  auto [type, span] = pool.at(expr);
  return std::visit(
    Overload{
      [&](const Expr::Atom& e) -> CompileResult<Unit> {
        switch (e.value) {
          case 0:
          case 1:
            return scope.proto.write_iabc(OpCode::LoadBool, dest, e.value, 0x00, span);
          default:
            return scope.proto.write_iabc(OpCode::LoadNull, dest, 0x00, 0x00, span);
        }
      },
      [&](const Expr::Integer& e) -> CompileResult<Unit> {
        auto kidx = unwrap(crate.push_const(std::bit_cast<I64>(e.value), span));
        return scope.proto.write_iabx(OpCode::LoadK, dest, kidx, span);
      },
      [&](const Expr::Double& e) -> CompileResult<Unit> {
        auto kidx = unwrap(crate.push_const(std::bit_cast<F64>(e.value), span));
        return scope.proto.write_iabx(OpCode::LoadK, dest, kidx, span);
      },
      [&](const Expr::String&) -> CompileResult<Unit> {
        auto kidx = unwrap(crate.push_const(unescape_string(text(expr)), span));
        return scope.proto.write_iabx(OpCode::LoadK, dest, kidx, span);
      },
      [&](const Expr::Symbol&) -> CompileResult<Unit> {
        auto var = unwrap(scope.lookup_symbol(text(expr), span));
        if (var.instack and var.idx == dest) {
          return Unit{};
        }

        if (var.instack) {
          return scope.proto.write_iabc(OpCode::Mov, dest, var.idx, 0x00, span);
        }

        return scope.proto.write_iabc(OpCode::GetUpval, dest, var.idx, 0x00, span);
      },
      [&](const Expr::Extern&) -> CompileResult<Unit> {
        auto kidx = unwrap(crate.push_const(String{ text(expr) }, span));
        return scope.proto.write_iabx(OpCode::LoadNative, dest, kidx, span);
      },
      [&](const Expr::Refcell& e) -> CompileResult<Unit> {
        unwrap(generate_expr(scope, e.expr, dest));
        return scope.proto.write_iabc(OpCode::NewRefcell, dest, dest, 0x00, span);
      },
      [&](const Expr::Infix& e) -> CompileResult<Unit> {
        auto regular = [&](OpCode op, bool swap = false) -> CompileResult<Unit> {
          return scope.with_temps([&] -> CompileResult<Unit> {
            unwrap(generate_expr(scope, e.lhs, dest));
            auto regr = unwrap(scope.reg_alloc(span));
            unwrap(generate_expr(scope, e.rhs, regr));
            auto [b, c] = swap ? std::pair{ regr, dest } : std::pair{ dest, regr };
            return scope.proto.write_iabc(op, dest, b, c, span);
          });
        };

        //> short circuit evaluation
        auto minimal = [&](OpCode op) -> CompileResult<Unit> {
          unwrap(generate_expr(scope, e.lhs, dest));
          auto jump = scope.proto.write_jump(op, dest, span);
          unwrap(generate_expr(scope, e.rhs, dest, tail));
          return scope.proto.patch_jump(jump, span);
        };

        switch (e.op) {
          case InfixOp::Orelse:
            return minimal(OpCode::Jnn);
          case InfixOp::Or:
            return minimal(OpCode::Jit);
          case InfixOp::And:
            return minimal(OpCode::Jif);
          case InfixOp::Eql:
            return regular(OpCode::Eql);
          case InfixOp::Neq:
            return regular(OpCode::Neq);
          case InfixOp::Lss:
            return regular(OpCode::Lss);
          case InfixOp::Gtr:
            return regular(OpCode::Lss, true);
          case InfixOp::Leq:
            return regular(OpCode::Leq);
          case InfixOp::Geq:
            return regular(OpCode::Leq, true);
          case InfixOp::Add:
            return regular(OpCode::Add);
          case InfixOp::Sub:
            return regular(OpCode::Sub);
          case InfixOp::Concat:
            return regular(OpCode::Concat);
          case InfixOp::Mul:
            return regular(OpCode::Mul);
          case InfixOp::Div:
            return regular(OpCode::Div);
          case InfixOp::Mod:
            return regular(OpCode::Mod);
        }
      },
      [&](const Expr::Prefix& e) -> CompileResult<Unit> {
        auto aux = [&](OpCode op) -> CompileResult<Unit> {
          unwrap(generate_expr(scope, e.expr, dest));
          return scope.proto.write_iabc(op, dest, dest, 0x00, span);
        };

        switch (e.op) {
          case PrefixOp::Neg:
            return aux(OpCode::Neg);
          case PrefixOp::Not:
            return aux(OpCode::Not);
        }
      },
      [&](const Expr::Cond& e) -> CompileResult<Unit> {
        unwrap(generate_expr(scope, e.cond, dest));

        auto alt_jump = scope.proto.write_jump(OpCode::Jif, dest, span);
        unwrap(scope.into_block([&] { return generate_expr(scope, e.then_, dest, tail); }));

        auto end_jump = scope.proto.write_jump(OpCode::Jmp, 0x00, span);
        unwrap(scope.proto.patch_jump(alt_jump, span));

        //> no else, false condition lead to null, no panic
        switch (e.else_) {
          case ExprIdx::None:
            scope.proto.write_iabc(OpCode::LoadNull, dest, 0x00, 0x00, span);
            break;
          default:
            unwrap(scope.into_block([&] { return generate_expr(scope, e.else_, dest, tail); }));
            break;
        }

        return scope.proto.patch_jump(end_jump, span);
      },
      [&](const Expr::Case& e) -> CompileResult<Unit> {
        auto       arms = pool.at(e.arms);
        Vec<Usize> jump_list;

        auto generate_arms = [&](std::optional<U8> subj = std::nullopt) -> CompileResult<Unit> {
          for (auto arm : arms | std::views::chunk(2)) {
            auto lhs  = arm[0];
            auto rhs  = arm[1];
            U8   test = dest;

            if (subj) {
              unwrap(scope.with_temps([&] -> CompileResult<Unit> {
                auto regv = unwrap(scope.reg_alloc(pool.at(lhs).span));
                unwrap(generate_expr(scope, lhs, regv));
                test = regv;
                return scope.proto.write_iabc(OpCode::Eql, regv, *subj, regv, pool.at(lhs).span);
              }));
            }
            else {
              unwrap(generate_expr(scope, lhs, dest));
            }

            auto next_jump = scope.proto.write_jump(OpCode::Jif, test, pool.at(lhs).span);
            unwrap(generate_expr(scope, rhs, dest, tail));
            jump_list.push_back(scope.proto.write_jump(OpCode::Jmp, 0x00, pool.at(rhs).span));
            unwrap(scope.proto.patch_jump(next_jump, pool.at(lhs).span));
          }

          switch (e.fallback) {
            case ExprIdx::None:
              scope.proto.write_iabc(OpCode::LoadNull, dest, 0x00, 0x00, span);
              break;
            default:
              unwrap(generate_expr(scope, e.fallback, dest, tail));
              break;
          }

          for (auto jump : jump_list) {
            unwrap(scope.proto.patch_jump(jump, span));
          }
          return Unit{};
        };

        switch (e.subject) {
          case ExprIdx::None:
            return generate_arms();
          default:
            return scope.with_temps([&] -> CompileResult<Unit> {
              auto subj = unwrap(scope.reg_alloc(pool.at(e.subject).span));
              unwrap(generate_expr(scope, e.subject, subj));
              return generate_arms(subj);
            });
        }
      },
      [&](const Expr::Pair& e) -> CompileResult<Unit> {
        return scope.with_temps([&] -> CompileResult<Unit> {
          unwrap(generate_expr(scope, e.fst, dest));
          auto regr = unwrap(scope.reg_alloc(span));
          unwrap(generate_expr(scope, e.snd, regr));
          return scope.proto.write_iabc(OpCode::NewPair, dest, dest, regr, span);
        });
      },
      [&](const Expr::Vector& e) -> CompileResult<Unit> {
        auto elts = pool.at(e.elts);
        if (elts.size() > std::numeric_limits<U8>::max()) [[unlikely]] {
          return CompileErr({ "too many vector elements", span });
        }

        if (elts.empty()) {
          return scope.proto.write_iabc(OpCode::NewVector, dest, 0x00, 0x00, span);
        }

        return scope.with_temps([&] -> CompileResult<Unit> {
          auto at = [&](U8 base) -> CompileResult<Unit> {
            unwrap(generate_expr(scope, elts[0], base));
            for (auto elt : elts.subspan(1)) {
              auto reg = unwrap(scope.reg_alloc(pool.at(elt).span));
              unwrap(generate_expr(scope, elt, reg));
            }
            return scope.proto.write_iabc(OpCode::NewVector, base, static_cast<U8>(elts.size()), 0x00, span);
          };

          if (dest == scope.nextreg - 1) {
            return at(dest);
          }

          auto base = unwrap(scope.reg_alloc(span));
          unwrap(at(base));
          return scope.proto.write_iabc(OpCode::Mov, dest, base, 0x00, span);
        });
      },
      [&](const Expr::Hash& e) -> CompileResult<Unit> {
        auto elts = pool.at(e.elts);
        if (elts.size() > std::numeric_limits<U8>::max()) [[unlikely]] {
          return CompileErr({ "too many hash entries", span });
        }

        if (elts.empty()) {
          return scope.proto.write_iabc(OpCode::NewHash, dest, 0x00, 0x00, span);
        }

        return scope.with_temps([&] -> CompileResult<Unit> {
          auto at = [&](U8 base) -> CompileResult<Unit> {
            unwrap(generate_expr(scope, elts[0], base));
            for (auto elt : elts.subspan(1)) {
              auto reg = unwrap(scope.reg_alloc(pool.at(elt).span));
              unwrap(generate_expr(scope, elt, reg));
            }
            return scope.proto.write_iabc(OpCode::NewHash, base, static_cast<U8>(elts.size() / 2), 0x00, span);
          };

          if (dest == scope.nextreg - 1) {
            return at(dest);
          }

          auto base = unwrap(scope.reg_alloc(span));
          unwrap(at(base));
          return scope.proto.write_iabc(OpCode::Mov, dest, base, 0x00, span);
        });
      },
      [&](const Expr::Index& e) -> CompileResult<Unit> {
        return scope.with_temps([&] -> CompileResult<Unit> {
          unwrap(generate_expr(scope, e.target, dest));
          auto regr = unwrap(scope.reg_alloc(pool.at(e.index).span));
          unwrap(generate_expr(scope, e.index, regr));
          return scope.proto.write_iabc(OpCode::GetIndex, dest, regr, 0x00, span);
        });
      },
      [&](const Expr::Field& e) -> CompileResult<Unit> {
        auto kidx = unwrap(crate.push_const(String{ text(e.name) }, pool.at(e.name).span));
        return scope.with_temps([&] -> CompileResult<Unit> {
          unwrap(generate_expr(scope, e.target, dest));
          return scope.proto.write_iabx(OpCode::GetField, dest, kidx, span);
        });
      },
      [&](const Expr::Sequence& e) -> CompileResult<Unit> {
        return scope.into_block([&] { return generate_stmt_list(scope, e.stmt_list, dest, span, tail); });
      },
      [&](const Expr::Function& e) -> CompileResult<Unit> {  //>
        return generate_func(scope, e, dest, span);
      },
      [&](const Expr::Call& e) -> CompileResult<Unit> {
        auto args = pool.at(e.args);
        if (args.size() > std::numeric_limits<U8>::max()) [[unlikely]] {
          return CompileErr({ "too many arguments", span });
        }

        return scope.with_temps([&] -> CompileResult<Unit> {
          auto op = tail ? OpCode::TailCall : OpCode::Call;
          auto at = [&](U8 base) -> CompileResult<Unit> {
            unwrap(generate_expr(scope, e.func, base));
            for (const auto& arg : args) {
              auto reg = unwrap(scope.reg_alloc(pool.at(arg).span));
              unwrap(generate_expr(scope, arg, reg));
            }
            return scope.proto.write_iabc(op, base, args.size(), 0x00, span);
          };

          //> return dest is func/callee -> reuse, no alloc new reg
          if (dest == scope.nextreg - 1) {
            return at(dest);
          }

          auto base = unwrap(scope.reg_alloc(span));
          unwrap(at(base));
          return tail  //>
            ? Unit{}
            : scope.proto.write_iabc(OpCode::Mov, dest, base, 0x00, span);
        });
      },
    },
    type
  );
}

auto CodeGenerator::generate_func(FnScope& scope, const Expr::Function& func, U8 dest, Span span) -> CompileResult<Unit> {
  return generate_func(scope, func, "<anonymous>", dest, span);
}

auto CodeGenerator::generate_func(FnScope& scope, const Expr::Function& func, Str name, U8 dest, Span span) -> CompileResult<Unit> {
  auto params = pool.at(func.params);
  if (params.size() > std::numeric_limits<U8>::max()) [[unlikely]] {
    return CompileErr({ "too many parameters", span });
  }

  auto    arity = static_cast<U8>(params.size());
  FnScope inner{
    .outer   = &scope,
    .proto   = { .name = name, .arity = arity, .peakreg = arity },
    .nextreg = arity,
  };

  for (auto [idx, param] : std::views::enumerate(params)) {
    auto param_name = text(param);
    if (param_name == "_") {
      continue;
    }
    if (std::ranges::contains(inner.locals, param_name, &FnScope::Local::name)) [[unlikely]] {
      return CompileErr({ std::format("duplicate parameter '{}'", param_name), pool.at(param).span });
    }

    inner.extend_symbol(param_name, static_cast<U8>(idx));
  }

  auto func_dest = unwrap(inner.reg_alloc(span));
  unwrap(generate_expr(inner, func.body, func_dest, true));
  inner.proto.write_iabc(OpCode::Return, func_dest, 0x00, 0x00, span);
  auto pidx = unwrap(crate.push_proto(std::move(inner.proto), span));
  if (inner.upvals.empty()) {
    //> function without captures can be push directly to constants (always the same when init to call)
    auto kidx = unwrap(crate.push_const(CrateBuilder::Function{ .pidx = pidx }, span));
    return scope.proto.write_iabx(OpCode::LoadK, dest, kidx, span);
  }

  return scope.proto.write_iabx(OpCode::Closure, dest, pidx, span);
}

auto CodeGenerator::generate_stmt(FnScope& scope, StmtIdx stmt, U8 dest, bool tail) -> CompileResult<Unit> {
  const auto& [type, span] = pool.at(stmt);
  return std::visit(
    Overload{
      [&](const Stmt::Expr& s) -> CompileResult<Unit> {  //>
        return generate_expr(scope, s.expr, dest, tail);
      },
      [&](const Stmt::Define& s) -> CompileResult<Unit> {
        auto name = text(s.name);
        auto regv = unwrap(scope.reg_alloc(span));

        const auto& [expr_type, expr_span] = pool.at(s.expr);
        return std::visit(
          Overload{
            [&](const Expr::Function& func) -> CompileResult<Unit> {
              //> add name first, so function can be self recursion
              //> (function evaluation is not happen until call so it can call itself without being fully initialized)
              scope.extend_symbol(name, regv);
              return scope.with_temps([&] { return generate_func(scope, func, name, regv, expr_span); });
            },
            [&](const auto&) -> CompileResult<Unit> {
              //> in the constrast, you cannot define x = x + 1, with x using itself
              //> so in this case it will call the previous x to calculate the result then bind to the new x
              unwrap(scope.with_temps([&] { return generate_expr(scope, s.expr, regv); }));
              scope.extend_symbol(name, regv);
              return Unit{};
            },
          },
          expr_type
        );
      },
      [&](const Stmt::DefineDestruct& s) -> CompileResult<Unit> {
        auto name_list = pool.at(s.name_list);
        if (name_list.size() > std::numeric_limits<U8>::max()) [[unlikely]] {
          return CompileErr({ "too many variables", span });
        }
        auto kfst = unwrap(crate.push_const(String{ "fst" }, span));
        auto ksnd = unwrap(crate.push_const(String{ "snd" }, span));
        auto temp = unwrap(scope.reg_alloc(span));
        unwrap(scope.with_temps([&] { return generate_expr(scope, s.expr, temp); }));

        for (Usize i = 0; i < name_list.size() - 1; i++) {
          auto name = text(name_list[i]);
          auto regn = unwrap(scope.reg_alloc(span));

          scope.proto.write_iabc(OpCode::Mov, regn, temp, 0x00, span);
          scope.proto.write_iabx(OpCode::GetField, regn, kfst, span);
          if (i != name_list.size() - 2) {
            scope.proto.write_iabx(OpCode::GetField, temp, ksnd, span);
          }
          scope.extend_symbol(name, regn);
        }
        scope.proto.write_iabx(OpCode::GetField, temp, ksnd, span);
        scope.extend_symbol(text(name_list.back()), temp);

        return Unit{};
      },
      [&](const Stmt::Assign& s) -> CompileResult<Unit> {
        return scope.with_temps([&] -> CompileResult<Unit> {
          auto target = unwrap(scope.reg_alloc(pool.at(s.target).span));
          unwrap(generate_expr(scope, s.target, target));
          auto val = unwrap(scope.reg_alloc(pool.at(s.expr).span));
          unwrap(generate_expr(scope, s.expr, val));
          return scope.proto.write_iabc(OpCode::SetRefcell, target, val, 0x00, span);
        });
      },
    },
    type
  );
}

auto CodeGenerator::generate_stmt_list(FnScope& scope, StmtExt stmt_list, U8 dest, Span span, bool tail) -> CompileResult<Unit> {
  auto list = pool.at(stmt_list);
  if (list.empty()) {
    return scope.proto.write_iabc(OpCode::LoadNull, dest, 0x00, 0x00, span);
  }

  for (auto stmt : list.first(list.size() - 1)) {
    unwrap(generate_stmt(scope, stmt, dest));
  }

  auto last = list.back();
  unwrap(generate_stmt(scope, last, dest, tail));
  auto [type, last_span] = pool.at(last);
  return std::visit(
    Overload{
      [&](const Stmt::Expr&) -> CompileResult<Unit> {  //>
        return Unit{};
      },
      [&](const auto&) -> CompileResult<Unit> {  //>
        return scope.proto.write_iabc(OpCode::LoadNull, dest, 0x00, 0x00, last_span);
      },
    },
    type
  );
}

auto CodeGenerator::generate() -> CompileResult<CrateBuilder> {
  //> save for main scope
  crate.protos.emplace_back();
  FnScope scope{
    .proto = { .name = "<script>" },
  };

  auto stmts = pool.at(pool.root);
  auto span  = stmts.empty()  //>
    ? Span{}
    : Span::join(pool.at(stmts.front()).span, pool.at(stmts.back()).span);

  auto dest = unwrap(scope.reg_alloc(span));
  unwrap(generate_stmt_list(scope, pool.root, dest, span, true));
  scope.proto.write_iabc(OpCode::Return, dest, 0x00, 0x00, span);

  crate.protos[0] = std::move(scope.proto);
  return std::move(crate);
}

}  // namespace aloe::internal
