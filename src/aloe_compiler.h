#pragma once

#include "aloe_crate.h"
#include "aloe_file.h"
#include "aloe_utils.h"

namespace aloe::internal {

struct Vm;

[[nodiscard]] auto report(const Source& source, Str message, Span span, bool enable_color = true) -> String;
[[nodiscard]] auto compile(Vm* vm, Source& source) -> CompileResult<Crate>;

}  // namespace aloe::internal
