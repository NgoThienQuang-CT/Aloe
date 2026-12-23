#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <format>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>

namespace aloe {
namespace internal {
struct Vm;
}

using Unit   = std::monostate;
using Str    = std::string_view;
using String = std::string;
using I64    = std::int64_t;
using F64    = double;
using U8     = std::uint8_t;
using U32    = std::uint32_t;
using Usize  = std::size_t;

template <typename T>
using RuntimeResult = std::expected<T, String>;
using RuntimeErr    = std::unexpected<String>;

enum class Type : U8 {
  Null,
  Boolean,
  Integer,
  Real,
  String,
  Function,
  Cell,
  Pair,
  Vector,
  Hash,
};

// The thing that runs compile and execute Aloe code
class Vm;

// Aloe Value holder
struct Value;

// The thing that hold Value alive outside of Vm until it is reseted (or go out of scope)
// Must not live longer than then Vm or else the Value it holds will become garbage
class Handle;

// Vm internal state
using State = internal::Vm;

// Aloe function, make it C++ (with both function and lambda)
using NativeFn = std::move_only_function<RuntimeResult<Value>(State* state, std::span<const Value> args)>;

struct alignas(8) Value {
  std::byte data[16];
};

// Some value helpers
[[nodiscard]] auto value_null() -> Value;
[[nodiscard]] auto value_boolean(bool val) -> Value;
[[nodiscard]] auto value_integer(I64 val) -> Value;
[[nodiscard]] auto value_real(F64 val) -> Value;

template <Type T>
[[nodiscard]] auto value_is(Value val) -> bool;

template <typename T>
[[nodiscard]] auto value_as(Value val) -> T;

[[nodiscard]] auto value_type(Value val) -> Type;
[[nodiscard]] auto value_type_name(Value val) -> Str;
[[nodiscard]] auto value_to_string(Value val) -> String;

[[nodiscard]] auto cell_get(Value val) -> Value;
auto               cell_set(Value cell, Value val) -> Value;

[[nodiscard]] auto vector_size(Value vec) -> U32;
[[nodiscard]] auto vector_get(Value vec, U32 index) -> std::optional<Value>;
[[nodiscard]] auto vector_set(State* state, Value vec, U32 index, Value val) -> std::optional<Value>;
[[nodiscard]] auto vector_push(State* state, Value vec, Value val) -> Value;
[[nodiscard]] auto vector_pop(State* state, Value vec) -> std::optional<Value>;
[[nodiscard]] auto vector_concat(State* state, Value fst, Value snd) -> Value;

[[nodiscard]] auto hash_size(Value hash) -> U32;
[[nodiscard]] auto hash_lookup(Value hash, Value key) -> std::optional<Value>;
[[nodiscard]] auto hash_insert(State* state, Value hash, Value key, Value val) -> Value;
[[nodiscard]] auto hash_remove(State* state, Value hash, Value key) -> Value;

class Handle {
 public:
  Handle() = default;

  Handle(const Handle&)                    = delete;
  auto operator=(const Handle&) -> Handle& = delete;

  Handle(Handle&& other) noexcept;
  auto operator=(Handle&& other) noexcept -> Handle&;

  ~Handle();

  auto               reset() -> void;
  [[nodiscard]] auto valid() const noexcept -> bool;
  [[nodiscard]] auto get() const -> Value;

 private:
  struct Slot;
  struct SlotDestroyer {
    auto operator()(Slot* ptr) const -> void;
  };
  using Ptr = std::unique_ptr<Slot, SlotDestroyer>;

  friend class Vm;
  Handle(State* state [[clang::lifetimebound]], Value val);

  Ptr slot = nullptr;
};

class Vm {
 public:
  [[nodiscard]] static auto create() -> Vm;

  auto destroy() -> void;

  [[nodiscard]] auto load(Str path) -> RuntimeResult<Value>;
  [[nodiscard]] auto eval(Str source) -> RuntimeResult<Value>;
  [[nodiscard]] auto call(Value callee, std::span<const Value> args) -> RuntimeResult<Value>;

  template <std::same_as<Value>... Ts>
  [[nodiscard]] auto call(Value callee, Ts... args) -> RuntimeResult<Value>;

  auto define(Str name, U8 arity, NativeFn function) -> void;

  [[nodiscard]] auto make_string(Str val) const -> Value;
  [[nodiscard]] auto make_cell(Value val) const -> Value;
  [[nodiscard]] auto make_vector(std::span<const Value> elts = {}) const -> Value;
  [[nodiscard]] auto make_hash(std::span<const std::pair<Value, Value>> entries = {}) const -> Value;
  [[nodiscard]] auto make_handle(Value val) const [[clang::lifetimebound]] -> Handle;

 private:
  struct VmDestroyer {
    auto operator()(State* ptr) const -> void;
  };
  using Ptr = std::unique_ptr<State, VmDestroyer>;

  explicit Vm(Ptr state);

  Ptr state = nullptr;
};

namespace aux {

[[nodiscard]] auto string(State* state, Str val) -> Value;
[[nodiscard]] auto cell(State* state, Value val) -> Value;
[[nodiscard]] auto vector(State* state, std::span<const Value> elts = {}) -> Value;
[[nodiscard]] auto hash(State* state, std::span<const std::pair<Value, Value>> entries = {}) -> Value;

// Check helper
[[nodiscard]] auto check(std::span<const Value> args, std::span<const Type> expected) -> RuntimeResult<Unit>;

template <std::same_as<Type>... Ts>
[[nodiscard]] auto check(std::span<const Value> args, Ts... expected) -> RuntimeResult<Unit>;

template <typename... Args>
[[nodiscard]] auto check(bool ok, std::format_string<Args...> fmt, Args&&... args) -> RuntimeResult<Unit>;

template <typename... Args>
[[nodiscard]] auto error(std::format_string<Args...> fmt, Args&&... args) -> RuntimeErr;

}  // namespace aux

}  // namespace aloe

template <aloe::Type T>
auto aloe::value_is(Value val) -> bool {
  return value_type(val) == T;
}

template <>
[[nodiscard]] auto aloe::value_as<bool>(Value val) -> bool;
template <>
[[nodiscard]] auto aloe::value_as<aloe::I64>(Value val) -> I64;
template <>
[[nodiscard]] auto aloe::value_as<aloe::F64>(Value val) -> F64;
template <>
[[nodiscard]] auto aloe::value_as<aloe::Str>(Value val) -> Str;

template <std::same_as<aloe::Value>... Ts>
auto aloe::Vm::call(Value callee, Ts... args) -> RuntimeResult<Value> {
  return call(callee, std::span<const Value>{ std::array<Value, sizeof...(Ts)>{ args... } });
}

template <std::same_as<aloe::Type>... Ts>
auto aloe::aux::check(std::span<const Value> args, Ts... expected) -> RuntimeResult<Unit> {
  return check(args, std::span<const Type>{ std::array<Type, sizeof...(Ts)>{ expected... } });
}

template <typename... Args>
auto aloe::aux::check(bool ok, std::format_string<Args...> fmt, Args&&... args) -> RuntimeResult<Unit> {
  if (!ok) [[unlikely]] {
    return error(fmt, std::forward<Args>(args)...);
  }
  return Unit{};
}

template <typename... Args>
auto aloe::aux::error(std::format_string<Args...> fmt, Args&&... args) -> RuntimeErr {
  return RuntimeErr(std::format(fmt, std::forward<Args>(args)...));
}
