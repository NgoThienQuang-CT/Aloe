#pragma once

namespace aloe::internal {

inline constexpr bool debug_gc{
#ifdef ALOE_DBG_GC
  true
#else
  false
#endif
};

inline constexpr bool trace_vm{
#ifdef ALOE_TRACE_VM
  true
#else
  false
#endif
};

inline constexpr bool ovrld_gc{
#ifdef ALOE_OVRLD_GC
  true
#else
  false
#endif
};

}  // namespace aloe::internal
