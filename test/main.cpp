#include <algorithm>
#include <boost/ut.hpp>
#include <filesystem>
#include <format>
#include <fstream>
#include <optional>
#include <ranges>
#include <span>
#include <system_error>
#include <vector>

#include "aloe.h"

namespace fs     = std::filesystem;
namespace ranges = std::ranges;
namespace views  = std::views;
namespace ut     = boost::ut;

namespace {

struct ExpectSpec {
  std::optional<aloe::String> value = std::nullopt;
  std::optional<aloe::String> error = std::nullopt;
  std::vector<aloe::String>   out   = {};

  [[nodiscard]] auto empty() const -> bool {
    return !value and !error and out.empty();
  }
};

auto trim_ws(aloe::Str sv) -> aloe::Str {
  constexpr auto is_ws = [](char ch) {
    return ch == ' ' or ch == '\t' or ch == '\r';
  };
  auto first = ranges::find_if_not(sv, is_ws);
  auto last  = ranges::find_if_not(sv | views::reverse, is_ws).base();
  return first < last ? aloe::Str{ first, last } : aloe::Str{};
}

auto parse_spec(const fs::path& path) -> ExpectSpec {
  ExpectSpec    spec{};
  std::ifstream file(path);
  aloe::String  line;

  while (std::getline(file, line)) {
    auto pos = line.find("//");
    if (pos == aloe::String::npos) {
      continue;
    }

    auto comment = trim_ws(aloe::Str{ line }.substr(pos + 2));
    if (comment.starts_with("expect:")) {
      spec.value = aloe::String{ trim_ws(comment.substr(7)) };
    }
    else if (comment.starts_with("expect error:")) {
      spec.error = aloe::String{ trim_ws(comment.substr(13)) };
    }
    else if (comment.starts_with("expect out:")) {
      spec.out.emplace_back(trim_ws(comment.substr(11)));
    }
  }

  return spec;
}

auto bind_natives(aloe::Vm& vm, std::vector<aloe::String>& out) -> void {
  vm.define("test_print", 1, [&out](aloe::State*, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
    out.push_back(aloe::value_to_string(args[0]));
    return aloe::value_null();
  });

  vm.define("test_add2", 2, [](aloe::State*, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::Integer, aloe::Type::Integer).transform([&](aloe::Unit) {
      return aloe::value_integer(aloe::value_as<aloe::I64>(args[0]) + aloe::value_as<aloe::I64>(args[1]));
    });
  });

  vm.define("test_fail", 1, [](aloe::State*, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::String).and_then([&](aloe::Unit) -> aloe::RuntimeResult<aloe::Value> {
      return aloe::aux::error("{}", aloe::value_as<aloe::Str>(args[0]));
    });
  });
}

auto collect_scripts(const fs::path& dir) -> std::vector<fs::path> {
  std::error_code ec{};

  auto paths = fs::directory_iterator(dir, ec)  //>
    | views::filter([&](const fs::directory_entry& entry) { return entry.is_regular_file(ec) and entry.path().extension() == ".aloe"; })
    | views::transform(&fs::directory_entry::path)  //>
    | ranges::to<std::vector>();

  ranges::sort(paths);
  return paths;
}

auto run_script(const fs::path& path) -> void {
  auto spec = parse_spec(path);
  ut::expect(!spec.empty()) << "missing '// expect:', '// expect error:', or '// expect out:' directive";

  std::vector<aloe::String> out;

  auto vm = aloe::Vm::create();
  bind_natives(vm, out);

  auto res = vm.load(path.string());
  if (spec.error) {
    ut::expect(!res.has_value()) << "expected error, got value";
    if (!res.has_value()) {
      ut::expect(res.error().contains(*spec.error)) << std::format("expected error containing '{}', got '{}'", *spec.error, res.error());
    }
    return;
  }

  ut::expect(res.has_value()) << (res.has_value() ? aloe::String{} : res.error());
  if (!res.has_value()) {
    return;
  }

  if (spec.value) {
    ut::expect(aloe::value_to_string(*res) == *spec.value)
      << std::format("expected '{}', got '{}'", *spec.value, aloe::value_to_string(*res));
  }

  if (!spec.out.empty() or !out.empty()) {
    ut::expect(out == spec.out) << std::format("expected {} printed lines, got {}", spec.out.size(), out.size());
  }
}

auto register_dir(const fs::path& dir, aloe::Str suite_name) -> void {
  std::error_code ec{};
  if (!fs::is_directory(dir, ec)) {
    ut::test(std::format("{} test directory exists", suite_name)) = [&] {
      ut::expect(false) << std::format("test directory not found: {}", dir.string());
    };
    return;
  }

  for (const auto& path : collect_scripts(dir)) {
    ut::test(std::format("{}/{}", suite_name, path.filename().string())) = [path] {
      run_script(path);
    };
  }
}

}  // namespace

auto main(int argc, char** argv) -> int {
  if (argc >= 2) {
    register_dir(fs::path{ argv[1] }, "custom");
  }
  else {
    register_dir(fs::path{ ALOE_TEST_DIR }, "language");
    register_dir(fs::path{ ALOE_CORE_DIR }, "core");
  }

  return ut::cfg<>.run({ .report_errors = true }) ? 1 : 0;
}
