#include <algorithm>
#include <format>
#include <iterator>
#include <print>

#include "aloe_crate.h"

namespace aloe::internal {

auto Proto::disassemble() const -> void {
  std::println("=== proto \"{}\" [arity:{} regs:{} upvals:{}]", name, arity, peakreg, upvals.len);
  for (Usize ip = 0; ip < code.len; ip++) {
    disassemble_instr(ip);
  }
}

auto Proto::disassemble_instr(Usize ip) const -> void {
  static constexpr struct {
    const char* name;
    OpMode      mode;
    const char* text;
  } formats[]{
#define FMT(_, name, mode, text) { name, OpMode::mode, text },
    OPCODE(FMT)
#undef FMT
  };

  std::print("  {:04d}  ", ip);
  if (ip < locs.len) {
    auto [lno, cno] = crate->source.position(locs[ip]);
    std::print("[{:4}:{:3}]  ", lno, cno);
  }
  else {
    std::print("{0:5}|{0:4}  ", " ");
  }

  U32 instr  = code[ip];
  U8  opcode = instr & 0xFF;
  if (opcode >= std::size(formats)) {
    std::println("UNKNOWN ({})", opcode);
    return;
  }

  auto [name, mode, text] = formats[opcode];
  auto string_of_operands = [&]() -> String {
    switch (mode) {
      case OpMode::iABC: {
        auto i = instr_from<OpMode::iABC>(instr);
        return std::vformat(text, std::make_format_args(i.a, i.b, i.c));
      }
      case OpMode::iABx: {
        auto i = instr_from<OpMode::iABx>(instr);
        return std::vformat(text, std::make_format_args(i.a, i.bx));
      }
    }
  };

  std::println("{:<9} {}", name, string_of_operands());
}

auto Crate::deinit(Memory* mem) -> void {
  mem->release(constants);
  mem->release(protos);
}

auto Cargo::deinit(Memory* mem) -> void {
  for (auto& crate : crate_vec) {
    crate.deinit(mem);
  }

  index_map.clear();
  crate_vec.clear();
}

auto Cargo::push(Crate&& new_crate, bool should_cache) -> Crate* {
  auto idx = crate_vec.size();
  if (should_cache) {
    index_map.emplace(new_crate.source.path(), idx);
  }

  crate_vec.push_back(std::move(new_crate));
  auto* crate = &crate_vec.back();
  for (auto& proto : crate->protos) {
    proto.crate = crate;
  }

  return crate;
}

auto Cargo::find(const String& path) -> Crate* {
  if (auto it = index_map.find(path); it != index_map.end()) {
    return &crate_vec[it->second];
  }
  return nullptr;
}

auto Cargo::begin() const -> std::deque<Crate>::const_iterator {
  return crate_vec.cbegin();
}

auto Cargo::end() const -> std::deque<Crate>::const_iterator {
  return crate_vec.cend();
}

auto CrateBuilder::push_const(Constant k, Span span) -> CompileResult<U16> {
  if (auto it = std::ranges::find(constants, k); it != constants.end()) {
    return static_cast<U16>(std::distance(constants.begin(), it));
  }

  if (constants.size() >= std::numeric_limits<U16>::max()) [[unlikely]] {
    return CompileErr({ "constants overflow", span });
  }

  auto idx = static_cast<U16>(constants.size());
  constants.push_back(std::move(k));
  return idx;
}

auto CrateBuilder::push_proto(ProtoBuilder&& proto, Span span) -> CompileResult<U16> {
  if (protos.size() >= std::numeric_limits<U16>::max()) [[unlikely]] {
    return CompileErr({ "function prototypes overflow", span });
  }

  auto idx = static_cast<U16>(protos.size());
  protos.push_back(std::move(proto));
  return idx;
}

}  // namespace aloe::internal
