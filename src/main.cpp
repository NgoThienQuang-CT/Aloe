#include <print>

#include "aloe.h"

auto main(int argc, char** argv) -> int {
  switch (argc) {
    case 2: {
      auto vm = aloe::Vm::create();
      if (auto result = vm.load(argv[1]); !result) {
        std::println(stderr, "{}", result.error());
        return 1;
      }
      else {
        std::println("{}", aloe::value_to_string(*result));
        return 0;
      }
    }
    default:
      std::print(stderr, "usage: {} <script>", argv[0]);
      return 1;
  }
}
