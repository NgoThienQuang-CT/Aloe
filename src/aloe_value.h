#pragma once

#include <array>

#include "aloe_memory.h"
#include "aloe_utils.h"

namespace aloe::internal {

struct Gc;
struct Vm;
struct Proto;

enum class ValueType : U8 {
  Null,
  Real,
  Integer,
  Boolean,
  Refcell,
  Pair,
  Vector,
  VectorNode,
  Hash,
  HashNode,
  String,
  Native,
  Closure,
};

struct Object {
  enum class Type : U8 {
    Refcell,
    Pair,
    Vector,
    VectorNode,
    Hash,
    HashNode,
    String,
    Native,
    Closure,
  };

  [[nodiscard]] constexpr auto to_value_type() const -> ValueType;

  Type    type;
  bool    is_marked = false;
  Object* next      = nullptr;
};

template <typename T>
concept IsObject = requires(T val) {
  { &val->obj } -> std::same_as<Object*>;
};

struct Value {
  template <typename T>
  [[nodiscard]] static auto from(T val) -> Value;
  [[nodiscard]] static auto null() -> Value;

  [[nodiscard]] auto operator==(const Value& other) const -> bool;
  [[nodiscard]] auto is_truthy() const -> bool;

  [[nodiscard]] auto as_bool() const -> bool;
  [[nodiscard]] auto as_real() const -> F64;
  [[nodiscard]] auto as_integer() const -> I64;
  [[nodiscard]] auto as_numeric() const -> long double;
  [[nodiscard]] auto is_numeric() const -> bool;

  template <typename T>
    requires IsObject<T*>
  [[nodiscard]] auto as_object() const -> T*;
  [[nodiscard]] auto as_object() const -> Object*;

  [[nodiscard]] static constexpr auto hash_mix(U32 hash) -> U32;
  [[nodiscard]] static constexpr auto hash_combine(U32 fst, U32 snd) -> U32;
  [[nodiscard]] static constexpr auto hash_int(U64 key) -> U32;
  [[nodiscard]] static constexpr auto hash_str(Str sv) -> U32;
  [[nodiscard]] auto                  hash() const -> U32;

  [[nodiscard]] auto type_name() const -> const char*;
  [[nodiscard]] auto to_string() const -> String;

  ValueType type;
  union {
    bool    boolean;
    I64     integer;
    F64     real;
    Object* object;
  } as;
};

struct ObjectRefcell {
  [[nodiscard]] static auto create(Memory* mem, Value val) -> ObjectRefcell*;

  auto destroy(Memory* mem) -> ObjectRefcell*;

  Object obj;
  Value  val;
};

struct ObjectPair {
  [[nodiscard]] static auto create(Memory* mem, Value fst, Value snd) -> ObjectPair*;

  auto destroy(Memory* mem) -> ObjectPair*;

  Object obj;
  Value  fst;
  Value  snd;
};

struct ObjectVectorNode {
  using Node = ObjectVectorNode;

  [[nodiscard]] static auto create(Memory* mem) -> Node*;

  auto destroy(Memory* mem) -> Node*;

  [[nodiscard]] auto clone(Gc* gc) const -> Node*;

  auto operator[](Usize idx) -> Value&;
  auto operator[](Usize idx) const -> const Value&;

  [[nodiscard]] auto operator==(const Node& other) const -> bool;

  Object                obj;
  std::array<Value, 32> children;
};

//> persistent bit-partitioned vector trie
struct ObjectVector {
  using Node = ObjectVectorNode;

  static constexpr U8  bits  = 5;
  static constexpr U32 width = U32{ 1 } << bits;
  static constexpr U32 mask  = width - 1;

  [[nodiscard]] static auto create(Memory* mem, U32 size = 0, U8 shift = 0, Node* root = nullptr, Node* tail = nullptr) -> ObjectVector*;

  auto destroy(Memory* mem) -> ObjectVector*;

  [[nodiscard]] auto tail_off() const -> U32;
  [[nodiscard]] auto tail_len() const -> U32;

  [[nodiscard]] static auto get_node(Node* root, U8 shift, U32 index) -> Node*;
  [[nodiscard]] static auto set_node(Gc* gc, const Node* node, U8 level, U32 index, Value value) -> Node*;
  [[nodiscard]] static auto new_path(Gc* gc, U8 level, Node* leaf) -> Node*;

