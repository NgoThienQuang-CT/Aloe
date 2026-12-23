#include "aloe.h"

#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <list>
#include <ranges>
#include <type_traits>

#include "aloe_compiler.h"
#include "aloe_vm.h"

namespace aloe {
namespace {

static_assert(sizeof(Value) == sizeof(internal::Value));
static_assert(alignof(Value) == alignof(internal::Value));
static_assert(std::is_trivially_copyable_v<internal::Value>);
static_assert(std::is_trivially_copyable_v<Value>);

auto to_external_value(internal::Value val) -> Value {
  return std::bit_cast<Value>(val);
}

auto to_internal_value(Value val) -> internal::Value {
  return std::bit_cast<internal::Value>(val);
}

template <typename Dst, typename Src, typename Convert, typename Fn>
auto with_args(std::span<const Src> src, Convert&& convert, Fn&& fn) {
  auto light_buf = std::array<Dst, 16>{};
  auto heavy_buf = std::vector<Dst>{};

  auto dst = src.size() <= light_buf.size()  //>
    ? std::span{ light_buf.data(), src.size() }
    : std::span{ (heavy_buf.resize(src.size()), heavy_buf) };

  std::ranges::transform(src, dst.begin(), std::forward<Convert>(convert));
  return std::forward<Fn>(fn)(std::span<const Dst>{ dst });
}

auto expected_name(Type expected) -> Str {
  switch (expected) {
    case Type::Null:
      return "null";
    case Type::Boolean:
      return "boolean";
    case Type::Integer:
      return "integer";
    case Type::Real:
      return "real";
    case Type::String:
      return "string";
    case Type::Function:
      return "function";
    case Type::Cell:
      return "cell";
    case Type::Pair:
      return "pair";
    case Type::Vector:
      return "vector";
    case Type::Hash:
      return "hash";
  }
}

auto arg_types(std::span<const Value> args) -> String {
  return args                                 //>
    | std::views::transform(value_type_name)  //>
    | std::views::join_with(Str{ ", " })      //>
    | std::ranges::to<String>();
}

auto arg_types(std::span<const Type> expected) -> String {
  return expected                           //>
    | std::views::transform(expected_name)  //>
    | std::views::join_with(Str{ ", " })    //>
    | std::ranges::to<String>();
}

}  // namespace

auto value_null() -> Value {
  return to_external_value(internal::Value::null());
}

auto value_boolean(bool val) -> Value {
  return to_external_value(internal::Value::from(val));
}

auto value_integer(I64 val) -> Value {
  return to_external_value(internal::Value::from(val));
}

auto value_real(F64 val) -> Value {
  return to_external_value(internal::Value::from(val));
}

template <>
auto value_as<bool>(Value val) -> bool {
  return to_internal_value(val).as_bool();
}

template <>
auto value_as<I64>(Value val) -> I64 {
  return to_internal_value(val).as_integer();
}

template <>
auto value_as<F64>(Value val) -> F64 {
  return static_cast<F64>(to_internal_value(val).as_numeric());
}

template <>
auto value_as<Str>(Value val) -> Str {
  return Str{ to_internal_value(val).as_object<internal::ObjectString>()->data };
}

auto cell_get(Value val) -> Value {
  return to_external_value(to_internal_value(val).as_object<internal::ObjectCell>()->val);
}

auto cell_set(Value cell, Value val) -> Value {
  return to_external_value(std::exchange(to_internal_value(cell).as_object<internal::ObjectCell>()->val, to_internal_value(val)));
}

auto vector_size(Value vec) -> U32 {
  return to_internal_value(vec).as_object<internal::ObjectVector>()->size;
}

auto vector_get(Value vec, U32 index) -> std::optional<Value> {
  return to_internal_value(vec).as_object<internal::ObjectVector>()->get(index).transform(to_external_value);
}

auto vector_set(State* state, Value vec, U32 index, Value val) -> std::optional<Value> {
  return to_internal_value(vec)
    .as_object<internal::ObjectVector>()
    ->set(&state->gc, index, to_internal_value(val))
    .transform([](internal::ObjectVector* obj) { return to_external_value(internal::Value::from(obj)); });
}

auto vector_push(State* state, Value vec, Value val) -> Value {
  auto* res = to_internal_value(vec).as_object<internal::ObjectVector>()->push(&state->gc, to_internal_value(val));
  return to_external_value(internal::Value::from(res));
}

auto vector_pop(State* state, Value vec) -> std::optional<Value> {
  return to_internal_value(vec).as_object<internal::ObjectVector>()->pop(&state->gc).transform([](internal::ObjectVector* obj) {
    return to_external_value(internal::Value::from(obj));
  });
}

auto vector_concat(State* state, Value fst, Value snd) -> Value {
  auto* res = to_internal_value(fst).as_object<internal::ObjectVector>()->concat(
    &state->gc, to_internal_value(snd).as_object<internal::ObjectVector>()
  );
  return to_external_value(internal::Value::from(res));
}

auto hash_size(Value hash) -> U32 {
  return to_internal_value(hash).as_object<internal::ObjectHash>()->size;
}

auto hash_lookup(Value hash, Value key) -> std::optional<Value> {
  return to_internal_value(hash).as_object<internal::ObjectHash>()->lookup(to_internal_value(key)).transform(to_external_value);
}

auto hash_insert(State* state, Value hash, Value key, Value val) -> Value {
  auto* res = to_internal_value(hash).as_object<internal::ObjectHash>()->insert(&state->gc, to_internal_value(key), to_internal_value(val));
  return to_external_value(internal::Value::from(res));
}

auto hash_remove(State* state, Value hash, Value key) -> Value {
  auto* res = to_internal_value(hash).as_object<internal::ObjectHash>()->remove(&state->gc, to_internal_value(key));
  return to_external_value(internal::Value::from(res));
}

auto value_type(Value val) -> Type {
  switch (to_internal_value(val).type) {
    case internal::ValueType::Null:
      return Type::Null;
    case internal::ValueType::Real:
      return Type::Real;
    case internal::ValueType::Integer:
      return Type::Integer;
    case internal::ValueType::Boolean:
      return Type::Boolean;
    case internal::ValueType::Cell:
      return Type::Cell;
    case internal::ValueType::Pair:
      return Type::Pair;
    case internal::ValueType::Vector:
      return Type::Vector;
    case internal::ValueType::Hash:
      return Type::Hash;
    case internal::ValueType::VectorNode:
    case internal::ValueType::HashNode:
      std::unreachable();
    case internal::ValueType::String:
      return Type::String;
    case internal::ValueType::Native:
    case internal::ValueType::Closure:
      return Type::Function;
  }
}

auto value_type_name(Value val) -> Str {
  return to_internal_value(val).type_name();
}

auto value_to_string(Value val) -> String {
  return to_internal_value(val).to_string();
}

struct Handle::Slot {
  internal::Vm*                        vm;
  std::list<internal::Value>::iterator it;
};

auto Handle::SlotDestroyer::operator()(Slot* ptr) const -> void {
  ptr->vm->gc.roots.erase(ptr->it);
  delete ptr;
}

Handle::Handle(State* state [[clang::lifetimebound]], Value val)
    : slot(new Slot{ .vm = state, .it = state->gc.roots.emplace(state->gc.roots.end(), to_internal_value(val)) }) {}

Handle::Handle(Handle&& other) noexcept = default;

auto Handle::operator=(Handle&& other) noexcept -> Handle& = default;

Handle::~Handle() = default;

auto Handle::reset() -> void {
  slot.reset();
}

auto Handle::valid() const noexcept -> bool {
  return slot != nullptr;
}

auto Handle::get() const -> Value {
  return to_external_value(*slot->it);
}

auto Vm::VmDestroyer::operator()(State* ptr) const -> void {
  delete ptr;
}

Vm::Vm(Ptr state) : state(std::move(state)) {}

auto Vm::create() -> Vm {
  auto raw = internal::Vm::init([](internal::Vm* vm, Str path) -> RuntimeResult<internal::Crate> {
    auto source = internal::Source::open(path);
    if (!source) {
      return RuntimeErr(std::format("error opening '{}': {}", path, source.error().message()));
    }

    return internal::compile(vm, std::move(*source));
  });

  return Vm{ Ptr{ raw.release() } };
}

auto Vm::destroy() -> void {
  state.reset();
}

auto Vm::load(Str path) -> RuntimeResult<Value> {
  return state->compile(state.get(), path)
    .and_then([&](internal::Crate&& crate) { return state->load(std::move(crate)); })
    .transform(to_external_value);
}

auto Vm::eval(Str source) -> RuntimeResult<Value> {
  return internal::compile(state.get(), internal::Source{ "<eval>", String{ source } })
    .and_then([&](internal::Crate&& crate) { return state->load(std::move(crate)); })
    .transform(to_external_value);
}

auto Vm::call(Value callee, std::span<const Value> args) -> RuntimeResult<Value> {
  return with_args<internal::Value>(args, to_internal_value, [&](std::span<const internal::Value> iargs) {
    return state->call(to_internal_value(callee), iargs).transform(to_external_value);
  });
}

auto Vm::define(Str name, U8 arity, NativeFn fn) -> void {
  state->define_native(
    name, arity, [fn = std::move(fn)](internal::Vm* vm, std::span<const internal::Value> iargs) mutable -> RuntimeResult<internal::Value> {
      return with_args<Value>(iargs, to_external_value, [&](std::span<const Value> args) {
        return fn(vm, args).transform(to_internal_value);
      });
    }
  );
}

auto Vm::make_string(Str val) const -> Value {
  return aux::string(state.get(), val);
}

auto Vm::make_cell(Value val) const -> Value {
  return aux::cell(state.get(), val);
}

auto Vm::make_vector(std::span<const Value> elts) const -> Value {
  return aux::vector(state.get(), elts);
}

auto Vm::make_hash(std::span<const std::pair<Value, Value>> entries) const -> Value {
  return aux::hash(state.get(), entries);
}

auto Vm::make_handle(Value val) const [[clang::lifetimebound]] -> Handle {
  return Handle{ state.get(), val };
}

namespace aux {

auto string(State* state, Str val) -> Value {
  return to_external_value(internal::Value::from(state->gc.intern(val)));
}

auto cell(State* state, Value val) -> Value {
  return to_external_value(internal::Value::from(state->gc.create<internal::ObjectCell>(to_internal_value(val))));
}

auto vector(State* state, std::span<const Value> elts) -> Value {
  auto* vec = state->gc.create<internal::ObjectVector>();
  for (auto elt : elts) {
    vec = vec->push(&state->gc, to_internal_value(elt));
  }
  return to_external_value(internal::Value::from(vec));
}

auto hash(State* state, std::span<const std::pair<Value, Value>> entries) -> Value {
  auto* map = state->gc.create<internal::ObjectHash>();
  for (auto [key, val] : entries) {
    map = map->insert(&state->gc, to_internal_value(key), to_internal_value(val));
  }
  return to_external_value(internal::Value::from(map));
}

auto check(std::span<const Value> args, std::span<const Type> expected) -> RuntimeResult<Unit> {
  unwrap(check(args.size() == expected.size(), "arity error: expected {} arguments, got {}", expected.size(), args.size()));

  for (Usize i = 0; auto type : expected) {
    if (value_type(args[i++]) != type) [[unlikely]] {
      if (expected.size() == 1) {
        return error("type error: expected {}, got {}", arg_types(expected), arg_types(args));
      }
      return error("type error: expected ({}), got ({})", arg_types(expected), arg_types(args));
    }
  }

  return Unit{};
}

}  // namespace aux

}  // namespace aloe
