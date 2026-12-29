#include <algorithm>
#include <array>
#include <bit>
#include <format>
#include <list>
#include <ranges>
#include <type_traits>

#include "aloe.h"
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
    case Type::Refcell:
      return "refcell";
    case Type::Pair:
      return "pair";
    case Type::Vector:
      return "vector";
    case Type::Hash:
      return "hash";
  }
}

auto arg_types(std::span<const Value> args) -> String {
  return args                                   //>
    | std::views::transform(&Value::type_name)  //>
    | std::views::join_with(Str{ ", " })        //>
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

auto value_real(F64 val) -> Value {
  return to_external_value(internal::Value::from(val));
}

auto value_integer(I64 val) -> Value {
  return to_external_value(internal::Value::from(val));
}

auto value_boolean(bool val) -> Value {
  return to_external_value(internal::Value::from(val));
}

auto Value::is(Type type) const -> bool {
  return this->type() == type;
}

auto Value::as_bool() const -> bool {
  return to_internal_value(*this).as_bool();
}

auto Value::as_i64() const -> I64 {
  return to_internal_value(*this).as_integer();
}

auto Value::as_f64() const -> F64 {
  return static_cast<F64>(to_internal_value(*this).as_numeric());
}

auto Value::as_str() const -> Str {
  return Str{ to_internal_value(*this).as_object<internal::ObjectString>()->data };
}

auto refcell_get(Value val) -> Value {
  return to_external_value(to_internal_value(val).as_object<internal::ObjectRefcell>()->val);
}

auto refcell_set(Value refcell, Value val) -> Value {
  return to_external_value(std::exchange(to_internal_value(refcell).as_object<internal::ObjectRefcell>()->val, to_internal_value(val)));
}

auto pair_fst(Value pair) -> Value {
  return to_external_value(to_internal_value(pair).as_object<internal::ObjectPair>()->fst);
}

auto pair_snd(Value pair) -> Value {
  return to_external_value(to_internal_value(pair).as_object<internal::ObjectPair>()->snd);
}

auto vector_size(Value vec) -> U32 {
  return to_internal_value(vec).as_object<internal::ObjectVector>()->size;
}

auto vector_get(Value vec, U32 index) -> Option<Value> {
  return to_internal_value(vec).as_object<internal::ObjectVector>()->get(index).transform(to_external_value);
}

auto vector_set(State* state, Value vec, U32 index, Value val) -> Option<Value> {
  return to_internal_value(vec)
    .as_object<internal::ObjectVector>()
    ->set(&state->gc, index, to_internal_value(val))
    .transform([](internal::ObjectVector* obj) { return to_external_value(internal::Value::from(obj)); });
}

auto vector_push(State* state, Value vec, Value val) -> Value {
  auto* res = to_internal_value(vec).as_object<internal::ObjectVector>()->push(&state->gc, to_internal_value(val));
  return to_external_value(internal::Value::from(res));
}

auto vector_pop(State* state, Value vec) -> Option<Value> {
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

auto hash_lookup(Value hash, Value key) -> Option<Value> {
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

auto Value::type() const -> Type {
  switch (to_internal_value(*this).type) {
    case internal::ValueType::Null:
      return Type::Null;
    case internal::ValueType::Real:
      return Type::Real;
    case internal::ValueType::Integer:
      return Type::Integer;
    case internal::ValueType::Boolean:
      return Type::Boolean;
    case internal::ValueType::Refcell:
      return Type::Refcell;
    case internal::ValueType::Pair:
      return Type::Pair;
    case internal::ValueType::Vector:
      return Type::Vector;
    case internal::ValueType::Hash:
      return Type::Hash;
    case internal::ValueType::String:
      return Type::String;
    case internal::ValueType::Native:
    case internal::ValueType::Closure:
      return Type::Function;
    case internal::ValueType::VectorNode:
    case internal::ValueType::HashNode:
      std::unreachable();
  }
}

auto Value::type_name() const -> Str {
  return to_internal_value(*this).type_name();
}

auto Value::to_string() const -> String {
  return to_internal_value(*this).to_string();
}

struct Handle::Impl {
  std::weak_ptr<State>                 vm;
  std::list<internal::Value>::iterator it;

  ~Impl() {
    if (auto owner = vm.lock()) {
      owner->gc.roots.erase(it);
    }
  }
};

Handle::Handle() = default;

Handle::Handle(const std::shared_ptr<State>& state, Value val)
    : impl(std::make_unique<Impl>(state, state->gc.roots.emplace(state->gc.roots.end(), to_internal_value(val)))) {}

Handle::Handle(Handle&& other) noexcept = default;

auto Handle::operator=(Handle&& other) noexcept -> Handle& = default;

Handle::~Handle() = default;

auto Handle::reset() -> void {
  impl.reset();
}

auto Handle::valid() const -> bool {
  return impl != nullptr and !impl->vm.expired();
}

auto Handle::value() const -> Option<Value> {
  if (!impl or !impl->vm.lock()) {
    return None;
  }
  return to_external_value(*impl->it);
}

Vm::Vm()
    : state(internal::Vm::init([](internal::Vm* vm, Str path) -> internal::RuntimeResult<internal::Crate> {
        auto source = internal::Source::open(path);
        if (!source) {
          return internal::RuntimeErr(std::format("error opening '{}': {}", path, source.error().message()));
        }

        return internal::compile(vm, *source).transform_error([&](const auto& err) {
          return internal::report(*source, err.first, err.second);
        });
      })) {}

Vm::Vm(Vm&& other) noexcept = default;

auto Vm::operator=(Vm&& other) noexcept -> Vm& = default;

Vm::~Vm() = default;

auto Vm::load(Str path) -> Result<Value> {
  return state->compile(state.get(), path)
    .and_then([&](internal::Crate&& crate) { return state->load(std::move(crate)); })
    .transform(to_external_value);
}

auto Vm::eval(Str source) -> Result<Value> {
  auto src = internal::Source{ "<eval>", String{ source } };
  return internal::compile(state.get(), src)
    .transform_error([&](const auto& err) { return internal::report(src, err.first, err.second); })
    .and_then([&](internal::Crate&& crate) { return state->load(std::move(crate)); })
    .transform(to_external_value);
}

auto Vm::call(Value func, Args args) -> Result<Value> {
  return with_args<internal::Value>(args, to_internal_value, [&](std::span<const internal::Value> iargs) {
    return state->call(to_internal_value(func), iargs).transform(to_external_value);
  });
}

auto Vm::define(Str name, U8 arity, NativeFn fn) -> void {
  state->define_native(
    name,
    arity,
    [fn = std::move(fn)](internal::Vm* vm, std::span<const internal::Value> iargs) mutable -> internal::RuntimeResult<internal::Value> {
      return with_args<Value>(iargs, to_external_value, [&](std::span<const Value> args) {
        return fn(vm, args).transform(to_internal_value);
      });
    }
  );
}

auto Vm::make_string(Str val) const -> Value {
  return aux::string(state.get(), val);
}

auto Vm::make_refcell(Value val) const -> Value {
  return aux::refcell(state.get(), val);
}

auto Vm::make_pair(Value fst, Value snd) const -> Value {
  return aux::pair(state.get(), fst, snd);
}

auto Vm::make_vector(std::span<const Value> elts) const -> Value {
  return aux::vector(state.get(), elts);
}

auto Vm::make_hash(std::span<const std::pair<Value, Value>> entries) const -> Value {
  return aux::hash(state.get(), entries);
}

auto Vm::make_handle(Value val) const -> Handle {
  return Handle{ state, val };
}

namespace aux {

auto string(State* state, Str val) -> Value {
  return to_external_value(internal::Value::from(state->gc.intern(val)));
}

auto refcell(State* state, Value val) -> Value {
  return to_external_value(internal::Value::from(state->gc.create<internal::ObjectRefcell>(to_internal_value(val))));
}

auto pair(State* state, Value fst, Value snd) -> Value {
  return to_external_value(internal::Value::from(state->gc.create<internal::ObjectPair>(to_internal_value(fst), to_internal_value(snd))));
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

auto check(Args args, std::span<const Type> expected) -> Result<Unit> {
  unwrap(check(args.size() == expected.size(), "arity error: expected {} arguments, got {}", expected.size(), args.size()));

  for (Usize i = 0; auto type : expected) {
    if (args[i++].type() != type) [[unlikely]] {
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
