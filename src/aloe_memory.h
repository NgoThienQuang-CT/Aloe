#pragma once

#include <cstdlib>
#include <cstring>
#include <format>
#include <type_traits>

#include "aloe_utils.h"

namespace aloe::internal {

template <typename T>
  requires std::is_trivially_copyable_v<T>
struct Slice {
  operator Str() const
    requires std::same_as<std::remove_const_t<T>, char>;

  auto operator[](Usize idx) -> T&;
  auto operator[](Usize idx) const -> const T&;

  auto begin() -> T*;
  auto begin() const -> const T*;
  auto end() -> T*;
  auto end() const -> const T*;

  auto empty() const -> bool;

  T*    ptr = nullptr;
  Usize len = 0;
};

}  // namespace aloe::internal

template <>
struct std::formatter<aloe::internal::Slice<char>> : std::formatter<aloe::internal::Str> {
  auto format(const aloe::internal::Slice<char>& str, std::format_context& ctx) const -> std::format_context::iterator;
};

namespace aloe::internal {

class Memory {
 public:
  template <typename T>
  auto resize(Slice<T>& slice, Usize new_count) -> void;

  template <typename T>
  [[nodiscard]] auto own_slice(std::span<const T> src) -> Slice<T>;

  template <typename T>
  [[nodiscard]] auto clone(Slice<T> src) -> Slice<T>;

  template <typename T>
  [[nodiscard]] auto insert_at(Slice<T> src, Usize idx, const T& val) -> Slice<T>;

  template <typename T>
  [[nodiscard]] auto remove_at(Slice<T> src, Usize idx) -> Slice<T>;

  template <typename T>
  [[nodiscard]] auto acquire(Usize count) -> Slice<T>;

  template <typename T>
  [[gnu::returns_nonnull]] [[nodiscard]] auto acquire() -> T*;

  template <typename T>
  auto release(Slice<T>& slice) -> void;

  template <typename T>
  auto release(T* ptr) -> void;

  auto               reallocate(void* old_ptr, Usize old_size, Usize new_size) -> void*;
  [[nodiscard]] auto allocated() const -> Usize;

 private:
  Usize bytes_allocated = 0;
};

template <typename T>
struct Allocator {
  using value_type = T;

  Allocator(Memory* mem) noexcept;

  template <typename U>
  Allocator(const Allocator<U>& other) noexcept;

  [[nodiscard]] auto allocate(Usize count) -> T*;
  auto               deallocate(T* ptr, Usize count) noexcept -> void;

  template <typename U>
  auto operator==(const Allocator<U>& other) const noexcept -> bool;

