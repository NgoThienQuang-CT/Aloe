#include "aloe_opcode.h"

namespace aloe::internal {

auto Proto::deinit(Memory* mem) -> void {
  mem->release(name);
  mem->release(code);
  mem->release(locs);
  mem->release(upvals);
}

auto ProtoBuilder::finalize(Memory* mem) const -> Proto {
  return Proto{
    .name    = mem->own_slice<char>(name),
    .arity   = arity,
    .peakreg = peakreg,
    .upvals  = mem->own_slice<Upval>(upvals),
    .code    = mem->own_slice<U32>(code),
    .locs    = mem->own_slice<U32>(locs),
    .crate   = nullptr,
  };
}

auto ProtoBuilder::patch_jump(Usize jump_ip, Span span) -> CompileResult<Unit> {
  auto offset = code.size() - (jump_ip + 1);
  if (!std::in_range<U16>(offset)) [[unlikely]] {
    return CompileErr({ "jump out of range", span });
  }

  auto jump     = instr_from<OpMode::iABx>(code[jump_ip]);
  jump.bx       = static_cast<U16>(offset);
  code[jump_ip] = std::bit_cast<U32>(jump);

  return Unit{};
}

auto ProtoBuilder::write_jump(OpCode op, U8 a, Span span) -> Usize {
  auto ip = code.size();
  write_iabx(op, a, 0, span);
  return ip;
}

auto ProtoBuilder::write_iabc(OpCode op, U8 a, U8 b, U8 c, Span span) -> Unit {
  code.push_back(std::bit_cast<U32>(iABC{ .op = std::to_underlying(op), .a = a, .b = b, .c = c }));
  locs.push_back(span.pos);
  return Unit{};
}

auto ProtoBuilder::write_iabx(OpCode op, U8 a, U16 bx, Span span) -> Unit {
  code.push_back(std::bit_cast<U32>(iABx{ .op = std::to_underlying(op), .a = a, .bx = bx }));
  locs.push_back(span.pos);
  return Unit{};
}

}  // namespace aloe::internal
