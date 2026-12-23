#include "aloe_core.h"

#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>
#include <print>
#include <ranges>
#include <system_error>

#include "aloe_vm.h"

#define aloefn(name) auto native_##name([[maybe_unused]] Vm* vm, [[maybe_unused]] std::span<const Value> args) -> RuntimeResult<Value>
#define define(arity, name) vm->define_native(#name, arity, native_##name)

namespace aloe::internal {
namespace {

template <typename... Args>
auto check(bool ok, std::format_string<Args...> fmt, Args&&... args) -> RuntimeResult<Unit> {
  if (!ok) [[unlikely]] {
    return RuntimeErr(std::format(fmt, std::forward<Args>(args)...));
  }
  return Unit{};
}

auto arg_types(std::span<const Value> args) -> String {
  return args                                                                     //>
    | std::views::transform([](const Value& v) { return Str{ v.type_name() }; })  //>
    | std::views::join_with(Str{ ", " })                                          //>
    | std::ranges::to<String>();
}

auto arg_types(std::span<const ValueType> types) -> String {
  return types                                                                                            //>
    | std::views::transform([](ValueType t) { return Str{ Value{ .type = t, .as = {} }.type_name() }; })  //>
    | std::views::join_with(Str{ ", " })                                                                  //>
    | std::ranges::to<String>();
}

auto check(std::span<const Value> args, std::span<const ValueType> expected) -> RuntimeResult<Unit> {
  unwrap(check(args.size() == expected.size(), "arity error: expected {} arguments, got {}", expected.size(), args.size()));
  for (Usize i = 0; auto type : expected) {
    if (args[i++].type != type) [[unlikely]] {
      if (expected.size() == 1) {
        return RuntimeErr(std::format("type error: expected {}, got {}", arg_types(expected), arg_types(args)));
      }
      return RuntimeErr(std::format("type error: expected ({}), got ({})", arg_types(expected), arg_types(args)));
    }
  }
  return Unit{};
}

template <std::same_as<ValueType>... Ts>
auto check(std::span<const Value> args, Ts... expected) -> RuntimeResult<Unit> {
  return check(args, std::span<const ValueType>{ std::array<ValueType, sizeof...(Ts)>{ expected... } });
}

aloefn(print) {
  std::println("{}", args[0].to_string());
  return Value::null();
}

aloefn(clock) {
  auto now = std::chrono::steady_clock::now().time_since_epoch();
  return Value::from(std::chrono::duration<F64>(now).count());
}

aloefn(require) {
  unwrap(check(args, ValueType::String));

  auto path = String{ args[0].as_object<ObjectString>()->data };
  if (auto* cached = vm->cargo.find(path)) {
    unwrap(check(cached->status != Crate::Status::Loading, "import error: '{}' is already being loaded (circular import)", path));
    return cached->shared;
  }

  auto result = vm->compile(vm, path);
  if (!result) {
    return RuntimeErr(std::move(result).error());
  }

  auto* crate  = vm->cargo.push(std::move(*result));
  auto* script = vm->gc.create<ObjectClosure>(&crate->protos[0]);
  if (vm->next_frame == Vm::SCRIPT) {
    unwrap(vm->push_frame(script, vm->stack.data(), nullptr, crate));
    return Value::null();
  }

  const auto& curr_frame = vm->frames[vm->next_frame - 1];
  unwrap(vm->push_frame(script, &curr_frame.regs[curr_frame.fn->proto->peakreg], nullptr, crate));
  return Value::null();
}

aloefn(panic) {
  unwrap(check(args, ValueType::String));
  return RuntimeErr(String{ args[0].as_object<ObjectString>()->data });
}

aloefn(assert) {
  unwrap(check(args[1].type == ValueType::String, "type error: expected assert message to be string, got {}", args[1].type_name()));
  unwrap(check(args[0].is_truthy(), "assertion failed: {}", Str{ args[1].as_object<ObjectString>()->data }));
  return Value::null();
}

aloefn(stringContains) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto substr = Str{ args[1].as_object<ObjectString>()->data };
  return Value::from(str.contains(substr));
}

aloefn(stringStartsWith) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto prefix = Str{ args[1].as_object<ObjectString>()->data };
  return Value::from(str.starts_with(prefix));
}

aloefn(stringEndsWith) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto suffix = Str{ args[1].as_object<ObjectString>()->data };
  return Value::from(str.ends_with(suffix));
}