  Memory* mem = nullptr;
};

template <typename T>
using array = std::vector<T, Allocator<T>>;

template <typename T>
  requires std::is_trivially_copyable_v<T>
Slice<T>::operator Str() const
  requires std::same_as<std::remove_const_t<T>, char>
{
  return { ptr, len };
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
auto Slice<T>::operator[](Usize idx) -> T& {
  return ptr[idx];
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
auto Slice<T>::operator[](Usize idx) const -> const T& {
  return ptr[idx];
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
auto Slice<T>::begin() -> T* {
  return ptr;
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
auto Slice<T>::begin() const -> const T* {
  return ptr;
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
auto Slice<T>::end() -> T* {
  return ptr ? ptr + len : nullptr;
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
auto Slice<T>::end() const -> const T* {
  return ptr ? ptr + len : nullptr;
}

template <typename T>
  requires std::is_trivially_copyable_v<T>
auto Slice<T>::empty() const -> bool {
  return len == 0;
}

}  // namespace aloe::internal

inline auto std::formatter<aloe::internal::Slice<char>>::format(const aloe::internal::Slice<char>& str, std::format_context& ctx) const
  -> std::format_context::iterator {
  return std::formatter<aloe::internal::Str>::format(aloe::internal::Str{ str }, ctx);
}

namespace aloe::internal {

template <typename T>
auto Memory::resize(Slice<T>& slice, Usize new_count) -> void {
  if (slice.empty()) {
    slice = acquire<T>(new_count);
    return;
  }

  if (new_count == slice.len) {
    return;
  }

  if (new_count == 0) {
    release(slice);
    return;
  }

  if (new_count >= std::numeric_limits<Usize>::max() / sizeof(T)) {
    std::abort();
  }

  if (new_count < slice.len) {
    if constexpr (requires(T& val) { val.deinit(this); }) {
      for (Usize idx = new_count; idx < slice.len; idx++) {
        slice[idx].deinit(this);
      }
    }
  }

  slice = {
    .ptr = static_cast<T*>(reallocate(slice.ptr, slice.len * sizeof(T), new_count * sizeof(T))),
    .len = new_count,
  };
}

template <typename T>
auto Memory::own_slice(std::span<const T> src) -> Slice<T> {
  auto dst = acquire<T>(src.size());
  if (!dst.empty()) {
    std::memcpy(dst.ptr, src.data(), src.size_bytes());
  }
  return dst;
}

template <typename T>
auto Memory::clone(Slice<T> src) -> Slice<T> {
  return own_slice(std::span<const T>{ src.ptr, src.len });
}

template <typename T>
auto Memory::insert_at(Slice<T> src, Usize idx, const T& val) -> Slice<T> {
  auto dst = acquire<T>(src.len + 1);
  if (idx > 0) {
    std::memcpy(dst.ptr, src.ptr, idx * sizeof(T));
  }
  dst[idx] = val;
  if (idx < src.len) {
    std::memcpy(dst.ptr + idx + 1, src.ptr + idx, (src.len - idx) * sizeof(T));
  }
  return dst;
}

template <typename T>
auto Memory::remove_at(Slice<T> src, Usize idx) -> Slice<T> {
  auto dst = acquire<T>(src.len - 1);
  if (idx > 0) {
    std::memcpy(dst.ptr, src.ptr, idx * sizeof(T));
  }
  if (idx + 1 < src.len) {
    std::memcpy(dst.ptr + idx, src.ptr + idx + 1, (src.len - idx - 1) * sizeof(T));
  }
  return dst;
}

template <typename T>
auto Memory::acquire(Usize count) -> Slice<T> {
  if (count == 0) {
    return Slice<T>{};
  }

  if (count >= std::numeric_limits<Usize>::max() / sizeof(T)) {
    std::abort();
  }

  return Slice<T>{
    .ptr = static_cast<T*>(reallocate(nullptr, 0, count * sizeof(T))),
    .len = count,
  };
}

template <typename T>
auto Memory::acquire() -> T* {
  return static_cast<T*>(reallocate(nullptr, 0, sizeof(T)));
}

template <typename T>
auto Memory::release(Slice<T>& slice) -> void {
  if (!slice.empty()) {
    if constexpr (requires(T& val) { val.deinit(this); }) {
      for (auto& elt : slice) {
        elt.deinit(this);
      }
    }

    reallocate(slice.ptr, sizeof(T) * slice.len, 0);
  }

  slice = {};
}

template <typename T>
auto Memory::release(T* ptr) -> void {
  if (ptr) {
    if constexpr (requires(T& val) { val.deinit(this); }) {
      ptr->deinit(this);
    }
    reallocate(ptr, sizeof(T), 0);
  }
}

template <typename T>
Allocator<T>::Allocator(Memory* mem) noexcept : mem(mem) {}

template <typename T>
template <typename U>
Allocator<T>::Allocator(const Allocator<U>& other) noexcept : mem(other.mem) {}

template <typename T>
auto Allocator<T>::allocate(Usize count) -> T* {
  if (count > std::numeric_limits<Usize>::max() / sizeof(T)) {
    std::abort();
  }
  return static_cast<T*>(mem->reallocate(nullptr, 0, count * sizeof(T)));
}

template <typename T>
auto Allocator<T>::deallocate(T* ptr, Usize count) noexcept -> void {
  mem->reallocate(ptr, count * sizeof(T), 0);
}

template <typename T>
template <typename U>
auto Allocator<T>::operator==(const Allocator<U>& other) const noexcept -> bool {
  return mem == other.mem;
}

}  // namespace aloe::internal
