#include <boost/ut.hpp>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include "aloe.h"

namespace fs = std::filesystem;
namespace ut = boost::ut;

namespace {

// Make temporary srcipt for the test
struct Script {
  fs::path path;

  Script(const char* name, aloe::Str source) : path(fs::temp_directory_path() / name) {
    std::ofstream out(path);
    out << source;
  }

  Script(const Script&)                    = delete;
  auto operator=(const Script&) -> Script& = delete;

  ~Script() {
    std::error_code ec{};
    fs::remove(path, ec);
  }
};

auto initialize(aloe::Vm& vm) -> void {
  vm.define("add2", 2, [](aloe::State*, aloe::Args args) -> aloe::Result<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::Integer, aloe::Type::Integer).transform([&](aloe::Unit) {
      return aloe::value_integer(args[0].as_i64() + args[1].as_i64());
    });
  });

  vm.define("concat2", 2, [](aloe::State* state, aloe::Args args) -> aloe::Result<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::String, aloe::Type::String).transform([&](aloe::Unit) {
      return aloe::aux::string(state, aloe::String{ args[0].as_str() } + aloe::String{ args[1].as_str() });
    });
  });

  vm.define("fail", 1, [](aloe::State*, aloe::Args args) -> aloe::Result<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::String).and_then([&](aloe::Unit) -> aloe::Result<aloe::Value> {
      return aloe::aux::error("{}", args[0].as_str());
    });
  });
}

}  // namespace

