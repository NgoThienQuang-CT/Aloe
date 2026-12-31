#include <array>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>
#include <limits>
#include <numbers>
#include <print>
#include <random>
#include <ranges>
#include <system_error>

#include "aloe_compiler.h"
#include "aloe_core.h"
#include "aloe_parser.h"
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
  return Value::nil();
}

aloefn(clock) {
  auto now = std::chrono::steady_clock::now().time_since_epoch();
  return Value::from(std::chrono::duration<F64>(now).count());
}

constexpr char lib_vector[] = {
#embed "../std/vector.aloe"
};
constexpr char lib_string[] = {
#embed "../std/string.aloe"
};
constexpr char lib_hash[] = {
#embed "../std/hash.aloe"
};
constexpr char lib_math[] = {
#embed "../std/math.aloe"
};
constexpr char lib_option[] = {
#embed "../std/option.aloe"
};
constexpr char lib_result[] = {
#embed "../std/result.aloe"
};

constexpr struct {
  Str name;
  Str source;
} libraries[] = {
  {
    .name   = "vector",
    .source = { lib_vector, sizeof(lib_vector) },
  },
  {
    .name   = "string",
    .source = { lib_string, sizeof(lib_string) },
  },
  {
    .name   = "hash",
    .source = { lib_hash, sizeof(lib_hash) },
  },
  {
    .name   = "math",
    .source = { lib_math, sizeof(lib_math) },
  },
  {
    .name   = "option",
    .source = { lib_option, sizeof(lib_option) },
  },
  {
    .name   = "result",
    .source = { lib_result, sizeof(lib_result) },
  },
};

aloefn(require) {
  unwrap(check(args, ValueType::String));

  auto path = String{ args[0].as_object<ObjectString>()->data };
  if (auto* cached = vm->cargo.find(path)) {
    unwrap(check(cached->status != Crate::Status::Loading, "import error: '{}' is already being loaded (circular import)", path));
    return cached->shared;
  }

  auto result = [&] {
    for (const auto& lib : libraries) {
      if (lib.name == path) {
        auto src = Source{ path, String{ lib.source } };
        return compile(vm, src).transform_error([&](const auto& err) { return report(src, err.first, err.second); });
      }
    }
    return vm->compile(vm, path);
  }();
  if (!result) {
    return RuntimeErr(std::move(result).error());
  }

  auto* crate  = vm->cargo.push(std::move(*result));
  auto* script = vm->gc.create<ObjectClosure>(&crate->protos[0]);
  if (vm->next_frame == Vm::SCRIPT) {
    unwrap(vm->push_frame(script, vm->stack.data(), nullptr, crate));
    return Value::nil();
  }

  const auto& curr_frame = vm->frames[vm->next_frame - 1];
  unwrap(vm->push_frame(script, &curr_frame.regs[curr_frame.fn->proto->peakreg], nullptr, crate));
  return Value::nil();
}

aloefn(panic) {
  unwrap(check(args, ValueType::String));
  return RuntimeErr(String{ args[0].as_object<ObjectString>()->data });
}

aloefn(assert) {
  unwrap(check(args[1].type == ValueType::String, "type error: expected assert message to be string, got {}", args[1].type_name()));
  unwrap(check(args[0].is_truthy(), "assertion failed: {}", Str{ args[1].as_object<ObjectString>()->data }));
  return Value::nil();
}

aloefn(string_contains) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto substr = Str{ args[1].as_object<ObjectString>()->data };
  return Value::from(str.contains(substr));
}

aloefn(string_starts_with) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto prefix = Str{ args[1].as_object<ObjectString>()->data };
  return Value::from(str.starts_with(prefix));
}

aloefn(string_ends_with) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto suffix = Str{ args[1].as_object<ObjectString>()->data };
  return Value::from(str.ends_with(suffix));
}

