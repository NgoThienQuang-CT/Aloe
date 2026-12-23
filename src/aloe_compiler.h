#pragma once

#include "aloe_crate.h"
#include "aloe_file.h"
#include "aloe_utils.h"

namespace aloe::internal {

struct Vm;

[[nodiscard]] auto compile(Vm* vm, Source source) -> RuntimeResult<Crate>;

}  // namespace aloe::internal