  [[nodiscard]] auto get(U32 index) const -> std::optional<Value>;
  [[nodiscard]] auto set(Gc* gc, U32 index, Value value) const -> std::optional<ObjectVector*>;

  [[nodiscard]] auto push(Gc* gc, Value value) const -> ObjectVector*;
  [[nodiscard]] auto push_tail(Gc* gc, U8 level, const Node* parent, Node* leaf) const -> Node*;

  [[nodiscard]] auto pop(Gc* gc) const -> std::optional<ObjectVector*>;
  [[nodiscard]] auto pop_tail(Gc* gc, U8 level, const Node* parent) const -> Node*;

  [[nodiscard]] auto concat(Gc* gc, ObjectVector* other) -> ObjectVector*;

  template <typename Fn>
  auto for_each(Fn&& fn) const -> void;

  Object obj;
  U32    size;
  U8     shift;
  Node*  root;
  Node*  tail;  //> right most leaf, for constant time operation
};

struct ObjectHashNode {
  using Node = ObjectHashNode;

  static constexpr U8  bits  = 5;
  static constexpr U32 width = U32{ 1 } << bits;
  static constexpr U32 mask  = width - 1;

  struct Entry {
    Value key;
    Value val;
  };

  enum class Size : U8 { Zero, One, More };

  [[nodiscard]] static auto create(Memory* mem, U32 data_map, U32 node_map, Slice<Entry> entries, Slice<Node*> children) -> Node*;

  auto destroy(Memory* mem) -> Node*;

  [[nodiscard]] static auto bitpos(U32 hash, U8 shift) -> U32;
  [[nodiscard]] static auto index(U32 bitmap, U32 bitpos) -> U32;

  [[nodiscard]] static auto make_singleton(Gc* gc, U32 bit, Entry entry) -> Node*;
  [[nodiscard]] static auto make_collision(Gc* gc, Slice<Entry> entries) -> Node*;
  [[nodiscard]] static auto merge(Gc* gc, Entry fst, U32 fst_hash, Entry snd, U32 snd_hash, U8 shift) -> Node*;

  [[nodiscard]] auto is_child(U32 bit) const -> bool;
  [[nodiscard]] auto is_entry(U32 bit) const -> bool;
  [[nodiscard]] auto child_index(U32 bit) const -> U32;
  [[nodiscard]] auto entry_index(U32 bit) const -> U32;
  [[nodiscard]] auto arity() const -> U32;
  [[nodiscard]] auto size_predicate() const -> Size;

  [[nodiscard]] auto with_entry_inserted(Gc* gc, U32 bit, Entry entry) const -> Node*;
  [[nodiscard]] auto with_entry_updated(Gc* gc, U32 index, Value value) const -> Node*;
  [[nodiscard]] auto with_entry_removed(Gc* gc, U32 bit) const -> Node*;

  [[nodiscard]] auto with_child_updated(Gc* gc, U32 index, Node* child) const -> Node*;

  [[nodiscard]] auto to_child(Gc* gc, U32 bit, Node* child) const -> Node*;
  [[nodiscard]] auto to_entry(Gc* gc, U32 bit, Entry entry) const -> Node*;

  [[nodiscard]] auto operator==(const Node& other) const -> bool;

  Object       obj;
  U32          datamap;
  U32          nodemap;
  Slice<Entry> entries;
  Slice<Node*> children;
};

struct ObjectHash {
  using Node = ObjectHashNode;

  [[nodiscard]] static auto create(Memory* mem, U32 size = 0, Node* root = nullptr) -> ObjectHash*;

  auto destroy(Memory* mem) -> ObjectHash*;

  [[nodiscard]] auto lookup(Value key) const -> std::optional<Value>;
  [[nodiscard]] auto insert(Gc* gc, Value key, Value value) const -> ObjectHash*;
  [[nodiscard]] auto remove(Gc* gc, Value key) const -> ObjectHash*;

  template <typename Fn>
  auto for_each(Fn&& fn) const -> void;

  Object obj;
  U32    size;
  Node*  root;
};

struct ObjectString {
  [[nodiscard]] static auto create(Memory* mem, Str sv = {}) -> ObjectString*;

  auto destroy(Memory* mem) -> ObjectString*;

  [[nodiscard]] auto concat(Gc* gc, ObjectString* other) -> ObjectString*;

