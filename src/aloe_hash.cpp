#include <algorithm>

#include "aloe_value.h"
#include "aloe_vm.h"

namespace aloe::internal {

auto ObjectHashNode::create(Memory* mem, U32 data_map, U32 node_map, Slice<Entry> entries, Slice<Node*> children) -> Node* {
  auto* node = mem->acquire<ObjectHashNode>();

  node->obj      = { .type = Object::Type::HashNode };
  node->datamap  = data_map;
  node->nodemap  = node_map;
  node->entries  = entries;
  node->children = children;

  return node;
}

auto ObjectHashNode::destroy(Memory* mem) -> Node* {
  mem->release(entries);
  mem->release(children);
  return this;
}

//> modulo 32 then shift to the pos
//> absolute position, hash in the bitmap
auto ObjectHashNode::bitpos(U32 hash, U8 shift) -> U32 {
  return U32{ 1 } << ((hash >> shift) & mask);
}

//> relative position, index in entries or children
auto ObjectHashNode::index(U32 bitmap, U32 bitpos) -> U32 {
  return std::popcount(bitmap & (bitpos - 1));
}

auto ObjectHashNode::make_singleton(Gc* gc, U32 bit, Entry entry) -> Node* {
  return gc->create<Node>(bit, 0, gc->mem.insert_at<Entry>({}, 0, entry), Slice<Node*>{});
}

auto ObjectHashNode::make_collision(Gc* gc, Slice<Entry> entries) -> Node* {
  //> collision mean same hash, so the datamap is pointless here
  //> is always leaf; takes ownership of entries
  return gc->create<Node>(0, 0, entries, Slice<Node*>{});
}

auto ObjectHashNode::merge(Gc* gc, Entry fst, U32 fst_hash, Entry snd, U32 snd_hash, U8 shift) -> Node* {
  //> hash is the same, push down to a new collision node
  if (shift >= 32) {
    auto entries = gc->mem.acquire<Entry>(2);
    entries[0]   = fst;
    entries[1]   = snd;
    return make_collision(gc, entries);
  }

  auto fst_bit = bitpos(fst_hash, shift);
  auto snd_bit = bitpos(snd_hash, shift);
  //> make new trie node if bit collide
  if (fst_bit == snd_bit) {
    auto children = gc->mem.acquire<Node*>(1);
    children[0]   = merge(gc, fst, fst_hash, snd, snd_hash, shift + bits);
    return gc->create<Node>(0, fst_bit, Slice<Entry>{}, children);
  }

  auto entries = gc->mem.acquire<Entry>(2);
  if (fst_bit < snd_bit) {
    entries[0] = fst;
    entries[1] = snd;
  }
  else {
    entries[0] = snd;
    entries[1] = fst;
  }

  return gc->create<Node>(fst_bit | snd_bit, 0, entries, Slice<Node*>{});
}

auto ObjectHashNode::is_entry(U32 bit) const -> bool {
  return (datamap & bit) != 0;
}

auto ObjectHashNode::is_child(U32 bit) const -> bool {
  return (nodemap & bit) != 0;
}

auto ObjectHashNode::entry_index(U32 bit) const -> U32 {
  return index(datamap, bit);
}

auto ObjectHashNode::child_index(U32 bit) const -> U32 {
  return index(nodemap, bit);
}

auto ObjectHashNode::arity() const -> U32 {
  return entries.len + children.len;
}

auto ObjectHashNode::size_predicate() const -> Size {
  return children.len != 0 ? Size::More  //>
    : entries.len == 0     ? Size::Zero
    : entries.len == 1     ? Size::One
                           : Size::More;
}

auto ObjectHashNode::with_entry_inserted(Gc* gc, U32 bit, Entry entry) const -> Node* {
  auto index       = entry_index(bit);
  auto new_entries = gc->mem.insert_at(entries, index, entry);
  return gc->create<Node>(datamap | bit, nodemap, new_entries, gc->mem.clone(children));
}

auto ObjectHashNode::with_entry_updated(Gc* gc, U32 index, Value value) const -> Node* {
  auto new_entries       = gc->mem.clone(entries);
  new_entries[index].val = value;
  return gc->create<Node>(datamap, nodemap, new_entries, gc->mem.clone(children));
}

auto ObjectHashNode::with_entry_removed(Gc* gc, U32 bit) const -> Node* {
  auto index       = entry_index(bit);
  auto new_entries = gc->mem.remove_at(entries, index);
  return gc->create<Node>(datamap & ~bit, nodemap, new_entries, gc->mem.clone(children));
}

auto ObjectHashNode::with_child_updated(Gc* gc, U32 index, Node* child) const -> Node* {
  auto new_children   = gc->mem.clone(children);
  new_children[index] = child;
  return gc->create<Node>(datamap, nodemap, gc->mem.clone(entries), new_children);
}

auto ObjectHashNode::to_entry(Gc* gc, U32 bit, Entry entry) const -> Node* {
  auto new_entries  = gc->mem.insert_at(entries, entry_index(bit), entry);
  auto new_children = gc->mem.remove_at(children, child_index(bit));
  return gc->create<Node>(datamap | bit, nodemap & ~bit, new_entries, new_children);
}

auto ObjectHashNode::to_child(Gc* gc, U32 bit, Node* child) const -> Node* {
  auto new_entries  = gc->mem.remove_at(entries, entry_index(bit));
  auto new_children = gc->mem.insert_at(children, child_index(bit), child);
  return gc->create<Node>(datamap & ~bit, nodemap | bit, new_entries, new_children);
}

auto ObjectHashNode::operator==(const Node& other) const -> bool {
  if (this == &other) {
    return true;
  }
  if (datamap != other.datamap or nodemap != other.nodemap) {
    return false;
  }
  if (entries.len != other.entries.len or children.len != other.children.len) {
    return false;
  }

  //> collision node
  if (datamap == 0 and nodemap == 0) {
    return std::ranges::all_of(entries, [&](const Entry& entry) {
      if (const auto* it = std::ranges::find(other.entries, entry.key, &Entry::key); it != other.entries.end()) {
        return it->val == entry.val;
      }
      return false;
    });
  }

  //> normal node
  for (Usize idx = 0; idx < entries.len; idx++) {
    if (entries[idx].key != other.entries[idx].key or entries[idx].val != other.entries[idx].val) {
      return false;
    }
  }

  for (Usize idx = 0; idx < children.len; idx++) {
    if (*children[idx] != *other.children[idx]) {
      return false;
    }
  }

  return true;
}

auto ObjectHash::create(Memory* mem, U32 size, Node* root) -> ObjectHash* {
  auto* hash = mem->acquire<ObjectHash>();

  hash->obj  = { .type = Object::Type::Hash };
  hash->size = size;
  hash->root = root;

  return hash;
}

auto ObjectHash::destroy([[maybe_unused]] Memory* mem) -> ObjectHash* {
  return this;
}

auto ObjectHash::lookup(Value key) const -> std::optional<Value> {
  auto hash = key.hash();

  auto walk = [&](this auto&& self, const Node* node, U8 shift) -> std::optional<Value> {
    if (!node) {
      return std::nullopt;
    }

    // reach the collision (or leaf) node
    if (shift >= Node::width) {
      if (const auto* it = std::ranges::find(node->entries, key, &Node::Entry::key); it != node->entries.end()) {
        return it->val;
      }
      return std::nullopt;
    }

    auto bit = Node::bitpos(hash, shift);
    // reach the leaf
    if (node->is_entry(bit)) {
      if (const auto& entry = node->entries[node->entry_index(bit)]; entry.key == key) {
        return entry.val;
      }
      return std::nullopt;
    }

    if (node->is_child(bit)) {
      return self(node->children[node->child_index(bit)], shift + Node::bits);
    }

    return std::nullopt;
  };

  return walk(root, 0);
}

auto ObjectHash::insert(Gc* gc, Value key, Value value) const -> ObjectHash* {
  auto hash = key.hash();

  auto walk = [&](this auto&& self, const Node* node, U8 shift) -> std::pair<bool, Node*> {
    if (!node) {
      return { true, Node::make_singleton(gc, Node::bitpos(hash, shift), { .key = key, .val = value }) };
    }

    //> reach then hash collision
    if (shift >= Node::width) {
      if (const auto* it = std::ranges::find(node->entries, key, &Node::Entry::key); it != node->entries.end()) {
        auto index = static_cast<U32>(std::distance(node->entries.begin(), it));
        return { false, node->with_entry_updated(gc, index, value) };
      }

      auto new_entries = gc->mem.insert_at(node->entries, node->entries.len, { .key = key, .val = value });
      return { true, Node::make_collision(gc, new_entries) };
    }

    auto bit = Node::bitpos(hash, shift);

    //> is leaf node
    if (node->is_entry(bit)) {
      auto index    = node->entry_index(bit);
      auto existing = node->entries[index];
      if (existing.key == key) {
        return { false, node->with_entry_updated(gc, index, value) };
      }

      //> collision, insert into a new hash node
      auto child = Node::merge(gc, existing, existing.key.hash(), { .key = key, .val = value }, hash, shift + Node::bits);
      return { true, node->to_child(gc, bit, child) };
    }

    //> is internal node
    if (node->is_child(bit)) {
      auto index             = node->child_index(bit);
      auto [inserted, child] = self(node->children[index], shift + Node::bits);
      return { inserted, node->with_child_updated(gc, index, child) };
    }

    //> there is nothing at this pos
    return { true, node->with_entry_inserted(gc, bit, { .key = key, .val = value }) };
  };

  auto [inserted, new_root] = walk(root, 0);
  return gc->create<ObjectHash>(!inserted ? size : size + 1, new_root);
}

auto ObjectHash::remove(Gc* gc, Value key) const -> ObjectHash* {
  auto hash = key.hash();

  auto walk = [&](this auto&& self, Node* node, U8 shift) -> std::pair<bool, Node*> {
    if (!node) {
      return { false, nullptr };
    }

    //> normal node
    if (shift < Node::width) {
      auto bit = Node::bitpos(hash, shift);

      //> leaf node
      if (node->is_entry(bit)) {
        if (node->entries[node->entry_index(bit)].key != key) {
          goto key_not_found;
        }

        //> empty the node
        if (node->arity() == 1) {
          return { true, nullptr };
        }

        return { true, node->with_entry_removed(gc, bit) };
      }

      //> internal node
      if (node->is_child(bit)) {
        auto index            = node->child_index(bit);
        auto [removed, child] = self(node->children[index], shift + Node::bits);
        if (!removed) {
          goto key_not_found;
        }

        //> remove redundant branch
        if (child->size_predicate() == Node::Size::One) {
          if (node->arity() == 1) {
            return { true, child };
          }

          return { true, node->to_entry(gc, bit, child->entries[0]) };
        }

        return { true, node->with_child_updated(gc, index, child) };
      }
    }
    //> hash collision node
    else if (auto* it = std::ranges::find(node->entries, key, &Node::Entry::key); it != node->entries.end()) {
      auto index       = static_cast<U32>(std::distance(node->entries.begin(), it));
      auto new_entries = gc->mem.remove_at(node->entries, index);

      //> you cannot be collide if you are the only one
      if (new_entries.len == 1) {
        auto entry = new_entries[0];
        gc->mem.release(new_entries);
        return { true, Node::make_singleton(gc, 0, entry) };
      }

      return { true, Node::make_collision(gc, new_entries) };
    }

  key_not_found:
    return { false, node };
  };

  auto [removed, new_root] = walk(root, 0);
  if (!removed) {
    return gc->create<ObjectHash>(size, root);
  }

  auto new_size = size - 1;
  if (new_size == 1) {
    auto entry = new_root->entries[0];
    new_root   = Node::make_singleton(gc, Node::bitpos(entry.key.hash(), 0), entry);
  }

  return gc->create<ObjectHash>(new_size, new_root);
}

}  // namespace aloe::internal
