#pragma once

#include "aloe_memory.h"
#include "aloe_utils.h"
#include "aloe_value.h"

namespace aloe::internal {

struct Entry {
  enum class Status : U8 { Empty, Alive, Tombstone };

  [[nodiscard]] static auto alive(ObjectString* key, Value val) -> Entry;
  [[nodiscard]] static auto tombstone() -> Entry;

  ObjectString* key    = nullptr;
  Value         val    = Value::null();
  Status        status = Status::Empty;
};

class Table {
 public:
  auto deinit(Memory* mem) -> void;

  auto insert(Memory* mem, ObjectString* key, Value val = Value::null()) -> void;
  auto remove(ObjectString* key) -> bool;
  auto remove_white() -> void;

  [[nodiscard]] auto lookup(Str sv, U32 hash) const -> const Entry*;
  [[nodiscard]] auto lookup(const ObjectString* string) const -> const Entry*;

  [[nodiscard]] auto begin() const -> const Entry*;
  [[nodiscard]] auto end() const -> const Entry*;

 private:
  static constexpr auto index_maker(U32 hash, Usize len);

  auto rehash(Memory* mem) -> void;

  template <typename Self, std::predicate<const ObjectString*> Pred>
  auto locate(this Self&& table, U32 hash, Pred&& pred);

  Slice<Entry> entries = {};
  Usize        count   = 0;
};

// --- Table definitions ---

constexpr auto Table::index_maker(U32 hash, Usize len) {
  auto initial = hash & (len - 1);
  return [initial, len](Usize i) {
    return (initial + i) & (len - 1);
  };
}

template <typename Self, std::predicate<const ObjectString*> Pred>
auto Table::locate(this Self&& table, U32 hash, Pred&& pred) {
  using entry_t = decltype(&table.entries[0]);
  if (table.entries.empty()) {
    return entry_t{ nullptr };
  }

  auto index = index_maker(hash, table.entries.len);
  return [&](this auto&& self, Usize i = 0, entry_t acc = nullptr) {
    if (i >= table.entries.len) {
      return acc;
    }

    auto& entry = table.entries[index(i)];
    switch (entry.status) {
      case Entry::Status::Empty:
        return acc ?: &entry;
      case Entry::Status::Alive:
        return pred(entry.key) ? &entry : self(i + 1, acc);
      case Entry::Status::Tombstone:
        return self(i + 1, acc ?: &entry);
    }
  }();
}

}  // namespace aloe::internal
