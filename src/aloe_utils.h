#pragma once

#include <cmath>

#include "aloe_common.h"

namespace aloe::internal {

struct Span;

using Unit = std::monostate;

using U8    = std::uint8_t;
using U16   = std::uint16_t;
using U32   = std::uint32_t;
using U64   = std::uint64_t;
using Usize = std::size_t;

using I8    = std::int8_t;
using I16   = std::int16_t;
using I32   = std::int32_t;
using I64   = std::int64_t;
using Isize = std::ptrdiff_t;

using F64 = double;

[[nodiscard]] constexpr auto is_integer(F64 val) -> bool {
  if (!std::isfinite(val)) {
    return false;
  }

  constexpr auto max_exact = static_cast<F64>(I64{ 1 } << (std::numeric_limits<F64>::digits - 1));
  if (val >= max_exact or val <= -max_exact) {
    return true;
  }

  return static_cast<F64>(static_cast<I64>(val)) == val;
}

using Str    = std::string_view;
using String = std::string;

template <typename T>
using Vec = std::vector<T>;

template <typename T>
using CompileResult = std::expected<T, std::pair<String, Span>>;
using CompileErr    = std::unexpected<std::pair<String, Span>>;

template <typename T>
using RuntimeResult = std::expected<T, String>;
using RuntimeErr    = std::unexpected<String>;

// clang-format off
template <class... Ts>
struct Overload : Ts... { using Ts::operator()...; };
// clang-format on

}  // namespace aloe::internal

#define _concat_impl(a, b) a##b
#define _concat(a, b)      _concat_impl(a, b)
#define unwrap(expr)                                                      \
  ({                                                                      \
    auto _concat(_res, __LINE__) = (expr);                                \
    if (!_concat(_res, __LINE__)) [[unlikely]] {                          \
      return std::unexpected(std::move(_concat(_res, __LINE__).error())); \
    }                                                                     \
    std::move(*_concat(_res, __LINE__));                                  \
  })