aloefn(stringIndexOf) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto substr = Str{ args[1].as_object<ObjectString>()->data };

  if (auto result = str.find(substr); result != Str::npos) {
    return Value::from(result);
  }

  return Value::null();
}

aloefn(stringSlice) {
  unwrap(check(args, ValueType::String, ValueType::Integer, ValueType::Integer));
  auto str   = Str{ args[0].as_object<ObjectString>()->data };
  auto start = args[1].as_integer();
  auto end   = args[2].as_integer();
  auto len   = static_cast<I64>(str.length());
  unwrap(check(start >= 0 and start <= len, "index error: slice start {} is out of bounds for length {}", start, len));
  unwrap(check(end >= start and end <= len, "index error: slice end {} is out of bounds for start {} and length {}", end, start, len));

  return Value::from(vm->gc.intern(str.substr(static_cast<Usize>(start), static_cast<Usize>(end - start))));
}

auto is_space = [](unsigned char c) {
  return std::isspace(c);
};

auto to_upper = [](unsigned char c) {
  return static_cast<char>(std::toupper(c));
};

auto to_lower = [](unsigned char c) {
  return static_cast<char>(std::tolower(c));
};

aloefn(stringTrim) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                     //>
    | std::views::drop_while(is_space)  //>
    | std::views::reverse               //>
    | std::views::drop_while(is_space)  //>
    | std::views::reverse               //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(stringTrimStart) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                     //>
    | std::views::drop_while(is_space)  //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(stringTrimEnd) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                     //>
    | std::views::reverse               //>
    | std::views::drop_while(is_space)  //>
    | std::views::reverse               //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(stringToUpper) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                    //>
    | std::views::transform(to_upper)  //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(stringToLower) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                    //>
    | std::views::transform(to_lower)  //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(stringReplace) {
  unwrap(check(args, ValueType::String, ValueType::String, ValueType::String));
  auto str  = Str{ args[0].as_object<ObjectString>()->data };
  auto from = Str{ args[1].as_object<ObjectString>()->data };
  if (from.empty()) {
    return args[0];
  }
  auto to     = Str{ args[2].as_object<ObjectString>()->data };
  auto result = str              //>
    | std::views::split(from)    //>
    | std::views::join_with(to)  //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(stringRepeat) {
  unwrap(check(args, ValueType::String, ValueType::Integer));
  auto str = Str{ args[0].as_object<ObjectString>()->data };
  auto n   = args[1].as_integer();
  unwrap(check(n >= 0, "value error: repeat count cannot be negative, got {}", n));
  if (str.empty() or n == 0) {
    return Value::from(vm->gc.intern(""));
  }

  auto result = std::views::repeat(str, static_cast<Usize>(n))  //>
    | std::views::join                                          //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(stringCharAt) {
  unwrap(check(args, ValueType::String, ValueType::Integer));
  auto str = Str{ args[0].as_object<ObjectString>()->data };
  auto idx = args[1].as_integer();
  auto len = static_cast<I64>(str.length());
  unwrap(check(idx >= 0 and idx < len, "index error: index {} is out of bounds for length {}", idx, len));

  return Value::from(vm->gc.intern(str.substr(static_cast<Usize>(idx), 1)));
}

aloefn(stringSplit) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto  str = Str{ args[0].as_object<ObjectString>()->data };
  auto  sep = Str{ args[1].as_object<ObjectString>()->data };
  auto* vec = vm->gc.create<ObjectVector>();
  if (sep.empty()) {
    for (Usize idx = 0; idx < str.size(); idx++) {
      vec = vec->push(&vm->gc, Value::from(vm->gc.intern(str.substr(idx, 1))));
    }
    return Value::from(vec);
  }

  for (auto substr : str | std::views::split(sep)) {
    vec = vec->push(&vm->gc, Value::from(vm->gc.intern(Str{ substr.begin(), substr.end() })));
  }
  return Value::from(vec);
}

aloefn(stringJoin) {
  unwrap(check(args, ValueType::Vector, ValueType::String));
  const auto* vec = args[0].as_object<ObjectVector>();
  auto        sep = Str{ args[1].as_object<ObjectString>()->data };
  auto        out = String{};
  for (U32 idx = 0; idx < vec->size; idx++) {
    auto elt = *vec->get(idx);
    unwrap(check(elt.type == ValueType::String, "type error: expected string, got {}", elt.type_name()));
    if (idx > 0) {
      out += sep;
    }
    out += Str{ elt.as_object<ObjectString>()->data };
  }
  return Value::from(vm->gc.intern(out));
}

