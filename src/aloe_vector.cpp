#include "aloe_value.h"
#include "aloe_vm.h"

namespace aloe::internal {

auto ObjectVectorNode::create(Memory* mem) -> Node* {
  auto* node = mem->acquire<Node>();

  node->obj = { .type = Object::Type::VectorNode };
  node->children.fill(Value::null());

  return node;
}

auto ObjectVectorNode::destroy([[maybe_unused]] Memory* mem) -> Node* {
  return this;
}

auto ObjectVectorNode::clone(Gc* gc) const -> Node* {
  auto* node     = gc->create<Node>();
  node->children = children;
  return node;
}

auto ObjectVectorNode::operator[](Usize idx) -> Value& {
  return children[idx];
}

auto ObjectVectorNode::operator[](Usize idx) const -> const Value& {
  return children[idx];
}

auto ObjectVectorNode::operator==(const Node& other) const -> bool {
  return this == &other or children == other.children;
}

auto ObjectVector::create(Memory* mem, U32 size, U8 shift, Node* root, Node* tail) -> ObjectVector* {
  auto* vec = mem->acquire<ObjectVector>();

  vec->obj   = { .type = Object::Type::Vector };
  vec->size  = size;
  vec->shift = shift;
  vec->root  = root;
  vec->tail  = tail;

  return vec;
}

auto ObjectVector::destroy([[maybe_unused]] Memory* mem) -> ObjectVector* {
  return this;
}

//> round down to the nearest multiple of width
auto ObjectVector::tail_off() const -> U32 {
  return size < width ? 0 : (size - 1) & ~mask;
}

auto ObjectVector::tail_len() const -> U32 {
  return size - tail_off();
}

auto ObjectVector::get_node(Node* root, U8 shift, U32 index) -> Node* {
  auto* node = root;
  for (auto level = shift; level > 0; level -= bits) {
    node = (*node)[(index >> level) & mask].as_object<Node>();
  }
  return node;
}

auto ObjectVector::set_node(Gc* gc, const Node* node, U8 level, U32 index, Value value) -> Node* {
  auto* result = node->clone(gc);

  if (level == 0) {
    (*result)[index & mask] = value;
  }
  else {
    auto sub_index       = (index >> level) & mask;
    (*result)[sub_index] = Value::from(set_node(gc, (*node)[sub_index].as_object<Node>(), level - bits, index, value));
  }
  return result;
}

auto ObjectVector::new_path(Gc* gc, U8 level, Node* leaf) -> Node* {
  if (level == 0) {
    return leaf;
  }

  auto* result = gc->create<Node>();
  (*result)[0] = Value::from(new_path(gc, level - bits, leaf));
  return result;
}

auto ObjectVector::get(U32 index) const -> std::optional<Value> {
  if (index >= size) {
    return std::nullopt;
  }

  if (index >= tail_off()) {
    return (*tail)[index & mask];
  }

  return (*get_node(root, shift, index))[index & mask];
}

auto ObjectVector::set(Gc* gc, U32 index, Value value) const -> std::optional<ObjectVector*> {
  if (index >= size) {
    return std::nullopt;
  }

  if (index >= tail_off()) {
    auto* new_tail = tail->clone(gc);

    (*new_tail)[index & mask] = value;
    return gc->create<ObjectVector>(size, shift, root, new_tail);
  }

  auto* new_root = set_node(gc, root, shift, index, value);
  return gc->create<ObjectVector>(size, shift, new_root, tail);
}

auto ObjectVector::push(Gc* gc, Value value) const -> ObjectVector* {
  //> tail is not full
  if (tail_len() < width) {
    auto* new_tail = gc->create<Node>();
    if (tail) {
      new_tail->children = tail->children;
    }

    (*new_tail)[size & mask] = value;
    return gc->create<ObjectVector>(size + 1, shift, root, new_tail);
  }

  //> tail is full, push to tree
  auto* new_tail = gc->create<Node>();
  (*new_tail)[0] = value;

  //> first tail push, root is leaf
  if (!root) {
    return gc->create<ObjectVector>(size + 1, 0, tail, new_tail);
  }

  //> root overflow, go up a level
  if ((Usize{ size } >> bits) > (Usize{ 1 } << shift)) {
    auto* new_root = gc->create<Node>();
    (*new_root)[0] = Value::from(root);
    (*new_root)[1] = Value::from(new_path(gc, shift, tail));
    return gc->create<ObjectVector>(size + 1, shift + bits, new_root, new_tail);
  }

  //> tail push to root
  auto* new_root = push_tail(gc, shift, root, tail);
  return gc->create<ObjectVector>(size + 1, shift, new_root, new_tail);
}

auto ObjectVector::push_tail(Gc* gc, U8 level, const Node* parent, Node* leaf) const -> Node* {
  auto sub_index = ((size - 1) >> level) & mask;

  auto* new_node = parent->clone(gc);

  //> parent is leaf (level = 0) -> insert node
  if (level == bits) {
    (*new_node)[sub_index] = Value::from(leaf);
  }
  //> parent is internal and has child here -> push as grand child, lower the level
  else if (auto& child = (*parent)[sub_index]; child.type == ValueType::VectorNode) {
    (*new_node)[sub_index] = Value::from(push_tail(gc, level - bits, child.as_object<Node>(), leaf));
  }
  //> new child for parent
  else {
    (*new_node)[sub_index] = Value::from(new_path(gc, level - bits, leaf));
  }

  return new_node;
}

auto ObjectVector::pop(Gc* gc) const -> std::optional<ObjectVector*> {
  switch (size) {
    case 0:
      return std::nullopt;
    case 1:
      return gc->create<ObjectVector>();
    default:
      switch (tail_len()) {
        case 1: {
          //> pull the right most leaf to be the new tail
          auto* new_tail = get_node(root, shift, size - 2);
          //> root is leaf
          if (shift == 0) {
            return gc->create<ObjectVector>(size - 1, 0, nullptr, new_tail);
          }

          auto* new_root = pop_tail(gc, shift, root);

          //> root deletion (1 -> 1 -> n => 1 -> n)
          if (shift > 0 and new_root and (*new_root)[1].type != ValueType::VectorNode) {
            new_root = (*new_root)[0].as_object<Node>();
            return gc->create<ObjectVector>(size - 1, shift - bits, new_root, new_tail);
          }

          return gc->create<ObjectVector>(size - 1, shift, new_root, new_tail);
        }
        default: {
          auto* new_tail = tail->clone(gc);

          (*new_tail)[(size - 1) & mask] = Value::null();
          return gc->create<ObjectVector>(size - 1, shift, root, new_tail);
        }
      }
  }
}

auto ObjectVector::pop_tail(Gc* gc, U8 level, const Node* parent) const -> Node* {
  auto sub_index = ((size - 2) >> level) & mask;
  //> internal node
  if (level > bits) {
    auto* child = pop_tail(gc, level - bits, (*parent)[sub_index].as_object<Node>());

    // if remove child make this node empty, discard this node
    if (!child and sub_index == 0) {
      return nullptr;
    }

    auto* new_node         = parent->clone(gc);
    (*new_node)[sub_index] = Value::from(child);
    return new_node;
  }
  //> leaf node and empty -> discard
  else if (sub_index == 0) {
    return nullptr;
  }
  else {
    auto* new_node         = parent->clone(gc);
    (*new_node)[sub_index] = Value::null();
    return new_node;
  }
}

auto ObjectVector::concat(Gc* gc, ObjectVector* other) -> ObjectVector* {
  if (size == 0) {
    return other;
  }
  if (other->size == 0) {
    return this;
  }

  auto* result = this;
  for (U32 idx = 0; idx < other->size; idx++) {
    result = result->push(gc, *other->get(idx));
  }
  return result;
}

}  // namespace aloe::internal
