#include "aloe_table.h"

#include <algorithm>

namespace aloe::internal {

auto Entry::alive(ObjectString* key, Value val) -> Entry {
  return Entry{ .key = key, .val = val, .status = Status::Alive };
}

auto Entry::tombstone() -> Entry {
  return Entry{ .status = Status::Tombstone };
}

auto Table::deinit(Memory* mem) -> void {
  mem->release(entries);
  count = 0;
}

auto Table::rehash(Memory* mem) -> void {
  auto new_entries = mem->acquire<Entry>(entries.empty() ? 8 : entries.len * 2);
  std::ranges::fill(new_entries, Entry{});

  auto old_entries = std::exchange(entries, new_entries);

  Usize new_count = 0;
  for (const auto& entry : old_entries) {
    if (entry.status == Entry::Status::Alive) {
      auto* alive = locate(entry.key->hash, [&](const ObjectString* key) { return key == entry.key; });

      *alive = entry;
      new_count++;
    }
  }

  mem->release(old_entries);
  count = new_count;
}

auto Table::insert(Memory* mem, ObjectString* key, Value val) -> void {
  if ((count + 1) * 4 > entries.len * 3) {
    rehash(mem);
  }

  auto* entry = locate(key->hash, [&](const ObjectString* other) { return other == key; });
  switch (entry->status) {
    case Entry::Status::Empty:
      count++;
      *entry = Entry::alive(key, val);
      return;
    case Entry::Status::Alive:
      entry->val = val;
      return;
    case Entry::Status::Tombstone:
      *entry = Entry::alive(key, val);
      return;
  }
}

auto Table::remove(ObjectString* key) -> bool {
  if (entries.empty() or count == 0) {
    return false;
  }

  auto* entry = locate(key->hash, [&](const ObjectString* other) { return other == key; });
  if (entry and entry->status == Entry::Status::Alive) {
    *entry = Entry::tombstone();
    return true;
  }

  return false;
}

auto Table::remove_white() -> void {
  for (const auto& entry : entries) {
    if (entry.key and !entry.key->obj.is_marked) {
      remove(entry.key);
    }
  }
}

auto Table::lookup(Str sv, U32 hash) const -> const Entry* {
  if (count == 0) {
    return nullptr;
  }

  const auto* entry =
    locate(hash, [&](const ObjectString* key) { return key->hash == hash and Str{ key->data.ptr, key->data.len } == sv; });

  if (!entry or entry->status != Entry::Status::Alive) {
    return nullptr;
  }

  return entry;
}

auto Table::lookup(const ObjectString* string) const -> const Entry* {
  return lookup(Str{ string->data.ptr, string->data.len }, string->hash);
}

auto Table::begin() const -> const Entry* {
  return entries.begin();
}

auto Table::end() const -> const Entry* {
  return entries.end();
}

}  // namespace aloe::internal