aloefn(cellNew) {
  return Value::from(vm->gc.create<ObjectCell>(args[0]));
}

aloefn(cellGet) {
  unwrap(check(args, ValueType::Cell));
  return args[0].as_object<ObjectCell>()->val;
}

aloefn(cellSet) {
  unwrap(check(args[0].type == ValueType::Cell, "type error: expected cell, got {}", args[0].type_name()));
  return std::exchange(args[0].as_object<ObjectCell>()->val, args[1]);
}

aloefn(cellSwap) {
  unwrap(check(args, ValueType::Cell, ValueType::Cell));
  std::swap(args[0].as_object<ObjectCell>()->val, args[1].as_object<ObjectCell>()->val);
  return Value::null();
}

aloefn(pairNew) {
  return Value::from(vm->gc.create<ObjectPair>(args[0], args[1]));
}

aloefn(pairFst) {
  unwrap(check(args, ValueType::Pair));
  return args[0].as_object<ObjectPair>()->fst;
}

aloefn(pairSnd) {
  unwrap(check(args, ValueType::Pair));
  return args[0].as_object<ObjectPair>()->snd;
}

aloefn(vectorPush) {
  unwrap(check(args[0].type == ValueType::Vector, "type error: expected vector, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectVector>()->push(&vm->gc, args[1]));
}

aloefn(vectorPop) {
  unwrap(check(args[0].type == ValueType::Vector, "type error: expected vector, got {}", args[0].type_name()));
  if (auto res = args[0].as_object<ObjectVector>()->pop(&vm->gc); res) [[likely]] {
    return Value::from(*res);
  }
  return RuntimeErr("value error: cannot pop from empty vector");
}

aloefn(vectorSet) {
  unwrap(check(args[0].type == ValueType::Vector, "type error: expected vector, got {}", args[0].type_name()));
  unwrap(check(args[1].type == ValueType::Integer, "type error: vector index must be integer, got {}", args[1].type_name()));
  auto idx = args[1].as_integer();
  unwrap(check(idx >= 0 and std::in_range<U32>(idx), "index error: index out of bound"));
  if (auto res = args[0].as_object<ObjectVector>()->set(&vm->gc, static_cast<U32>(idx), args[2]); res) [[likely]] {
    return Value::from(*res);
  }
  return RuntimeErr("index error: index out of bound");
}

aloefn(hashInsert) {
  unwrap(check(args[0].type == ValueType::Hash, "type error: expected hash, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectHash>()->insert(&vm->gc, args[1], args[2]));
}

aloefn(hashRemove) {
  unwrap(check(args[0].type == ValueType::Hash, "type error: expected hash, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectHash>()->remove(&vm->gc, args[1]));
}

aloefn(hashLookup) {
  unwrap(check(args[0].type == ValueType::Hash, "type error: expected hash, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectHash>()->lookup(args[1]).has_value());
}

aloefn(hashKeys) {
  unwrap(check(args, ValueType::Hash));
  auto* vec = vm->gc.create<ObjectVector>();
  args[0].as_object<ObjectHash>()->for_each([&](const ObjectHashNode::Entry& entry) { vec = vec->push(&vm->gc, entry.key); });
  return Value::from(vec);
}

aloefn(type) {
  return Value::from(vm->gc.intern(args[0].type_name()));
}

aloefn(length) {
  switch (args[0].type) {
    case ValueType::Vector:
      return Value::from(args[0].as_object<ObjectVector>()->size);
    case ValueType::Hash:
      return Value::from(args[0].as_object<ObjectHash>()->size);
    case ValueType::String:
      return Value::from(args[0].as_object<ObjectString>()->data.len);
    [[unlikely]] default:
      return RuntimeErr(std::format("type error: cannot get length of type {}", args[0].type_name()));
  }
}

aloefn(toString) {
  if (args[0].type == ValueType::String) {
    return args[0];
  }
  return Value::from(vm->gc.intern(args[0].to_string()));
}

aloefn(toInteger) {
  switch (args[0].type) {
    case ValueType::Integer:
      return args[0];
    case ValueType::Real: {
      auto val = args[0].as_numeric();
      unwrap(check(
        std::isfinite(val) and val >= std::numeric_limits<I64>::min() and val <= std::numeric_limits<I64>::max(),
        "value error: real {} is out of range for integer",
        val
      ));
      return Value::from(static_cast<I64>(val));
    }
    case ValueType::String: {
      auto str       = Str{ args[0].as_object<ObjectString>()->data };
      I64  value     = 0;
      auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), value);
      unwrap(check(ec == std::errc{} and ptr == str.data() + str.size(), "value error: cannot convert '{}' to integer", str));
      return Value::from(value);
    }
    default:
      return RuntimeErr(std::format("type error: cannot convert {} to integer", args[0].type_name()));
  }
}

aloefn(toReal) {
  switch (args[0].type) {
    case ValueType::Real:
      return args[0];
    case ValueType::Integer:
      return Value::from(static_cast<F64>(args[0].as_integer()));
    case ValueType::String: {
      auto str       = Str{ args[0].as_object<ObjectString>()->data };
      F64  value     = 0.0;
      auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), value);
      unwrap(check(
        ec == std::errc{} and ptr == str.data() + str.size() and std::isfinite(value), "value error: cannot convert '{}' to real", str
      ));
      return Value::from(value);
    }
    default:
      return RuntimeErr(std::format("type error: cannot convert {} to real", args[0].type_name()));
  }
}

aloefn(toVector) {
  switch (args[0].type) {
    case ValueType::Vector:
      return args[0];
    case ValueType::Hash: {
      auto* vec = vm->gc.create<ObjectVector>();
      args[0].as_object<ObjectHash>()->for_each([&](const ObjectHashNode::Entry& entry) {
        vec = vec->push(&vm->gc, Value::from(vm->gc.create<ObjectPair>(entry.key, entry.val)));
      });
      return Value::from(vec);
    }
    case ValueType::String: {
      auto  str = Str{ args[0].as_object<ObjectString>()->data };
      auto* vec = vm->gc.create<ObjectVector>();
      for (Usize idx = 0; idx < str.size(); idx++) {
        vec = vec->push(&vm->gc, Value::from(vm->gc.intern(str.substr(idx, 1))));
      }
      return Value::from(vec);
    }
    default:
      return RuntimeErr(std::format("type error: cannot convert {} to vector", args[0].type_name()));
  }
}

aloefn(toHash) {
  switch (args[0].type) {
    case ValueType::Vector: {
      const auto* vec  = args[0].as_object<ObjectVector>();
      auto*       hash = vm->gc.create<ObjectHash>();
      for (U32 idx = 0; idx < vec->size; idx++) {
        auto elt = *vec->get(idx);
        unwrap(check(elt.type == ValueType::Pair, "type error: expected pair, got {}", elt.type_name()));
        const auto* pair = elt.as_object<ObjectPair>();
        hash             = hash->insert(&vm->gc, pair->fst, pair->snd);
      }
      return Value::from(hash);
    }
    case ValueType::Hash:
      return args[0];
    default:
      return RuntimeErr(std::format("type error: cannot convert {} to hash", args[0].type_name()));
  }
}

}  // namespace

auto core_initialize(Vm* vm) -> void {
  define(1, print);
  define(0, clock);
  define(1, require);
  define(1, panic);
  define(2, assert);
  define(2, stringContains);
  define(2, stringStartsWith);
  define(2, stringEndsWith);
  define(2, stringIndexOf);
  define(3, stringSlice);
  define(1, stringTrim);
  define(1, stringTrimStart);
  define(1, stringTrimEnd);
  define(1, stringToUpper);
  define(1, stringToLower);
  define(3, stringReplace);
  define(2, stringRepeat);
  define(2, stringCharAt);
  define(2, stringSplit);
  define(2, stringJoin);
  define(1, cellNew);
  define(1, cellGet);
  define(2, cellSet);
  define(2, cellSwap);
  define(2, pairNew);
  define(1, pairFst);
  define(1, pairSnd);
  define(2, vectorPush);
  define(1, vectorPop);
  define(3, vectorSet);
  define(3, hashInsert);
  define(2, hashRemove);
  define(2, hashLookup);
  define(1, hashKeys);
  define(1, type);
  define(1, length);
  define(1, toString);
  define(1, toInteger);
  define(1, toReal);
  define(1, toVector);
  define(1, toHash);
}

}  // namespace aloe::internal
