#pragma once

#include <cmath>

#include "aloe_value.h"

namespace aloe::internal {

using NumResult = std::expected<Value, const char*>;
using NumErr    = std::unexpected<const char*>;

namespace detail {

[[nodiscard]] constexpr auto check_finite(F64 z) -> NumResult {
  if (!std::isfinite(z)) [[unlikely]] {
    return NumErr("numeric overflow");
  }
  return Value::from(z);
}

}  // namespace detail

[[nodiscard]] constexpr auto int_add(I64 a, I64 b) -> NumResult {
  I64 z = 0;
  if (__builtin_add_overflow(a, b, &z)) [[unlikely]] {
    return NumErr("integer overflow");
  }
  return Value::from(z);
}

[[nodiscard]] constexpr auto int_sub(I64 a, I64 b) -> NumResult {
  I64 z = 0;
  if (__builtin_sub_overflow(a, b, &z)) [[unlikely]] {
    return NumErr("integer overflow");
  }
  return Value::from(z);
}

[[nodiscard]] constexpr auto int_mul(I64 a, I64 b) -> NumResult {
  I64 z = 0;
  if (__builtin_mul_overflow(a, b, &z)) [[unlikely]] {
    return NumErr("integer overflow");
  }
  return Value::from(z);
}

[[nodiscard]] constexpr auto int_div(I64 a, I64 b) -> NumResult {
  if (b == 0) [[unlikely]] {
    return NumErr("division by zero");
  }
  if (a == std::numeric_limits<I64>::min() and b == -1) [[unlikely]] {
    return NumErr("integer overflow");
  }
  return Value::from(a / b);
}

[[nodiscard]] constexpr auto int_mod(I64 a, I64 b) -> NumResult {
  if (b == 0) [[unlikely]] {
    return NumErr("division by zero");
  }
  if (a == std::numeric_limits<I64>::min() and b == -1) [[unlikely]] {
    return NumErr("integer overflow");
  }
  return Value::from(a % b);
}

[[nodiscard]] constexpr auto int_neg(I64 a) -> NumResult {
  if (a == std::numeric_limits<I64>::min()) [[unlikely]] {
    return NumErr("integer overflow");
  }
  return Value::from(-a);
}

[[nodiscard]] constexpr auto real_add(F64 a, F64 b) -> NumResult {
  return detail::check_finite(a + b);
}

[[nodiscard]] constexpr auto real_sub(F64 a, F64 b) -> NumResult {
  return detail::check_finite(a - b);
}

[[nodiscard]] constexpr auto real_mul(F64 a, F64 b) -> NumResult {
  return detail::check_finite(a * b);
}

[[nodiscard]] constexpr auto real_div(F64 a, F64 b) -> NumResult {
  if (b == 0.0) [[unlikely]] {
    return NumErr("division by zero");
  }
  return detail::check_finite(a / b);
}

[[nodiscard]] constexpr auto real_mod(F64 a, F64 b) -> NumResult {
  if (b == 0.0) [[unlikely]] {
    return NumErr("division by zero");
  }
  return detail::check_finite(std::fmod(a, b));
}

[[nodiscard]] constexpr auto int_lss(I64 a, I64 b) -> NumResult {
  return Value::from(a < b);
}

[[nodiscard]] constexpr auto int_leq(I64 a, I64 b) -> NumResult {
  return Value::from(a <= b);
}

[[nodiscard]] constexpr auto real_lss(long double a, long double b) -> NumResult {
  return Value::from(a < b);
}

[[nodiscard]] constexpr auto real_leq(long double a, long double b) -> NumResult {
  return Value::from(a <= b);
}

}  // namespace aloe::internal
