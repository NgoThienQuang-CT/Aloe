#pragma once

#include <deque>
#include <unordered_map>

#include "aloe_file.h"
#include "aloe_memory.h"
#include "aloe_opcode.h"
#include "aloe_utils.h"
#include "aloe_value.h"

namespace aloe::internal {

struct Crate {
  enum class Status : U8 { Loaded, Loading };

  auto deinit(Memory* mem) -> void;

  Source       source;
  Slice<Value> constants;
  Slice<Proto> protos;

  Status status = Status::Loading;
  Value  shared = Value::null();
};

class Cargo {
 public:
  auto deinit(Memory* mem) -> void;

  auto push(Crate&& new_crate, bool should_cache = true) -> Crate*;
  auto find(const String& path) -> Crate*;

  [[nodiscard]] auto begin() const -> std::deque<Crate>::const_iterator;
  [[nodiscard]] auto end() const -> std::deque<Crate>::const_iterator;

 private:
  std::deque<Crate>                 crate_vec;
  std::unordered_map<String, Usize> index_map;
};

struct CrateBuilder {
  struct Function {
    U16 pidx;

    auto operator==(const Function&) const -> bool = default;
  };

  using Integer  = I64;
  using Double   = F64;
  using Constant = std::variant<Integer, Double, String, Function>;

  template <typename GcHandle>
  [[nodiscard]] auto finalize(Memory* mem, Source source, GcHandle&& gc_handle) -> Crate;

  auto push_const(Constant k, Span span) -> CompileResult<U16>;
  auto push_proto(ProtoBuilder&& proto, Span span) -> CompileResult<U16>;

  Vec<Constant>     constants = {};
  Vec<ProtoBuilder> protos    = {};
};

template <typename VmHandle>
auto CrateBuilder::finalize(Memory* mem, Source source, VmHandle&& vm_handle) -> Crate {
  auto proto_final = mem->acquire<Proto>(protos.size());
  for (Usize i = 0; const auto& proto : protos) {
    proto_final[i++] = proto.finalize(mem);
  }

  auto constants_final = mem->acquire<Value>(constants.size());
  for (Usize i = 0; const auto& k : constants) {
    constants_final[i++] = std::visit(
      Overload{
        [](I64 num) {
          //>
          return Value::from(num);
        },
        [](F64 num) {
          //>
          return Value::from(num);
        },
        [&](const String& str) {
          //>
          return Value::from(vm_handle(Str{ str }));
        },
        [&](Function fun) {
          //>
          return Value::from(vm_handle(&proto_final[fun.pidx]));
        },
      },
      k
    );
  }

  return Crate{
    .source    = std::move(source),
    .constants = constants_final,
    .protos    = proto_final,
  };
}

}  // namespace aloe::internal
