#pragma once

#include <bit>

#include "aloe_file.h"
#include "aloe_memory.h"
#include "aloe_utils.h"

namespace aloe::internal {

/*
 * R -> register
 * K -> constant
 *
 * --------------------------------------------------
 *   name        args      description
 * --------------------------------------------------
 *   MOV         A B       R[A] := R[B]
 *   LOADK       A Bx      R[A] := K[Bx]
 *   LOADNULL    A         R[A] := null
 *   LOADBOOL    A B       R[A] := Bool(B)
 *   LOADNATIVE  A Bx      R[A] := Natives[K[Bx]]
 *   GETUPVAL    A B       R[A] := Upvals[B]
 *   GETINDEX    A B       R[A] := R[A][R[B]]
 *   GETFIELD    A Bx      R[A] := R[A][K[Bx]]
 *   ADD         A B C     R[A] := R[B] + R[C]
 *   SUB         A B C     R[A] := R[B] - R[C]
 *   MUL         A B C     R[A] := R[B] * R[C]
 *   DIV         A B C     R[A] := R[B] / R[C]
 *   MOD         A B C     R[A] := R[B] % R[C]
 *   CONCAT      A B C     R[A] := R[B] ++ R[C]
 *   NEG         A B       R[A] := -R[B]
 *   NOT         A B       R[A] := not R[B]
 *   JMP         Bx        pc += Bx
 *   JIT         A Bx      if R[A].is_truthy()     then pc += Bx
 *   JIF         A Bx      if not R[A].is_truthy() then pc += Bx
 *   JNN         A Bx      if R[A] != null         then pc += Bx
 *   EQL         A B C     R[A] := R[B] == R[C]
 *   NEQ         A B C     R[A] := R[B] != R[C]
 *   LSS         A B C     R[A] := R[B] < R[C]
 *   LEQ         A B C     R[A] := R[B] <= R[C]
 *   CALL        A B       R[A] := R[A](R[A + 1], ..., R[A + B])
 *   TAILCALL    A B       return R[A](R[A + 1], ..., R[A + B])
 *   RETURN      A         return R[A]
 *   NEWPAIR     A B C     R[A] := Pair(R[B], R[C])
 *   NEWHASH     A B       R[A] := Hash(R[A]: R[A + 1], ..., R[A + 2B - 2]: R[A + 2B - 1])
 *   NEWVECTOR   A B       R[A] := Vector(R[A], ..., R[A + B - 1])
 *   NEWREFCELL  A B       R[A] := Refcell(R[B])
 *   SETREFCELL  A B       R[A].val := R[B]
 *   CLOSURE     A Bx      R[A] := Closure(Proto[Bx])
 *
 */

// clang-format off
#define OPCODE(X)                                     \
  X(Mov,        "MOV",        iABC,  "R{}, R{}")      \
  X(LoadK,      "LOADK",      iABx,  "R{}, K{}")      \
  X(LoadNull,   "LOADNULL",   iABC,  "R{}")           \
  X(LoadBool,   "LOADBOOL",   iABC,  "R{}, {}")       \
  X(LoadNative, "LOADNATIVE", iABx,  "R{}, K{}")      \
  X(GetUpval,   "GETUPVAL",   iABC,  "R{}, U{}")       \
  X(GetIndex,   "GETINDEX",   iABC,  "R{}, R{}")      \
  X(GetField,   "GETFIELD",   iABx,  "R{}, K{}")      \
  X(Add,        "ADD",        iABC,  "R{}, R{}, R{}") \
  X(Sub,        "SUB",        iABC,  "R{}, R{}, R{}") \
  X(Mul,        "MUL",        iABC,  "R{}, R{}, R{}") \
  X(Div,        "DIV",        iABC,  "R{}, R{}, R{}") \
  X(Mod,        "MOD",        iABC,  "R{}, R{}, R{}") \
  X(Concat,     "CONCAT",     iABC,  "R{}, R{}, R{}") \
  X(Neg,        "NEG",        iABC,  "R{}, R{}")      \
  X(Not,        "NOT",        iABC,  "R{}, R{}")      \
  X(Jmp,        "JMP",        iABx,  "{1}")           \
  X(Jit,        "JIT",        iABx,  "R{}, {}")       \
  X(Jif,        "JIF",        iABx,  "R{}, {}")       \
  X(Jnn,        "JNN",        iABx,  "R{}, {}")       \
  X(Eql,        "EQL",        iABC,  "R{}, R{}, R{}") \
  X(Neq,        "NEQ",        iABC,  "R{}, R{}, R{}") \
  X(Lss,        "LSS",        iABC,  "R{}, R{}, R{}") \
  X(Leq,        "LEQ",        iABC,  "R{}, R{}, R{}") \
  X(Call,       "CALL",       iABC,  "R{}, {}")       \
  X(TailCall,   "TAILCALL",   iABC,  "R{}, {}")       \
  X(Return,     "RETURN",     iABC,  "R{}")           \
  X(NewPair,    "NEWPAIR",    iABC,  "R{}, R{}, R{}") \
  X(NewHash,    "NEWHASH",    iABC,  "R{}, {}")       \
  X(NewVector,  "NEWVECTOR",  iABC,  "R{}, {}")       \
  X(NewRefcell, "NEWREFCELL", iABC,  "R{}, R{}")      \
  X(SetRefcell, "SETREFCELL", iABC,  "R{}, R{}")      \
  X(Closure,    "CLOSURE",    iABx,  "R{}, P{}")
// clang-format on

enum class OpMode : U8 { iABC, iABx };

struct iABC {
  U8 op;
  U8 a;
  U8 b;
  U8 c;
};

struct iABx {
  U8  op;
  U8  a;
  U16 bx;
};

static_assert(sizeof(iABC) == 4 and sizeof(iABx) == 4);
static_assert(std::endian::native == std::endian::little);

enum class OpCode : U8 {
#define TYPE(type, ...) type,
  OPCODE(TYPE)
#undef TYPE
};

template <OpMode Mode>
constexpr auto instr_from(U32 code) {
  if constexpr (Mode == OpMode::iABC) {
    return std::bit_cast<iABC>(code);
  }
  else {
    return std::bit_cast<iABx>(code);
  }
}

constexpr auto name_of_opcode(OpCode op) {
#define NAME(type, name, ...) \
  case OpCode::type:          \
    return name;
  switch (op) {
    OPCODE(NAME)
    default:
      std::unreachable();
  }
#undef NAME
}

constexpr auto mode_of_opcode(OpCode op) {
#define MODE(type, _, mode, ...) \
  case OpCode::type:             \
    return OpMode::mode;
  switch (op) {
    OPCODE(MODE)
    default:
      std::unreachable();
  }
#undef MODE
}

template <OpCode Op>
constexpr auto instr_from(U32 code) {
  return instr_from<mode_of_opcode(Op)>(code);
}

struct Upval {
  bool instack;
  U8   idx;
};

struct Crate;

struct Proto {
  auto deinit(Memory* mem) -> void;

  auto disassemble() const -> void;
  auto disassemble_instr(Usize ip) const -> void;

  Slice<char>  name;
  U8           arity;
  U8           peakreg;
  Slice<Upval> upvals;
  Slice<U32>   code;
  Slice<U32>   locs;

  const Crate* crate;
};

struct ProtoBuilder {
  [[nodiscard]] auto finalize(Memory* mem) const -> Proto;

  auto patch_jump(Usize jump_ip, Span span) -> CompileResult<Unit>;
  auto write_jump(OpCode op, U8 a, Span span) -> Usize;
  auto write_iabc(OpCode op, U8 a, U8 b, U8 c, Span span) -> Unit;
  auto write_iabx(OpCode op, U8 a, U16 bx, Span span) -> Unit;

  Str        name    = "<anonymous>";
  U8         arity   = 0;
  U8         peakreg = 0;
  Vec<Upval> upvals  = {};
  Vec<U32>   code    = {};
  Vec<U32>   locs    = {};
};

}  // namespace aloe::internal
