#include <print>

#include "aloe.h"

namespace {

auto run(const aloe::Result<aloe::Value>& result) -> int {
  if (!result) {
    std::println(stderr, "{}", result.error());
    return 1;
  }
  std::println("{}", result->to_string());
  return 0;
}

}  // namespace

auto main(int argc, char** argv) -> int {
  switch (argc) {
    case 2: {
      auto vm = aloe::Vm{};
      return run(vm.load(argv[1]));
    }
    case 3: {
      if (aloe::Str{ argv[1] } == "-c") {
        auto vm = aloe::Vm{};
        return run(vm.eval(argv[2]));
      }
      [[fallthrough]];
    }
    default:
      std::println(stderr, "usage: {} <script> | -c <code>", argv[0]);
      return 1;
  }
}
