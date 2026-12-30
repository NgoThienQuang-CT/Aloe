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
using Option        = std::optional<T>;
constexpr auto None = std::nullopt;

template <typename T>
using Result = std::expected<T, String>;
using Err    = std::unexpected<String>;

enum class Type : U8 {
  Nil,
  Boolean,
  Integer,
  Real,
  String,
  Function,
  Ref,
  Pair,
  Vector,
  Hash,
};

// The thing that runs compile and execute Aloe code
class Vm;

// Aloe Value holder
class Value;

// Keeps a Value alive outside of Vm until reset (or destroyed).
// Automatically becomes invalid if the owning Vm is destroyed first.
class Handle;

// Vm internal state
using State = internal::Vm;

using Args = std::span<const Value>;

// Aloe function, make it C++ (with both function and lambda)
using NativeFn = std::move_only_function<Result<Value>(State* state, Args args)>;

class alignas(8) Value {
 public:
  [[nodiscard]] auto type() const -> Type;
  [[nodiscard]] auto type_name() const -> Str;
  [[nodiscard]] auto to_string() const -> String;

  [[nodiscard]] auto is(Type type) const -> bool;
  [[nodiscard]] auto as_bool() const -> bool;
  [[nodiscard]] auto as_i64() const -> I64;
  [[nodiscard]] auto as_f64() const -> F64;
  [[nodiscard]] auto as_str() const -> Str;

 private:
  [[maybe_unused]] std::byte data[16];
};

class Handle {
 public:
  Handle();

  Handle(const Handle&)                    = delete;
  auto operator=(const Handle&) -> Handle& = delete;

  Handle(Handle&& other) noexcept;
  auto operator=(Handle&& other) noexcept -> Handle&;

  ~Handle();

  auto               reset() -> void;
  [[nodiscard]] auto valid() const -> bool;
  [[nodiscard]] auto value() const -> Option<Value>;

 private:
  struct Impl;

  friend class Vm;
  Handle(const std::shared_ptr<State>& state, Value val);

  std::unique_ptr<Impl> impl;
};

class Vm {
 public:
  Vm();

  Vm(const Vm&)                    = delete;
  auto operator=(const Vm&) -> Vm& = delete;

  Vm(Vm&& other) noexcept;
  auto operator=(Vm&& other) noexcept -> Vm&;

  ~Vm();

  [[nodiscard]] auto load(Str path) -> Result<Value>;
  [[nodiscard]] auto eval(Str source) -> Result<Value>;
  [[nodiscard]] auto call(Value func, Args args) -> Result<Value>;

  template <std::same_as<Value>... Ts>
  [[nodiscard]] auto call(Value func, Ts... args) -> Result<Value>;

  auto define(Str name, U8 arity, NativeFn func) -> void;

  [[nodiscard]] auto new_ref(Value val) const -> Value;
  [[nodiscard]] auto new_pair(Value fst, Value snd) const -> Value;
  [[nodiscard]] auto new_hash(std::span<const std::pair<Value, Value>> entries = {}) const -> Value;
  [[nodiscard]] auto new_string(Str val) const -> Value;
  [[nodiscard]] auto new_vector(std::span<const Value> elts = {}) const -> Value;
  [[nodiscard]] auto new_handle(Value val) const -> Handle;

 private:
  std::shared_ptr<State> state;
};

namespace aux {

[[nodiscard]] auto nil() -> Value;
[[nodiscard]] auto real(F64 val) -> Value;
[[nodiscard]] auto integer(I64 val) -> Value;
[[nodiscard]] auto boolean(bool val) -> Value;

[[nodiscard]] auto ref(State* state, Value val) -> Value;
[[nodiscard]] auto pair(State* state, Value fst, Value snd) -> Value;
[[nodiscard]] auto hash(State* state, std::span<const std::pair<Value, Value>> entries = {}) -> Value;
[[nodiscard]] auto string(State* state, Str val) -> Value;
[[nodiscard]] auto vector(State* state, std::span<const Value> elts = {}) -> Value;

[[nodiscard]] auto ref_get(Value val) -> Value;
auto               ref_set(Value ref, Value val) -> Value;

[[nodiscard]] auto pair_fst(Value pair) -> Value;
[[nodiscard]] auto pair_snd(Value pair) -> Value;

[[nodiscard]] auto vector_size(Value vec) -> U32;
[[nodiscard]] auto vector_get(Value vec, U32 index) -> Option<Value>;
[[nodiscard]] auto vector_set(State* state, Value vec, U32 index, Value val) -> Option<Value>;
[[nodiscard]] auto vector_push(State* state, Value vec, Value val) -> Value;
[[nodiscard]] auto vector_pop(State* state, Value vec) -> Option<Value>;
[[nodiscard]] auto vector_concat(State* state, Value fst, Value snd) -> Value;

[[nodiscard]] auto hash_size(Value hash) -> U32;
[[nodiscard]] auto hash_lookup(Value hash, Value key) -> Option<Value>;
[[nodiscard]] auto hash_insert(State* state, Value hash, Value key, Value val) -> Value;
[[nodiscard]] auto hash_remove(State* state, Value hash, Value key) -> Value;

// Check helper
[[nodiscard]] auto check(Args args, std::span<const Type> expected) -> Result<Unit>;

template <std::same_as<Type>... Ts>
[[nodiscard]] auto check(Args args, Ts... expected) -> Result<Unit>;

template <typename... Ts>
[[nodiscard]] auto check(bool ok, std::format_string<Ts...> fmt, Ts&&... args) -> Result<Unit>;

template <typename... Ts>
[[nodiscard]] auto error(std::format_string<Ts...> fmt, Ts&&... args) -> Err;

}  // namespace aux

}  // namespace aloe

template <std::same_as<aloe::Value>... Ts>
auto aloe::Vm::call(Value func, Ts... args) -> Result<Value> {
  return call(func, Args{ std::array<Value, sizeof...(Ts)>{ args... } });
}

template <std::same_as<aloe::Type>... Ts>
auto aloe::aux::check(Args args, Ts... expected) -> Result<Unit> {
  return check(args, std::span<const Type>{ std::array<Type, sizeof...(Ts)>{ expected... } });
}

template <typename... Ts>
auto aloe::aux::check(bool ok, std::format_string<Ts...> fmt, Ts&&... args) -> Result<Unit> {
  if (!ok) [[unlikely]] {
    return error(fmt, std::forward<Ts>(args)...);
  }
  return Unit{};
}

template <typename... Ts>
auto aloe::aux::error(std::format_string<Ts...> fmt, Ts&&... args) -> Err {
  return Err(std::format(fmt, std::forward<Ts>(args)...));
}