aloefn(string_index_of) {
  unwrap(check(args, ValueType::String, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto substr = Str{ args[1].as_object<ObjectString>()->data };

  if (auto result = str.find(substr); result != Str::npos) {
    return Value::from(result);
  }

  return Value::nil();
}

aloefn(string_slice) {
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

aloefn(string_trim) {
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

aloefn(string_trim_start) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                     //>
    | std::views::drop_while(is_space)  //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(string_trim_end) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                     //>
    | std::views::reverse               //>
    | std::views::drop_while(is_space)  //>
    | std::views::reverse               //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(string_to_upper) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                    //>
    | std::views::transform(to_upper)  //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(string_to_lower) {
  unwrap(check(args, ValueType::String));
  auto str    = Str{ args[0].as_object<ObjectString>()->data };
  auto result = str                    //>
    | std::views::transform(to_lower)  //>
    | std::ranges::to<String>();
  return Value::from(vm->gc.intern(result));
}

aloefn(string_replace) {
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

aloefn(string_repeat) {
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

aloefn(string_char_at) {
  unwrap(check(args, ValueType::String, ValueType::Integer));
  auto str = Str{ args[0].as_object<ObjectString>()->data };
  auto idx = args[1].as_integer();
  auto len = static_cast<I64>(str.length());
  unwrap(check(idx >= 0 and idx < len, "index error: index {} is out of bounds for length {}", idx, len));

  return Value::from(vm->gc.intern(str.substr(static_cast<Usize>(idx), 1)));
}

aloefn(string_split) {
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

aloefn(string_join) {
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

aloefn(ref_new) {
  return Value::from(vm->gc.create<ObjectRef>(args[0]));
}

aloefn(ref_get) {
  unwrap(check(args, ValueType::Ref));
  return args[0].as_object<ObjectRef>()->val;
}

aloefn(ref_set) {
  unwrap(check(args[0].type == ValueType::Ref, "type error: expected ref, got {}", args[0].type_name()));
  return std::exchange(args[0].as_object<ObjectRef>()->val, args[1]);
}

aloefn(ref_swap) {
  unwrap(check(args, ValueType::Ref, ValueType::Ref));
  std::swap(args[0].as_object<ObjectRef>()->val, args[1].as_object<ObjectRef>()->val);
  return Value::nil();
}

aloefn(pair_new) {
  return Value::from(vm->gc.create<ObjectPair>(args[0], args[1]));
}

aloefn(pair_fst) {
  unwrap(check(args, ValueType::Pair));
  return args[0].as_object<ObjectPair>()->fst;
}

aloefn(pair_snd) {
  unwrap(check(args, ValueType::Pair));
  return args[0].as_object<ObjectPair>()->snd;
}

aloefn(pair_swap) {
  unwrap(check(args, ValueType::Pair));
  const auto* pair = args[0].as_object<ObjectPair>();
  return Value::from(vm->gc.create<ObjectPair>(pair->snd, pair->fst));
}

aloefn(vector_push) {
  unwrap(check(args[0].type == ValueType::Vector, "type error: expected vector, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectVector>()->push(&vm->gc, args[1]));
}

aloefn(vector_pop) {
  unwrap(check(args[0].type == ValueType::Vector, "type error: expected vector, got {}", args[0].type_name()));
  if (auto res = args[0].as_object<ObjectVector>()->pop(&vm->gc); res) [[likely]] {
    return Value::from(*res);
  }
  return RuntimeErr("value error: cannot pop from empty vector");
}

aloefn(vector_set) {
  unwrap(check(args[0].type == ValueType::Vector, "type error: expected vector, got {}", args[0].type_name()));
  unwrap(check(args[1].type == ValueType::Integer, "type error: vector index must be integer, got {}", args[1].type_name()));
  auto idx = args[1].as_integer();
  unwrap(check(idx >= 0 and std::in_range<U32>(idx), "index error: index out of bound"));
  if (auto res = args[0].as_object<ObjectVector>()->set(&vm->gc, static_cast<U32>(idx), args[2]); res) [[likely]] {
    return Value::from(*res);
  }
  return RuntimeErr("index error: index out of bound");
}

aloefn(hash_insert) {
  unwrap(check(args[0].type == ValueType::Hash, "type error: expected hash, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectHash>()->insert(&vm->gc, args[1], args[2]));
}

aloefn(hash_remove) {
  unwrap(check(args[0].type == ValueType::Hash, "type error: expected hash, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectHash>()->remove(&vm->gc, args[1]));
}

aloefn(hash_lookup) {
  unwrap(check(args[0].type == ValueType::Hash, "type error: expected hash, got {}", args[0].type_name()));
  if (auto res = args[0].as_object<ObjectHash>()->lookup(args[1]); res) {
    return Value::from(vm->gc.create<ObjectPair>(Value::from(vm->gc.intern("some")), *res));
  }
  return Value::nil();
}

aloefn(hash_member) {
  unwrap(check(args[0].type == ValueType::Hash, "type error: expected hash, got {}", args[0].type_name()));
  return Value::from(args[0].as_object<ObjectHash>()->lookup(args[1]).has_value());
}

aloefn(hash_keys) {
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

aloefn(to_string) {
  if (args[0].type == ValueType::String) {
    return args[0];
  }
  return Value::from(vm->gc.intern(args[0].to_string()));
}

aloefn(to_integer) {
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

aloefn(to_real) {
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

aloefn(to_vector) {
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

aloefn(to_hash) {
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

aloefn(abs) {
  switch (args[0].type) {
    case ValueType::Integer: {
      auto val = args[0].as_integer();
      unwrap(check(val != std::numeric_limits<I64>::min(), "arithmetic error: integer overflow"));
      return Value::from(val < 0 ? -val : val);
    }
    case ValueType::Real:
      return Value::from(std::fabs(args[0].as_numeric()));
    default:
      return RuntimeErr(std::format("type error: expected number, got {}", args[0].type_name()));
  }
}

aloefn(min) {
  unwrap(check(
    args[0].is_numeric() and args[1].is_numeric(), "type error: expected numbers, got ({}, {})", args[0].type_name(), args[1].type_name()
  ));
  if (args[0].type == ValueType::Integer and args[1].type == ValueType::Integer) {
    return args[0].as_integer() <= args[1].as_integer() ? args[0] : args[1];
  }
  return args[0].as_numeric() <= args[1].as_numeric() ? args[0] : args[1];
}

aloefn(max) {
  unwrap(check(
    args[0].is_numeric() and args[1].is_numeric(), "type error: expected numbers, got ({}, {})", args[0].type_name(), args[1].type_name()
  ));
  if (args[0].type == ValueType::Integer and args[1].type == ValueType::Integer) {
    return args[0].as_integer() >= args[1].as_integer() ? args[0] : args[1];
  }
  return args[0].as_numeric() >= args[1].as_numeric() ? args[0] : args[1];
}

aloefn(pi) {
  return Value::from(std::numbers::pi);
}

aloefn(e) {
  return Value::from(std::numbers::e);
}

aloefn(min_int) {
  return Value::from(std::numeric_limits<I64>::min());
}

aloefn(max_int) {
  return Value::from(std::numeric_limits<I64>::max());
}

aloefn(floor) {
  switch (args[0].type) {
    case ValueType::Integer:
      return args[0];
    case ValueType::Real:
      return Value::from(std::floor(args[0].as_real()));
    default:
      return RuntimeErr(std::format("type error: expected number, got {}", args[0].type_name()));
  }
}

aloefn(ceil) {
  switch (args[0].type) {
    case ValueType::Integer:
      return args[0];
    case ValueType::Real:
      return Value::from(std::ceil(args[0].as_real()));
    default:
      return RuntimeErr(std::format("type error: expected number, got {}", args[0].type_name()));
  }
}

aloefn(pow) {
  unwrap(check(
    args[0].is_numeric() and args[1].is_numeric(), "type error: expected numbers, got ({}, {})", args[0].type_name(), args[1].type_name()
  ));
  auto result = static_cast<F64>(std::pow(args[0].as_numeric(), args[1].as_numeric()));
  unwrap(check(!std::isnan(result), "arithmetic error: not a number result"));
  unwrap(check(!std::isinf(result), "arithmetic error: numeric overflow"));
  return Value::from(result);
}

aloefn(sqrt) {
  unwrap(check(args[0].is_numeric(), "type error: expected number, got {}", args[0].type_name()));
  auto val = args[0].as_numeric();
  unwrap(check(val >= 0.0, "arithmetic error: square root of negative number"));
  return Value::from(static_cast<F64>(std::sqrt(val)));
}

aloefn(log) {
  unwrap(check(args[0].is_numeric(), "type error: expected number, got {}", args[0].type_name()));
  auto val = args[0].as_numeric();
  unwrap(check(val > 0.0, "arithmetic error: natural logarithm of non-positive number"));
  return Value::from(static_cast<F64>(std::log(val)));
}

aloefn(log10) {
  unwrap(check(args[0].is_numeric(), "type error: expected number, got {}", args[0].type_name()));
  auto val = args[0].as_numeric();
  unwrap(check(val > 0.0, "arithmetic error: common logarithm of non-positive number"));
  return Value::from(static_cast<F64>(std::log10(val)));
}

aloefn(rand) {
  static auto rng  = std::mt19937_64{ std::random_device{}() };
  static auto dist = std::uniform_real_distribution<F64>{ 0.0, 1.0 };
  return Value::from(dist(rng));
}

aloefn(ast) {
  unwrap(check(args, ValueType::String));
  auto source = Source{ "<ast>", String{ args[0].as_object<ObjectString>()->data } };
  auto syntax =                        //>
    Parser::init(source)               //>
      .and_then([](Parser&& parser) {  //>
        return parser.parse();
      })
      .transform_error([&](const auto& err) {
        const auto& [message, span] = err;
        return report(source, message, span, false);
      });

  if (!syntax) {
    return RuntimeErr(std::move(syntax).error());
  }

  return Value::from(vm->gc.intern(Syntax::render(*syntax, source)));
}

aloefn(try) {
  unwrap(check(
    args[0].type == ValueType::Closure or args[0].type == ValueType::Native, "type error: expected function, got {}", args[0].type_name()
  ));

  auto checkpoint = vm->next_frame;  //> to skip the call error into stack trace
  auto result     = vm->call(args[0], {});
  if (result) {
    return Value::from(vm->gc.create<ObjectPair>(Value::from(vm->gc.intern("ok")), *result));
  }

  vm->next_frame = checkpoint;
  return Value::from(vm->gc.create<ObjectPair>(Value::from(vm->gc.intern("err")), Value::from(vm->gc.intern(result.error()))));
}

aloefn(compile) {
  unwrap(check(args, ValueType::String));

  auto source = Source{ String{ "<compile>" }, String{ args[0].as_object<ObjectString>()->data } };
  auto result = compile(vm, source);
  if (!result) {
    return RuntimeErr(report(source, result.error().first, result.error().second, false));
  }

  auto* crate = vm->cargo.push(std::move(*result));
  return Value::from(vm->gc.create<ObjectClosure>(&crate->protos[0]));
}

aloefn(eval) {
  unwrap(check(args, ValueType::String));

  auto source = Source{ String{ "<eval>" }, String{ args[0].as_object<ObjectString>()->data } };
  auto result = compile(vm, source);
  if (!result) {
    return RuntimeErr(report(source, result.error().first, result.error().second, false));
  }

  auto* crate = vm->cargo.push(std::move(*result));
  return vm->call(Value::from(vm->gc.create<ObjectClosure>(&crate->protos[0])), {});
}

}  // namespace

auto core_initialize(Vm* vm) -> void {
  define(1, print);
  define(0, clock);
  define(1, require);
  define(1, panic);
  define(2, assert);
  define(2, string_contains);
  define(2, string_starts_with);
  define(2, string_ends_with);
  define(2, string_index_of);
  define(3, string_slice);
  define(1, string_trim);
  define(1, string_trim_start);
  define(1, string_trim_end);
  define(1, string_to_upper);
  define(1, string_to_lower);
  define(3, string_replace);
  define(2, string_repeat);
  define(2, string_char_at);
  define(2, string_split);
  define(2, string_join);
  define(1, ref_new);
  define(1, ref_get);
  define(2, ref_set);
  define(2, ref_swap);
  define(2, pair_new);
  define(1, pair_fst);
  define(1, pair_snd);
  define(1, pair_swap);
  define(2, vector_push);
  define(1, vector_pop);
  define(3, vector_set);
  define(3, hash_insert);
  define(2, hash_remove);
  define(2, hash_lookup);
  define(2, hash_member);
  define(1, hash_keys);
  define(1, type);
  define(1, length);
  define(1, to_string);
  define(1, to_integer);
  define(1, to_real);
  define(1, to_vector);
  define(1, to_hash);
  define(1, abs);
  define(2, min);
  define(2, max);
  define(0, pi);
  define(0, e);
  define(0, min_int);
  define(0, max_int);
  define(1, floor);
  define(1, ceil);
  define(2, pow);
  define(1, sqrt);
  define(1, log);
  define(1, log10);
  define(0, rand);
  define(1, ast);
  define(1, try);
  define(1, compile);
  define(1, eval);
}

}  // namespace aloe::internal