static ut::suite<"api"> api_suite = [] {
  using namespace ut;

  "vm"_test = [] {
    "isolated vms"_test = [] {
      auto a = aloe::Vm{};
      auto b = aloe::Vm{};

      a.define("who", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> { return aloe::aux::string(state, "John"); });
      b.define("who", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> { return aloe::aux::string(state, "Jane"); });

      auto ra = a.eval("@who()");
      auto rb = b.eval("@who()");
      expect(ra.has_value() and ra->as_str() == "John");
      expect(rb.has_value() and rb->as_str() == "Jane");
    };

    "redefine/capture"_test = [] {
      auto vm = aloe::Vm{};

      int count = 0;
      vm.define("tick", 0, [&count](aloe::State*, aloe::Args) -> aloe::Result<aloe::Value> { return aloe::value_integer(++count); });

      auto t1 = vm.eval("@tick()");
      auto t2 = vm.eval("@tick()");
      expect(t1.has_value() and t1->as_i64() == 1);
      expect(t2.has_value() and t2->as_i64() == 2);

      vm.define("tick", 0, [](aloe::State*, aloe::Args) -> aloe::Result<aloe::Value> { return aloe::value_integer(999); });

      auto t3 = vm.eval("@tick()");
      expect(t3.has_value() and t3->as_i64() == 999);
    };

    "load"_test = [] {
      auto vm = aloe::Vm{};

      Script ok{ "ok.aloe", "let x = 5\nx + 5" };
      auto   res = vm.load(ok.path.string());
      expect(res.has_value() and res->as_i64() == 10);

      auto missing = vm.load("/tmp/err.aloe");
      expect(!missing.has_value());

      auto bad_ext = vm.load("/tmp/err.txt");
      expect(!bad_ext.has_value());
    };

    "eval"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      expect(!vm.eval("let = 1").has_value());
      expect(!vm.eval("1 / 0").has_value());
      expect(!vm.eval("@fail(\"hell nah\")").has_value());

      auto ok = vm.eval("1 + 2");
      expect(ok.has_value() and ok->as_i64() == 3);
    };
  };

  "value"_test = [] {
    "basic"_test = [] {
      auto vm = aloe::Vm{};
      auto i  = aloe::value_integer(69);

      const struct {
        aloe::Value val;
        aloe::Type  type;
        aloe::Str   type_name;
        aloe::Str   text;
      } tests[] = {
        {
          .val       = aloe::value_null(),
          .type      = aloe::Type::Null,
          .type_name = "null",
          .text      = "null",
        },
        {
          .val       = aloe::value_boolean(true),
          .type      = aloe::Type::Boolean,
          .type_name = "boolean",
          .text      = "true",
        },
        {
          .val       = aloe::value_boolean(false),
          .type      = aloe::Type::Boolean,
          .type_name = "boolean",
          .text      = "false",
        },
        {
          .val       = aloe::value_integer(0),
          .type      = aloe::Type::Integer,
          .type_name = "integer",
          .text      = "0",
        },
        {
          .val       = aloe::value_real(3.14),
          .type      = aloe::Type::Real,
          .type_name = "real",
          .text      = "3.14",
        },
        {
          .val       = vm.make_string(""),
          .type      = aloe::Type::String,
          .type_name = "string",
          .text      = "",
        },
        {
          .val       = vm.make_string("aloe"),
          .type      = aloe::Type::String,
          .type_name = "string",
          .text      = "aloe",
        },
        {
          .val       = vm.make_refcell(i),
          .type      = aloe::Type::Refcell,
          .type_name = "refcell",
          .text      = "<refcell>",
        },
        {
          .val       = vm.make_pair(i, i),
          .type      = aloe::Type::Pair,
          .type_name = "pair",
          .text      = "(69, 69)",
        },
        {
          .val       = vm.make_vector(),
          .type      = aloe::Type::Vector,
          .type_name = "vector",
          .text      = "[]",
        },
        {
          .val       = vm.make_hash(),
          .type      = aloe::Type::Hash,
          .type_name = "hash",
          .text      = "#{}",
        },
      };

      for (const auto& tt : tests) {
        expect(tt.val.type() == tt.type);
        expect(tt.val.type_name() == tt.type_name);
        expect(tt.val.to_string() == tt.text);
      }
    };

    "inspect/extract"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      constexpr aloe::Type types[] = {
        aloe::Type::Null,     aloe::Type::Boolean, aloe::Type::Integer, aloe::Type::Real,   aloe::Type::String,
        aloe::Type::Function, aloe::Type::Refcell, aloe::Type::Pair,    aloe::Type::Vector, aloe::Type::Hash,
      };

      const struct {
        aloe::Value val;
        aloe::Type  type;
      } tests[] = {
        {
          .val  = aloe::value_null(),
          .type = aloe::Type::Null,
        },
        {
          .val  = aloe::value_boolean(false),
          .type = aloe::Type::Boolean,
        },
        {
          .val  = aloe::value_integer(42),
          .type = aloe::Type::Integer,
        },
        {
          .val  = aloe::value_real(-12.25),
          .type = aloe::Type::Real,
        },
        {
          .val  = vm.make_string("abc"),
          .type = aloe::Type::String,
        },
        {
          .val  = vm.make_refcell(aloe::value_integer(42)),
          .type = aloe::Type::Refcell,
        },
        {
          .val  = vm.make_pair(aloe::value_integer(42), vm.make_string("abc")),
          .type = aloe::Type::Pair,
        },
        {
          .val  = vm.make_vector(),
          .type = aloe::Type::Vector,
        },
        {
          .val  = vm.make_hash(),
          .type = aloe::Type::Hash,
        },
        {
          .val =
            [&] {
              auto fn = vm.eval("|x| x + 1");
              expect(fn.has_value());
              return *fn;
            }(),
          .type = aloe::Type::Function,
        },
        {
          .val =
            [&] {
              auto fn = vm.eval("@add2");
              expect(fn.has_value());
              expect(fn->to_string() == "<fn add2>");
              return *fn;
            }(),
          .type = aloe::Type::Function,
        },
      };

      for (const auto& tt : tests) {
        expect(tt.val.type() == tt.type);
        for (auto t : types) {
          expect(tt.val.is(t) == (t == tt.type));
        }
      }

      const struct {
        aloe::Value val;
        bool        expected;
      } bool_tests[] = {
        {
          .val      = aloe::value_boolean(false),
          .expected = false,
        },
        {
          .val      = aloe::value_boolean(true),
          .expected = true,
        },
      };

      for (const auto& tt : bool_tests) {
        expect(tt.val.as_bool() == tt.expected);
      }

      const struct {
        aloe::Value val;
        aloe::I64   expected;
      } int_tests[] = {
        {
          .val      = aloe::value_integer(0),
          .expected = 0,
        },
        {
          .val      = aloe::value_integer(1),
          .expected = 1,
        },
        {
          .val      = aloe::value_integer(-1),
          .expected = -1,
        },
        { .val = aloe::value_integer(42), .expected = 42 },
        {
          .val      = aloe::value_integer(std::numeric_limits<aloe::I64>::max()),
          .expected = std::numeric_limits<aloe::I64>::max(),
        },
        {
          .val      = aloe::value_integer(std::numeric_limits<aloe::I64>::min()),
          .expected = std::numeric_limits<aloe::I64>::min(),
        },
      };

      for (const auto& tt : int_tests) {
        expect(tt.val.as_i64() == tt.expected);
      }

      const struct {
        aloe::Value val;
        aloe::F64   expected;
      } real_tests[] = {
        {
          .val      = aloe::value_real(0.0),
          .expected = 0.0,
        },
        {
          .val      = aloe::value_real(-12.25),
          .expected = -12.25,
        },
        {
          .val      = aloe::value_integer(0),
          .expected = 0.0,
        },
        {
          .val      = aloe::value_integer(42),
          .expected = 42.0,
        },
        {
          .val      = aloe::value_integer(-7),
          .expected = -7.0,
        },
      };

      for (const auto& tt : real_tests) {
        expect(tt.val.as_f64() == tt.expected);
      }

      const struct {
        aloe::Value val;
        aloe::Str   expected;
      } str_tests[] = {
        {
          .val      = vm.make_string(""),
          .expected = "",
        },
        {
          .val      = vm.make_string("abc"),
          .expected = "abc",
        },
        {
          .val      = vm.make_string("a\nb\tc"),
          .expected = "a\nb\tc",
        },
      };

      for (const auto& tt : str_tests) {
        expect(tt.val.as_str() == tt.expected);
      }
    };
  };

  "handle"_test = [] {
    "init/reset"_test = [] {
      aloe::Handle empty;
      expect(!empty.valid());
      empty.reset();
      empty.reset();
      expect(!empty.valid());

      auto vm = aloe::Vm{};
      auto h  = vm.make_handle(vm.make_string("temp"));
      expect(h.valid());
      expect(h.value()->as_str() == "temp");
      h.reset();
      expect(!h.valid());
      expect(!h.value().has_value());
      h.reset();
      expect(!h.valid());
    };

    "vm destroyed"_test = [] {
      aloe::Handle h;
      {
        auto vm = aloe::Vm{};
        h       = vm.make_handle(vm.make_string("ephemeral"));
        expect(h.valid());
        expect(h.value()->as_str() == "ephemeral");
      }
      expect(!h.valid());
      expect(!h.value().has_value());
      h.reset();
      expect(!h.valid());
    };

    "move"_test = [] {
      auto vm = aloe::Vm{};

      auto h1 = vm.make_handle(vm.make_string("first"));
      auto h2 = std::move(h1);
      expect(!h1.valid());
      expect(h2.valid());
      expect(h2.value()->as_str() == "first");

      auto h3 = vm.make_handle(vm.make_string("second"));
      h3      = std::move(h2);
      expect(!h2.valid());
      expect(h3.valid());
      expect(h3.value()->as_str() == "first");
    };

    "gc roots"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      auto str_handle = vm.make_handle(vm.make_string("survivor"));
      auto fn_res     = vm.eval("let base = 67; |x| base + x");
      expect(fn_res.has_value());
      auto fn_handle = vm.make_handle(*fn_res);

      for (int i = 0; i < 200; i++) {
        auto res = vm.eval("let f = |a, b| a ++ b; f(\"hello_\", \"world\")");
        expect(res.has_value() and res->as_str() == "hello_world");
      }

      expect(str_handle.value()->as_str() == "survivor");
      auto out = vm.call(*fn_handle.value(), aloe::value_integer(2));
      expect(out.has_value() and out->as_f64() == 69);
    };
  };

  "call"_test = [] {
    "basic"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      auto closure = vm.make_handle(*vm.eval("|a, b| a + b"));
      auto sum     = vm.call(*closure.value(), aloe::value_integer(2), aloe::value_integer(3));
      expect(sum.has_value() and sum->as_i64() == 5);

      auto native = vm.make_handle(*vm.eval("@add2"));
      auto nsum   = vm.call(*native.value(), aloe::value_integer(10), aloe::value_integer(4));
      expect(nsum.has_value() and nsum->as_i64() == 14);

      auto zero = vm.make_handle(*vm.eval("|| 42"));
      auto zres = vm.call(*zero.value());
      expect(zres.has_value() and zres->as_i64() == 42);

      auto adder = vm.make_handle(*vm.eval("let k = 100; |x| x + k"));
      auto ares  = vm.call(*adder.value(), aloe::value_integer(23));
      expect(ares.has_value() and ares->as_i64() == 123);
    };

    "many args"_test = [] {
      auto vm = aloe::Vm{};

      std::string source = "|a0";
      std::string body   = "a0";
      for (int i = 1; i < 18; i++) {
        source += ", a" + std::to_string(i);
        body += " + a" + std::to_string(i);
      }
      source += "| " + body;

      auto                     fn = vm.make_handle(*vm.eval(source));
      std::vector<aloe::Value> args;
      for (aloe::I64 i = 1; i <= 18; i++) {
        args.push_back(aloe::value_integer(i));
      }

      auto res = vm.call(*fn.value(), aloe::Args{ args });
      expect(res.has_value() and res->as_i64() == 171);
    };

    "callback"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      vm.define("apply1", 2, [&vm](aloe::State*, aloe::Args args) -> aloe::Result<aloe::Value> { return vm.call(args[0], args[1]); });

      auto ok1 = vm.eval("let f = |x| x * 2; @apply1(f, 21)");
      expect(ok1.has_value() and ok1->as_i64() == 42);

      auto err = vm.eval("let bad = |x| 1 / x; @apply1(bad, 0)");
      expect(!err.has_value() and err.error().contains("division by zero"));

      auto ok2 = vm.eval("10 + 5");
      expect(ok2.has_value() and ok2->as_i64() == 15);
    };

    "require"_test = [] {
      auto vm = aloe::Vm{};

      Script mod{ "aloe_api_test_mod.aloe", "let v = 7\nv * 6" };
      auto   require_fn = vm.make_handle(*vm.eval("@require"));
      auto   res        = vm.call(*require_fn.value(), vm.make_string(mod.path.string()));
      expect(res.has_value() and res->as_i64() == 42);

      auto cached = vm.call(*require_fn.value(), vm.make_string(mod.path.string()));
      expect(cached.has_value() and cached->as_i64() == 42);
    };

    "errors"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      auto closure    = vm.make_handle(*vm.eval("|a, b| a + b"));
      auto native     = vm.make_handle(*vm.eval("@add2"));
      auto bad_type   = vm.call(aloe::value_integer(1));
      auto bad_arity1 = vm.call(*closure.value(), aloe::value_integer(1));
      auto bad_arity2 = vm.call(*native.value(), aloe::value_integer(1));

      expect(!bad_type.has_value() and bad_type.error().contains("type error: cannot call value of type integer"));
      expect(!bad_arity1.has_value() and bad_arity1.error().contains("arity error: expected 2 arguments, got 1"));
      expect(!bad_arity2.has_value() and bad_arity2.error().contains("arity error: expected 2 arguments, got 1"));
    };
  };

  "aux"_test = [] {
    "string"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      auto res = vm.eval("@concat2(\"he\", \"llo\")");
      expect(res.has_value() and res->is(aloe::Type::String) and res->as_str() == "hello");

      auto empty = vm.eval("@concat2(\"\", \"\")");
      expect(empty.has_value() and empty->is(aloe::Type::String) and empty->as_str() == "");
    };

    "check"_test = [] {
      auto vm = aloe::Vm{};
      auto fn = vm.eval("|x| x");
      expect(fn.has_value());

      std::vector<aloe::Value> args = {
        aloe::value_null(), aloe::value_boolean(true), aloe::value_integer(42), vm.make_string("tok"), *fn,
      };

      expect(aloe::aux::check(aloe::Args{}).has_value());
      auto bad_zero_arity = aloe::aux::check(args);
      expect(!bad_zero_arity.has_value() and bad_zero_arity.error().contains("arity error: expected 0 arguments, got 5"));

      expect(
        aloe::aux::check(args, aloe::Type::Null, aloe::Type::Boolean, aloe::Type::Integer, aloe::Type::String, aloe::Type::Function)
          .has_value()
      );

      const std::array expected = { aloe::Type::Null, aloe::Type::Boolean, aloe::Type::Integer, aloe::Type::String, aloe::Type::Function };
      expect(aloe::aux::check(args, std::span<const aloe::Type>{ expected }).has_value());

      auto bad_type =
        aloe::aux::check(args, aloe::Type::Null, aloe::Type::Real, aloe::Type::Integer, aloe::Type::String, aloe::Type::Function);
      expect(!bad_type.has_value() and bad_type.error().contains("expected (null, real, integer, string, function)"));
      expect(!bad_type.has_value() and bad_type.error().contains("got (null, boolean, integer, string, function)"));

      auto bad_arity = aloe::aux::check(args, aloe::Type::Null, aloe::Type::Boolean);
      expect(!bad_arity.has_value() and bad_arity.error().contains("arity error: expected 2 arguments, got 5"));

      expect(aloe::aux::check(true, "ok").has_value());
      auto bad_bool = aloe::aux::check(false, "bad {}: {}", "x", 3);
      expect(!bad_bool.has_value() and bad_bool.error() == "bad x: 3");
    };

    "error"_test = [] {
      auto err = aloe::aux::error("bad {}: {}", "key", 7);
      expect(err.error() == "bad key: 7");
    };
  };

  "errors"_test = [] {
    "format"_test = [] {
      auto vm = aloe::Vm{};
      initialize(vm);

      const struct {
        aloe::Str src;
        aloe::Str expected;
      } tests[] = {
        {
          .src      = "let = 1",
          .expected = "expected",
        },
        {
          .src      = "1 / 0",
          .expected = "division by zero",
        },
        {
          .src      = "@fail(\"boom\")",
          .expected = "boom in @fail",
        },
        {
          .src      = "@fail(\"boom\")",
          .expected = "[<eval> 1 2]",
        },
      };

      for (const auto& tt : tests) {
        auto res = vm.eval(tt.src);
        expect(!res.has_value() and res.error().contains(tt.expected));
      }
    };
  };

  "compounds"_test = [] {
    "refcell"_test = [] {
      auto vm = aloe::Vm{};
      vm.define("test_refcell", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> {
        auto c = aloe::aux::refcell(state, aloe::value_integer(42));
        expect(c.is(aloe::Type::Refcell));
        expect(aloe::refcell_get(c).as_i64() == 42);

        auto prev = aloe::refcell_set(c, aloe::aux::string(state, "abc"));
        expect(prev.as_i64() == 42);
        expect(aloe::refcell_get(c).as_str() == "abc");
        return c;
      });

      auto res = vm.eval("@test_refcell()");
      expect(res.has_value() and res->is(aloe::Type::Refcell));
      expect(aloe::refcell_get(*res).as_str() == "abc");
    };

    "pair"_test = [] {
      auto vm = aloe::Vm{};
      vm.define("test_pair", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> {
        auto p = aloe::aux::pair(state, aloe::value_integer(42), aloe::aux::string(state, "abc"));
        expect(p.is(aloe::Type::Pair));
        expect(aloe::pair_fst(p).as_i64() == 42);
        expect(aloe::pair_snd(p).as_str() == "abc");
        return p;
      });

      auto res = vm.eval("@test_pair()");
      expect(res.has_value() and res->to_string() == "(42, abc)");
    };

    "vector push/pop"_test = [] {
      auto vm = aloe::Vm{};
      vm.define("test_vec", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> {
        auto v = aloe::aux::vector(state);
        expect(v.is(aloe::Type::Vector));
        expect(aloe::vector_size(v) == 0u);
        expect(!aloe::vector_pop(state, v).has_value());

        v = aloe::vector_push(state, v, aloe::value_integer(1));
        v = aloe::vector_push(state, v, aloe::value_integer(2));
        expect(aloe::vector_size(v) == 2u);

        auto popped = aloe::vector_pop(state, v);
        expect(popped.has_value() and aloe::vector_size(*popped) == 1u);
        return *popped;
      });

      auto res = vm.eval("@test_vec()");
      expect(res.has_value() and res->to_string() == "[1]");
    };

    "vector get/set"_test = [] {
      auto vm = aloe::Vm{};
      vm.define("test_vec", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> {
        auto v = aloe::aux::vector(state, std::array{ aloe::value_integer(10), aloe::value_integer(20) });
        expect(aloe::vector_get(v, 0)->as_i64() == 10);
        expect(!aloe::vector_get(v, 2).has_value());

        auto updated = aloe::vector_set(state, v, 1, aloe::value_integer(99));
        expect(updated.has_value());
        expect(aloe::vector_get(v, 1)->as_i64() == 20);
        expect(aloe::vector_get(*updated, 1)->as_i64() == 99);
        expect(!aloe::vector_set(state, v, 2, aloe::value_integer(0)).has_value());
        return *updated;
      });

      auto res = vm.eval("@test_vec()");
      expect(res.has_value() and res->to_string() == "[10, 99]");
    };

    "vector concat"_test = [] {
      auto vm = aloe::Vm{};
      vm.define("test_vec", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> {
        auto empty = aloe::aux::vector(state);
        auto a     = aloe::aux::vector(state, std::array{ aloe::value_integer(1), aloe::value_integer(2) });
        auto b     = aloe::aux::vector(state, std::array{ aloe::value_integer(3) });

        expect(aloe::vector_size(aloe::vector_concat(state, empty, empty)) == 0u);
        auto c = aloe::vector_concat(state, a, b);
        expect(aloe::vector_size(c) == 3u);
        return c;
      });

      auto res = vm.eval("@test_vec()");
      expect(res.has_value() and res->to_string() == "[1, 2, 3]");
    };

    "hash insert/lookup"_test = [] {
      auto vm = aloe::Vm{};
      vm.define("test_hash", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> {
        auto h = aloe::aux::hash(state);
        expect(h.is(aloe::Type::Hash));
        expect(aloe::hash_size(h) == 0u);
        expect(!aloe::hash_lookup(h, aloe::value_integer(1)).has_value());

        h = aloe::hash_insert(state, h, aloe::value_integer(1), aloe::value_integer(10));
        h = aloe::hash_insert(state, h, aloe::value_integer(2), aloe::value_integer(20));
        expect(aloe::hash_size(h) == 2u);
        expect(aloe::hash_lookup(h, aloe::value_integer(1))->as_i64() == 10);

        h = aloe::hash_insert(state, h, aloe::value_integer(1), aloe::value_integer(99));
        expect(aloe::hash_size(h) == 2u);
        expect(aloe::hash_lookup(h, aloe::value_integer(1))->as_i64() == 99);
        return h;
      });

      auto res = vm.eval("@test_hash()");
      expect(res.has_value() and aloe::hash_size(*res) == 2u);
    };

    "hash remove"_test = [] {
      auto vm = aloe::Vm{};
      vm.define("test_hash", 0, [](aloe::State* state, aloe::Args) -> aloe::Result<aloe::Value> {
        auto h = aloe::aux::hash(state);
        h      = aloe::hash_remove(state, h, aloe::value_integer(1));
        expect(aloe::hash_size(h) == 0u);

        h = aloe::hash_insert(state, h, aloe::value_integer(1), aloe::value_integer(10));
        h = aloe::hash_insert(state, h, aloe::value_integer(2), aloe::value_integer(20));
        h = aloe::hash_remove(state, h, aloe::value_integer(99));
        expect(aloe::hash_size(h) == 2u);

        h = aloe::hash_remove(state, h, aloe::value_integer(1));
        expect(aloe::hash_size(h) == 1u);
        expect(!aloe::hash_lookup(h, aloe::value_integer(1)).has_value());
        expect(aloe::hash_lookup(h, aloe::value_integer(2))->as_i64() == 20);
        return h;
      });

      auto res = vm.eval("@test_hash()");
      expect(res.has_value() and res->to_string() == "#{2: 20}");
    };
  };
};
