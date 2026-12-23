#include "aloe_memory.h"

#include <cstdlib>
#include <cstring>

namespace aloe::internal {

auto Memory::reallocate(void* old_ptr, Usize old_size, Usize new_size) -> void* {
  void* new_ptr = nullptr;
  if (new_size == 0) {
    std::free(old_ptr);
    goto done;
  }

  if (new_ptr = std::realloc(old_ptr, new_size); !new_ptr) {
    std::abort();
  }

  if (new_size > old_size) {
    std::memset(static_cast<char*>(new_ptr) + old_size, 0, new_size - old_size);
  }

done:
  bytes_allocated += new_size - old_size;
  return new_ptr;
}

auto Memory::allocated() const -> Usize {
  return bytes_allocated;
}

}  // namespace aloe::internal
