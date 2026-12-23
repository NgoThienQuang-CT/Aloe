#pragma once

#include <array>
#include <list>
#include <optional>
#include <print>

#include "aloe_config.h"
#include "aloe_crate.h"
#include "aloe_memory.h"
#include "aloe_opcode.h"
#include "aloe_table.h"
#include "aloe_utils.h"
#include "aloe_value.h"

namespace aloe::internal {

struct Frame {
  enum class Exit : U8 { Call, Host };

  [[nodiscard]] auto render() const -> String;

  ObjectClosure* fn;
  const U32*     ip;

  Value* exit;
  Value* regs;
  Crate* exporter  = nullptr;
  Exit   on_return = Exit::Call;
};

using NativeResult                    = std::optional<Value>;
inline constexpr auto NativeMakeFrame = std::nullopt;

struct Gc {
  static constexpr Usize MIN_GC_THRESHOLD{ 1024 * 1024 };

  template <typename... Args>
  static auto print([[maybe_unused]] std::format_string<Args...> fmt, [[maybe_unused]] Args&&... args) -> void;

  auto deinit() -> void;

  template <typename T, typename... Args>
    requires IsObject<T*>
  [[nodiscard]] auto create(Args&&... args) -> T*;
  [[nodiscard]] auto intern(Str sv) -> ObjectString*;
  auto               destroy(Object* obj) -> void;
  auto               track(Object* obj, Usize size) -> void;

  [[nodiscard]] auto needs_collect() const -> bool;
  template <typename MarkRoots>
  auto collect(MarkRoots&& mark_roots) -> void;
  auto sweep() -> void;
  auto trace() -> void;
  auto blacken(Object* obj) -> void;
  auto mark(Value value) -> void;
  auto mark(Object* obj) -> void;

  Memory           mem         = {};
  Usize            next_gc     = MIN_GC_THRESHOLD;
  Object*          first       = nullptr;
  std::list<Value> roots       = {};
  Vec<Object*>     gray_stack  = {};
  Table            stringtable = {};
};

struct Vm {
  using CompileFn = std::move_only_function<RuntimeResult<Crate>(Vm* vm, Str path)>;

  static constexpr Usize MAX_STACK_SIZE{ 1 << 14 };
  static constexpr Usize MAX_FRAME_SIZE{ 1 << 8 };
  static constexpr Usize SCRIPT{ 0 };

  [[nodiscard]] static auto init(CompileFn&& compile) -> std::unique_ptr<Vm>;

  ~Vm();

  [[nodiscard]] auto load(Crate&& crate) -> RuntimeResult<Value>;
  [[nodiscard]] auto call(Value callee, std::span<const Value> args) -> RuntimeResult<Value>;
  [[nodiscard]] auto execute() -> RuntimeResult<Value>;

  auto               define_native(Str name, U8 arity, NativeFn&& function) -> void;
  [[nodiscard]] auto invoke_native(Value func, std::span<const Value> args) -> RuntimeResult<NativeResult>;
  [[nodiscard]] auto push_frame(
    ObjectClosure* fn,
    Value*         regs,  //>
    Value*         exit      = nullptr,
    Crate*         exporter  = nullptr,
    Frame::Exit    on_return = Frame::Exit::Call
  ) -> RuntimeResult<Unit>;

  auto collect() -> void;

  std::array<Value, MAX_STACK_SIZE> stack      = {};
  std::array<Frame, MAX_FRAME_SIZE> frames     = {};
  Usize                             next_frame = 0;

  Gc gc = {};

  CompileFn compile;
  Cargo     cargo       = {};
  Table     nativetable = {};
};

template <typename... Args>
auto Gc::print([[maybe_unused]] std::format_string<Args...> fmt, [[maybe_unused]] Args&&... args) -> void {
  if constexpr (debug_gc) {
    std::println(fmt, std::forward<Args>(args)...);
  }
}

template <typename T, typename... Args>
  requires IsObject<T*>
auto Gc::create(Args&&... args) -> T* {
  auto* obj = T::create(&mem, std::forward<Args>(args)...);
  track(&obj->obj, sizeof(*obj));
  return obj;
}

template <typename RootsHandle>
auto Gc::collect(RootsHandle&& roots_handle) -> void {
  print("-- garbage collection begin");
  [[maybe_unused]] auto before = mem.allocated();

  for (const auto& val : roots) {
    mark(val);
  }

  roots_handle();

  trace();
  stringtable.remove_white();
  sweep();

  next_gc = std::max<Usize>(mem.allocated() * 2, MIN_GC_THRESHOLD);

  print("-- garbage collection end");
  print("   collected {} bytes (from {} to {}), next at {}", before - mem.allocated(), before, mem.allocated(), next_gc);
}

}  // namespace aloe::internal