  Object      obj;
  U32         hash;
  Slice<char> data;
};

struct ObjectClosure {
  [[nodiscard]] static auto create(Memory* mem, const Proto* proto) -> ObjectClosure*;

  auto destroy(Memory* mem) -> ObjectClosure*;

  Object       obj;
  const Proto* proto;
  Slice<Value> upvals;
};

using NativeFn = std::move_only_function<RuntimeResult<Value>(Vm* vm, std::span<const Value> args)>;

struct ObjectNative {
  [[nodiscard]] static auto create(Memory* mem, ObjectString* name, U8 arity, NativeFn&& function) -> ObjectNative*;

  auto destroy(Memory* mem) -> ObjectNative*;

  Object        obj;
  ObjectString* name;
  U32           arity;
  NativeFn      function;
};

constexpr auto Object::to_value_type() const -> ValueType {
  switch (type) {
    case Type::Refcell:
      return ValueType::Refcell;
    case Type::Pair:
      return ValueType::Pair;
    case Type::Vector:
      return ValueType::Vector;
    case Type::VectorNode:
      return ValueType::VectorNode;
    case Type::Hash:
      return ValueType::Hash;
    case Type::HashNode:
      return ValueType::HashNode;
    case Type::String:
      return ValueType::String;
    case Type::Native:
      return ValueType::Native;
    case Type::Closure:
      return ValueType::Closure;
  }
}

template <typename T>
auto Value::from(T val) -> Value {
  if constexpr (std::same_as<T, std::nullptr_t>) {
    return null();
  }
  else if constexpr (std::same_as<T, bool>) {
    return Value{ .type = ValueType::Boolean, .as = { .boolean = val } };
  }
  else if constexpr (std::floating_point<T>) {
    return Value{ .type = ValueType::Real, .as = { .real = static_cast<F64>(val) } };
  }
  else if constexpr (std::integral<T>) {
    return Value{ .type = ValueType::Integer, .as = { .integer = static_cast<I64>(val) } };
  }
  else if constexpr (std::same_as<T, Object*>) {
    return val ? Value{ .type = val->to_value_type(), .as = { .object = val } } : null();
  }
  else if constexpr (IsObject<T>) {
    return val ? Value{ .type = val->obj.to_value_type(), .as = { .object = &val->obj } } : null();
  }
  else {
    static_assert(false, "cannot convert this type in Value::from");
  }
}

template <typename T>
  requires IsObject<T*>
auto Value::as_object() const -> T* {
  return reinterpret_cast<T*>(as.object);
}

constexpr auto Value::hash_mix(U32 hash) -> U32 {
  //> MurmurHash3 fmix32
  hash ^= hash >> 16;
  hash *= 0x85ebca6b;
  hash ^= hash >> 13;
  hash *= 0xc2b2ae35;
  hash ^= hash >> 16;
  return hash;
}

constexpr auto Value::hash_combine(U32 fst, U32 snd) -> U32 {
  //> I got this from boost::hash (through stack overflow)
  return fst ^ (snd + 0x9e3779b9 + (fst << 6) + (fst >> 2));
}

constexpr auto Value::hash_int(U64 key) -> U32 {
  //> XOR-fold, the golden ratio is here to skip the lo ^ hi == 0 when lo == hi
  auto lo = static_cast<U32>(key);
  auto hi = static_cast<U32>(key >> 32);
  return hash_mix(lo ^ hash_mix(hi + 0x9e3779b9));
}

constexpr auto Value::hash_str(Str sv) -> U32 {
  //> FNV-1a
  U32 hash = 0x811c9dc5;
  for (U8 byte : sv) {
    hash ^= byte;
    hash *= 0x01000193;
  }
  return hash_mix(hash);
}

template <typename Fn>
auto ObjectVector::for_each(Fn&& fn) const -> void {
  for (U32 idx = 0; idx < size; idx++) {
    fn(*get(idx));
  }
}

template <typename Fn>
auto ObjectHash::for_each(Fn&& fn) const -> void {
  auto walk = [&](this auto&& self, const Node* node) -> void {
    if (!node) {
      return;
    }
    for (const auto& entry : node->entries) {
      fn(entry);
    }
    for (const auto* child : node->children) {
      self(child);
    }
  };
  walk(root);
}

}  // namespace aloe::internal
