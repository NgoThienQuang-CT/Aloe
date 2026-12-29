#include <boost/ut.hpp>

auto main() -> int {
  return boost::ut::cfg<>.run({ .report_errors = true }) ? 1 : 0;
}
