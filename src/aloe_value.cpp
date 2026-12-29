#include "aloe_value.h"

#include <algorithm>
#include <cstring>
#include <format>
#include <ranges>

#include "aloe_opcode.h"
#include "aloe_vm.h"

namespace aloe::internal {

auto Value::null() -> Value {
  return Value{ .type = ValueType::Null, .as = {} };
}

auto Value::operator==(const Value& other) const -> bool {
  if (type != other.type) {
    switch (type) {
      case ValueType::Integer:
        return other.type == ValueType::Real and as_numeric() == other.as_numeric();
      case ValueType::Real:
        return other.type == ValueType::Integer and as_numeric() == other.as_numeric();
      default:
        return false;
    }
  }

  switch (type) {
    case ValueType::Null:
      return true;
    case ValueType::Real:
      return as.real == other.as.real;
    case ValueType::Integer:
      return as.integer == other.as.integer;
    case ValueType::Boolean:
      return as.boolean == other.as.boolean;
    case ValueType::Refcell:
    case ValueType::String:
    case ValueType::Native:
    case ValueType::Closure:
      return as.object == other.as.object;
    case ValueType::Pair: {
      const auto* a = as_object<ObjectPair>();
      const auto* b = other.as_object<ObjectPair>();
      return a->fst == b->fst and a->snd == b->snd;
    }
    case ValueType::Vector: {
      const auto* a = as_object<ObjectVector>();
      const auto* b = other.as_object<ObjectVector>();
      return a == b  //>
        or (a->size == b->size and (a->root == b->root or (a->root and b->root and *a->root == *b->root))
            and (a->tail == b->tail or (a->tail and b->tail and *a->tail == *b->tail)));
    }
    case ValueType::VectorNode:
      return *as_object<ObjectVectorNode>() == *other.as_object<ObjectVectorNode>();
    case ValueType::Hash: {
      const auto* a = as_object<ObjectHash>();
      const auto* b = other.as_object<ObjectHash>();
      return a == b or (a->size == b->size and (a->root == b->root or (a->root and b->root and *a->root == *b->root)));
    }
    case ValueType::HashNode:
      std::unreachable();
  }
}

auto Value::hash() const -> U32 {
  switch (type) {
    case ValueType::Null:
      return hash_mix(0);
    case ValueType::Real: {
      auto val = as_numeric();
      if (is_integer(as_real()) and val >= std::numeric_limits<I64>::min() and val <= std::numeric_limits<I64>::max()) {
        return hash_int(static_cast<U64>(static_cast<I64>(val)));
      }
      return hash_int(std::bit_cast<U64>(as_real()));
    }
    case ValueType::Integer:
      return hash_int(static_cast<U64>(as_integer()));
    case ValueType::Boolean:
      return hash_mix(as_bool() ? 2 : 1);
    case ValueType::Refcell:
      return hash_int(std::bit_cast<U64>(as.object));
    case ValueType::Pair: {
      const auto* pair = as_object<ObjectPair>();
      return hash_mix(hash_combine(pair->fst.hash(), pair->snd.hash()));
    }
    case ValueType::Vector: {
      const auto* vec  = as_object<ObjectVector>();
      auto        seed = hash_int(vec->size);
      vec->for_each([&](Value elt) { seed = hash_combine(seed, elt.hash()); });
      return hash_mix(seed);
    }
    case ValueType::Hash: {
      const auto* hash = as_object<ObjectHash>();
      auto        acc  = U32{ 0 };
      hash->for_each([&](const ObjectHashNode::Entry& entry) { acc += hash_mix(hash_combine(entry.key.hash(), entry.val.hash())); });
      return hash_mix(hash_combine(hash_int(hash->size), acc));
    }
    case ValueType::VectorNode:
    case ValueType::HashNode:
      std::unreachable();
    case ValueType::String:
      return as_object<ObjectString>()->hash;
    case ValueType::Native:
    case ValueType::Closure:
      return hash_int(std::bit_cast<U64>(as.object));
  }
}

auto Value::is_truthy() const -> bool {
  switch (type) {
    case ValueType::Null:
      return false;
    case ValueType::Boolean:
      return as.boolean;
    default:
      return true;
  }
}

auto Value::as_object() const -> Object* {
  return as.object;
}

auto Value::as_real() const -> F64 {
  return as.real;
}

auto Value::as_integer() const -> I64 {
  return as.integer;
}

auto Value::as_bool() const -> bool {
  return as.boolean;
}

auto Value::as_numeric() const -> long double {
  switch (type) {
    case ValueType::Integer:
      return static_cast<long double>(as.integer);
    case ValueType::Real:
      return static_cast<long double>(as.real);
    default:
      std::unreachable();
  }
}

auto Value::is_numeric() const -> bool {
  return type == ValueType::Integer or type == ValueType::Real;
}

auto Value::type_name() const -> const char* {
  switch (type) {
    case ValueType::Null:
      return "null";
    case ValueType::Real:
      return "real";
    case ValueType::Integer:
      return "integer";
    case ValueType::Boolean:
      return "boolean";
    case ValueType::Refcell:
      return "refcell";
    case ValueType::Pair:
      return "pair";
    case ValueType::Vector:
      return "vector";
    case ValueType::VectorNode:
      std::unreachable();
    case ValueType::Hash:
      return "hash";
    case ValueType::HashNode:
      std::unreachable();
    case ValueType::String:
      return "string";
    case ValueType::Native:
    case ValueType::Closure:
      return "function";
  }
}

auto Value::to_string() const -> String {
  switch (type) {
    case ValueType::Null:
      return "null";
    case ValueType::Real:
      return std::format("{}", as_real());
    case ValueType::Integer:
      return std::format("{}", as_integer());
    case ValueType::Boolean:
      return std::format("{}", as_bool());
    case ValueType::Refcell:
      return "<refcell>";
    case ValueType::Pair: {
      const auto* pair = as_object<ObjectPair>();
      return std::format("({}, {})", pair->fst.to_string(), pair->snd.to_string());
    }
    case ValueType::Vector: {
      const auto* vec  = as_object<ObjectVector>();
      auto        body = std::views::iota(U32{ 0 }, vec->size)                        //>
        | std::views::transform([&](U32 idx) { return vec->get(idx)->to_string(); })  //>
        | std::views::join_with(Str{ ", " })                                          //>
        | std::ranges::to<String>();
      return std::format("[{}]", body);
    }
    case ValueType::VectorNode:
      std::unreachable();
    case ValueType::Hash: {
      const auto* hash = as_object<ObjectHash>();
      auto        out  = String{ "#{" };
      auto        rem  = hash->size;
      hash->for_each([&](const ObjectHashNode::Entry& entry) {
        std::format_to(std::back_inserter(out), "{}: {}", entry.key.to_string(), entry.val.to_string());
        if (--rem > 0) {
          out += ", ";
        }
      });
      out += '}';
      return out;
    }
    case ValueType::HashNode:
      std::unreachable();
    case ValueType::String:
      return String{ as_object<ObjectString>()->data };
    case ValueType::Native:
      return std::format("<fn {}>", as_object<ObjectNative>()->name->data);
    case ValueType::Closure:
      return std::format("<fn {}>", as_object<ObjectClosure>()->proto->name);
  }
}

auto ObjectRefcell::create(Memory* mem, Value val) -> ObjectRefcell* {
  auto* refcell = mem->acquire<ObjectRefcell>();

  refcell->obj = { .type = Object::Type::Refcell };
  refcell->val = val;

  return refcell;
}

auto ObjectRefcell::destroy([[maybe_unused]] Memory* mem) -> ObjectRefcell* {
  return this;
}

auto ObjectPair::create(Memory* mem, Value fst, Value snd) -> ObjectPair* {
  auto* pair = mem->acquire<ObjectPair>();

  pair->obj = { .type = Object::Type::Pair };
  pair->fst = fst;
  pair->snd = snd;

  return pair;
}

auto ObjectPair::destroy([[maybe_unused]] Memory* mem) -> ObjectPair* {
  return this;
}

auto ObjectString::create(Memory* mem, Str sv) -> ObjectString* {
  auto data = mem->acquire<char>(sv.size());
  if (!sv.empty()) {
    std::memcpy(data.ptr, sv.data(), sv.size());
  }

  auto* string = mem->acquire<ObjectString>();

  string->obj  = { .type = Object::Type::String };
  string->hash = Value::hash_str(sv);
  string->data = data;

  return string;
}

auto ObjectString::destroy(Memory* mem) -> ObjectString* {
  mem->release(data);
  return this;
}

auto ObjectString::concat(Gc* gc, ObjectString* other) -> ObjectString* {
  if (data.empty()) {
    return other;
  }

  if (other->data.empty()) {
    return this;
  }

  String buf{};
  buf.reserve(data.len + other->data.len);
  buf.append(data.ptr, data.len);
  buf.append(other->data.ptr, other->data.len);

  return gc->intern(Str{ buf });
}

auto ObjectNative::create(Memory* mem, ObjectString* name, U8 arity, NativeFn&& function) -> ObjectNative* {
  auto* native = mem->acquire<ObjectNative>();

  native->obj   = { .type = Object::Type::Native };
  native->name  = name;
  native->arity = arity;
  std::construct_at(&native->function, std::move(function));

  return native;
}

auto ObjectNative::destroy([[maybe_unused]] Memory* mem) -> ObjectNative* {
  std::destroy_at(&function);
  return this;
}

auto ObjectClosure::create(Memory* mem, const Proto* proto) -> ObjectClosure* {
  auto upvals = mem->acquire<Value>(proto->upvals.len);
  std::ranges::fill(upvals, Value::null());

  auto* closure = mem->acquire<ObjectClosure>();

  closure->obj    = { .type = Object::Type::Closure };
  closure->proto  = proto;
  closure->upvals = upvals;

  return closure;
}

auto ObjectClosure::destroy(Memory* mem) -> ObjectClosure* {
  mem->release(upvals);
  return this;
}

}  // namespace aloe::internal
