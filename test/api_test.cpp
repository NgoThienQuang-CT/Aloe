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

auto bind_helpers(aloe::Vm& vm) -> void {
  vm.define("add2", 2, [](aloe::State*, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::Real, aloe::Type::Real).transform([&](aloe::Unit) {
      return aloe::value_real(aloe::value_as<aloe::F64>(args[0]) + aloe::value_as<aloe::F64>(args[1]));
    });
  });

  vm.define("concat2", 2, [](aloe::State* state, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::String, aloe::Type::String).transform([&](aloe::Unit) {
      return aloe::aux::string(
        state, aloe::String{ aloe::value_as<aloe::Str>(args[0]) } + aloe::String{ aloe::value_as<aloe::Str>(args[1]) }
      );
    });
  });

  vm.define("fail", 1, [](aloe::State*, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
    return aloe::aux::check(args, aloe::Type::String).and_then([&](aloe::Unit) -> aloe::RuntimeResult<aloe::Value> {
      return aloe::aux::error("{}", aloe::value_as<aloe::Str>(args[0]));
    });
  });
}

struct TempScript {
  fs::path path;

  TempScript(const char* name, aloe::Str source) : path(fs::temp_directory_path() / name) {
    std::ofstream out(path);
    out << source;
  }

  TempScript(const TempScript&)                    = delete;
  auto operator=(const TempScript&) -> TempScript& = delete;

  ~TempScript() {
    std::error_code ec{};
    fs::remove(path, ec);
  }
};

}  // namespace

static ut::suite<"vm"> vm_suite = [] {
  using namespace ut;

  "create and destroy"_test = [] {
    auto vm = aloe::Vm::create();
    vm.destroy();
    vm.destroy();
    expect(true);
  };

  "independent instances"_test = [] {
    auto a = aloe::Vm::create();
    auto b = aloe::Vm::create();

    a.define("who", 0, [](aloe::State* state, std::span<const aloe::Value>) -> aloe::RuntimeResult<aloe::Value> {
      return aloe::aux::string(state, "A");
    });
    b.define("who", 0, [](aloe::State* state, std::span<const aloe::Value>) -> aloe::RuntimeResult<aloe::Value> {
      return aloe::aux::string(state, "B");
    });

    auto ra = a.eval("@who()");
    auto rb = b.eval("@who()");
    expect(ra.has_value() and aloe::value_as<aloe::Str>(*ra) == "A");
    expect(rb.has_value() and aloe::value_as<aloe::Str>(*rb) == "B");
  };

  "bind overwrite and capturing lambda"_test = [] {
    auto vm = aloe::Vm::create();

    int count = 0;
    vm.define("tick", 0, [&count](aloe::State*, std::span<const aloe::Value>) -> aloe::RuntimeResult<aloe::Value> {
      return aloe::value_real(static_cast<aloe::F64>(++count));
    });
    auto t1 = vm.eval("@tick()");
    auto t2 = vm.eval("@tick()");
    expect(t1.has_value() and aloe::value_as<aloe::F64>(*t1) == 1.0);
    expect(t2.has_value() and aloe::value_as<aloe::F64>(*t2) == 2.0);

    vm.define("tick", 0, [](aloe::State*, std::span<const aloe::Value>) -> aloe::RuntimeResult<aloe::Value> {
      return aloe::value_real(99.0);
    });
    auto t3 = vm.eval("@tick()");
    expect(t3.has_value() and aloe::value_as<aloe::F64>(*t3) == 99.0);
  };

  "execute valid and invalid paths"_test = [] {
    auto vm = aloe::Vm::create();

    TempScript ok_script{ "aloe_api_test_ok.aloe", "let x = 20\nx + 22" };
    auto       res = vm.load(ok_script.path.string());
    expect(res.has_value() and aloe::value_as<aloe::F64>(*res) == 42.0);

    auto missing = vm.load("/tmp/definitely_missing_aloe_script.aloe");
    expect(!missing.has_value());

    auto bad_ext = vm.load("/tmp/definitely_missing_aloe_script.txt");
    expect(!bad_ext.has_value());
  };

  "eval recovers after errors"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    expect(!vm.eval("let = 1").has_value());
    expect(!vm.eval("1 / 0").has_value());
    expect(!vm.eval("@fail(\"boom\")").has_value());

    auto ok = vm.eval("1 + 2");
    expect(ok.has_value() and aloe::value_as<aloe::F64>(*ok) == 3.0);
  };
};

static ut::suite<"value"> value_suite = [] {
  using namespace ut;

  "constructors, type names, and formatting"_test = [] {
    auto vm = aloe::Vm::create();
    auto n  = aloe::value_null();
    auto b  = aloe::value_boolean(true);
    auto i  = aloe::value_integer(42);
    auto f  = aloe::value_real(3.5);
    auto s  = vm.make_string("aloe");
    auto e  = vm.make_string("");
    auto c  = vm.make_cell(i);

    expect(aloe::value_type_name(n) == "null");
    expect(aloe::value_type_name(b) == "boolean");
    expect(aloe::value_type_name(i) == "integer");
    expect(aloe::value_type_name(f) == "real");
    expect(aloe::value_type_name(s) == "string");
    expect(aloe::value_type_name(e) == "string");
    expect(aloe::value_type_name(c) == "cell");

    expect(aloe::value_to_string(n) == "null");
    expect(aloe::value_to_string(b) == "true");
    expect(aloe::value_to_string(i) == "42");
    expect(aloe::value_to_string(f) == "3.5");
    expect(aloe::value_to_string(s) == "aloe");
    expect(aloe::value_to_string(e) == "");
    expect(aloe::value_to_string(c) == "<cell>");
  };

  "predicates and accessors"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    auto n = aloe::value_null();
    auto b = aloe::value_boolean(false);
    auto i = aloe::value_integer(42);
    auto d = aloe::value_real(-12.25);
    auto s = vm.make_string("abc");
    auto c = vm.make_cell(i);

    expect(
      aloe::value_is<aloe::Type::Null>(n) and !aloe::value_is<aloe::Type::Boolean>(n) and !aloe::value_is<aloe::Type::Integer>(n)
      and !aloe::value_is<aloe::Type::Real>(n) and !aloe::value_is<aloe::Type::String>(n) and !aloe::value_is<aloe::Type::Function>(n)
      and !aloe::value_is<aloe::Type::Cell>(n)
    );
    expect(aloe::value_is<aloe::Type::Boolean>(b) and !aloe::value_as<bool>(b));
    expect(aloe::value_is<aloe::Type::Integer>(i) and aloe::value_as<aloe::I64>(i) == 42 and aloe::value_as<aloe::F64>(i) == 42.0);
    expect(aloe::value_is<aloe::Type::Real>(d) and aloe::value_as<aloe::F64>(d) == -12.25);
    expect(aloe::value_is<aloe::Type::String>(s) and aloe::value_as<aloe::Str>(s) == "abc");
    expect(aloe::value_is<aloe::Type::Cell>(c) and aloe::value_as<aloe::I64>(aloe::cell_get(c)) == 42);
    auto prev = aloe::cell_set(c, s);
    expect(aloe::value_as<aloe::I64>(prev) == 42 and aloe::value_as<aloe::Str>(aloe::cell_get(c)) == "abc");

    auto closure = vm.eval("|x| x + 1");
    expect(closure.has_value() and aloe::value_is<aloe::Type::Function>(*closure));

    auto native = vm.eval("@add2");
    expect(native.has_value() and aloe::value_is<aloe::Type::Function>(*native));
    expect(aloe::value_to_string(*native) == "<fn add2>");

    expect(aloe::value_type(n) == aloe::Type::Null);
    expect(aloe::value_type(b) == aloe::Type::Boolean);
    expect(aloe::value_type(i) == aloe::Type::Integer);
    expect(aloe::value_type(d) == aloe::Type::Real);
    expect(aloe::value_type(s) == aloe::Type::String);
    expect(aloe::value_type(c) == aloe::Type::Cell);
    expect(aloe::value_type(*closure) == aloe::Type::Function);
    expect(aloe::value_type(*native) == aloe::Type::Function);

    vm.define("mkcell", 1, [](aloe::State* state, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
      return aloe::aux::cell(state, args[0]);
    });
    auto made = vm.eval("@mkcell(7)");
    expect(made.has_value() and aloe::value_is<aloe::Type::Cell>(*made) and aloe::value_as<aloe::I64>(aloe::cell_get(*made)) == 7);
  };
};

static ut::suite<"handle"> handle_suite = [] {
  using namespace ut;

  "default construct and idempotent reset"_test = [] {
    aloe::Handle empty;
    expect(!empty.valid());
    empty.reset();
    empty.reset();
    expect(!empty.valid());

    auto vm = aloe::Vm::create();
    auto h  = vm.make_handle(vm.make_string("temp"));
    expect(h.valid());
    expect(aloe::value_as<aloe::Str>(h.get()) == "temp");
    h.reset();
    expect(!h.valid());
    h.reset();
    expect(!h.valid());
  };

  "move construct and overwrite live handle"_test = [] {
    auto vm = aloe::Vm::create();

    auto h1 = vm.make_handle(vm.make_string("first"));
    auto h2 = std::move(h1);
    expect(!h1.valid());
    expect(h2.valid());
    expect(aloe::value_as<aloe::Str>(h2.get()) == "first");

    auto h3 = vm.make_handle(vm.make_string("second"));
    h3      = std::move(h2);
    expect(!h2.valid());
    expect(h3.valid());
    expect(aloe::value_as<aloe::Str>(h3.get()) == "first");
  };

  "roots survive allocation pressure"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    auto str_handle = vm.make_handle(vm.make_string("survivor"));
    auto fn_res     = vm.eval("let base = 40; |x| base + x");
    expect(fn_res.has_value());
    auto fn_handle = vm.make_handle(*fn_res);

    for (int i = 0; i < 200; i++) {
      auto res = vm.eval("let f = |a, b| a ++ b; f(\"hello_\", \"world\")");
      expect(res.has_value() and aloe::value_as<aloe::Str>(*res) == "hello_world");
    }

    expect(aloe::value_as<aloe::Str>(str_handle.get()) == "survivor");
    auto out = vm.call(fn_handle.get(), aloe::value_real(2.0));
    expect(out.has_value() and aloe::value_as<aloe::F64>(*out) == 42.0);
  };
};

static ut::suite<"call"> call_suite = [] {
  using namespace ut;

  "closure, native, zero-arg, and captured upvalue"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    auto closure = vm.make_handle(*vm.eval("|a, b| a + b"));
    auto sum     = vm.call(closure.get(), aloe::value_real(2.0), aloe::value_real(3.0));
    expect(sum.has_value() and aloe::value_as<aloe::F64>(*sum) == 5.0);

    auto native = vm.make_handle(*vm.eval("@add2"));
    auto nsum   = vm.call(native.get(), aloe::value_real(10.0), aloe::value_real(4.0));
    expect(nsum.has_value() and aloe::value_as<aloe::F64>(*nsum) == 14.0);

    auto zero = vm.make_handle(*vm.eval("|| 42"));
    auto zres = vm.call(zero.get());
    expect(zres.has_value() and aloe::value_as<aloe::F64>(*zres) == 42.0);

    auto adder = vm.make_handle(*vm.eval("let k = 100; |x| x + k"));
    auto ares  = vm.call(adder.get(), aloe::value_real(23.0));
    expect(ares.has_value() and aloe::value_as<aloe::F64>(*ares) == 123.0);
  };

  "span overload and >16 arguments"_test = [] {
    auto vm = aloe::Vm::create();

    std::string source = "|a0";
    std::string body   = "a0";
    for (int i = 1; i < 18; i++) {
      source += ", a" + std::to_string(i);
      body += " + a" + std::to_string(i);
    }
    source += "| " + body;

    auto                     fn = vm.make_handle(*vm.eval(source));
    std::vector<aloe::Value> args;
    for (int i = 1; i <= 18; i++) {
      args.push_back(aloe::value_real(static_cast<aloe::F64>(i)));
    }

    auto res = vm.call(fn.get(), std::span<const aloe::Value>{ args });
    expect(res.has_value() and aloe::value_as<aloe::F64>(*res) == 171.0);
  };

  "re-entrant call success and error recovery"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    vm.define("apply1", 2, [&vm](aloe::State*, std::span<const aloe::Value> args) -> aloe::RuntimeResult<aloe::Value> {
      return vm.call(args[0], args[1]);
    });

    auto ok = vm.eval("let f = |x| x * 2; @apply1(f, 21)");
    expect(ok.has_value() and aloe::value_as<aloe::F64>(*ok) == 42.0);

    auto err = vm.eval("let bad = |x| 1 / x; @apply1(bad, 0)");
    expect(!err.has_value() and err.error().contains("division by zero"));

    auto recovered = vm.eval("10 + 5");
    expect(recovered.has_value() and aloe::value_as<aloe::F64>(*recovered) == 15.0);
  };

  "call require frame effect"_test = [] {
    auto vm = aloe::Vm::create();

    TempScript mod{ "aloe_api_test_mod.aloe", "let v = 7\nv * 6" };
    auto       require_fn = vm.make_handle(*vm.eval("@require"));
    auto       res        = vm.call(require_fn.get(), vm.make_string(mod.path.string()));
    expect(res.has_value() and aloe::value_as<aloe::F64>(*res) == 42.0);

    auto cached = vm.call(require_fn.get(), vm.make_string(mod.path.string()));
    expect(cached.has_value() and aloe::value_as<aloe::F64>(*cached) == 42.0);
  };

  "type and arity errors"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    auto closure   = vm.make_handle(*vm.eval("|a, b| a + b"));
    auto native    = vm.make_handle(*vm.eval("@add2"));
    auto bad_type  = vm.call(aloe::value_real(1.0));
    auto bad_arity = vm.call(closure.get(), aloe::value_real(1.0));
    auto bad_nar   = vm.call(native.get(), aloe::value_real(1.0));

    expect(!bad_type.has_value() and bad_type.error().contains("type error: cannot call value of type real"));
    expect(!bad_arity.has_value() and bad_arity.error().contains("arity error: expected 2 arguments, got 1"));
    expect(!bad_nar.has_value() and bad_nar.error().contains("arity error: expected 2 arguments, got 1"));
  };
};

static ut::suite<"aux"> aux_suite = [] {
  using namespace ut;

  "string"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    auto res = vm.eval("@concat2(\"he\", \"llo\")");
    expect(res.has_value() and aloe::value_is<aloe::Type::String>(*res) and aloe::value_as<aloe::Str>(*res) == "hello");

    auto empty = vm.eval("@concat2(\"\", \"\")");
    expect(empty.has_value() and aloe::value_is<aloe::Type::String>(*empty) and aloe::value_as<aloe::Str>(*empty) == "");
  };

  "check variadic, span, and bool"_test = [] {
    auto vm = aloe::Vm::create();
    auto fn = vm.eval("|x| x");
    expect(fn.has_value());

    std::vector<aloe::Value> args = {
      aloe::value_null(), aloe::value_boolean(true), aloe::value_real(42.0), vm.make_string("tok"), *fn,
    };

    expect(aloe::aux::check(std::span<const aloe::Value>{}).has_value());
    auto bad_zero_arity = aloe::aux::check(args);
    expect(!bad_zero_arity.has_value() and bad_zero_arity.error().contains("arity error: expected 0 arguments, got 5"));

    expect(
      aloe::aux::check(args, aloe::Type::Null, aloe::Type::Boolean, aloe::Type::Real, aloe::Type::String, aloe::Type::Function).has_value()
    );

    const std::array expected = { aloe::Type::Null, aloe::Type::Boolean, aloe::Type::Real, aloe::Type::String, aloe::Type::Function };
    expect(aloe::aux::check(args, std::span<const aloe::Type>{ expected }).has_value());

    auto bad_type = aloe::aux::check(args, aloe::Type::Null, aloe::Type::Real, aloe::Type::Real, aloe::Type::String, aloe::Type::Function);
    expect(!bad_type.has_value() and bad_type.error().contains("expected (null, real, real, string, function)"));
    expect(!bad_type.has_value() and bad_type.error().contains("got (null, boolean, real, string, function)"));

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

static ut::suite<"errors"> errors_suite = [] {
  using namespace ut;

  "compile, runtime, and native error formatting"_test = [] {
    auto vm = aloe::Vm::create();
    bind_helpers(vm);

    auto bad_syntax = vm.eval("let = 1");
    expect(!bad_syntax.has_value());

    auto bad_rt = vm.eval("1 / 0");
    expect(!bad_rt.has_value() and bad_rt.error().contains("division by zero"));

    auto bad_native = vm.eval("@fail(\"boom\")");
    expect(!bad_native.has_value() and bad_native.error().contains("boom in @fail"));
    expect(!bad_native.has_value() and bad_native.error().contains("[<eval> 1 2]"));
  };
};

static ut::suite<"collections"> collections_suite = [] {
  using namespace ut;

  "vector api push/get/set/pop/concat"_test = [] {
    auto vm = aloe::Vm::create();
    vm.define("test_vec", 0, [](aloe::State* state, std::span<const aloe::Value>) -> aloe::RuntimeResult<aloe::Value> {
      auto v = aloe::aux::vector(state);
      expect(aloe::value_is<aloe::Type::Vector>(v));
      expect(aloe::vector_size(v) == 0u);
      expect(!aloe::vector_pop(state, v).has_value());

      // Push 0..1060 to cross 32, 64, 1024, 1056 boundaries
      for (aloe::I64 i = 0; i <= 1060; i++) {
        v = aloe::vector_push(state, v, aloe::value_integer(i));
      }
      expect(aloe::vector_size(v) == 1061u);

      // Persistent set in both root and tail
      auto v2 = aloe::vector_set(state, v, 0, aloe::value_integer(-1));
      auto v3 = aloe::vector_set(state, *v2, 1060, aloe::value_integer(-2));
      expect(v2.has_value() and v3.has_value());
      expect(!aloe::vector_set(state, v, 1061, aloe::value_integer(0)).has_value());
      expect(aloe::value_as<aloe::I64>(*aloe::vector_get(v, 0)) == 0);
      expect(aloe::value_as<aloe::I64>(*aloe::vector_get(*v3, 0)) == -1);
      expect(aloe::value_as<aloe::I64>(*aloe::vector_get(*v3, 1060)) == -2);

      // Pop all the way back down to 0 (exercises 1057->1056, 65->64, 33->32, 1->0)
      auto cur = *v3;
      for (aloe::I64 i = 1060; i >= 0; i--) {
        auto next = aloe::vector_pop(state, cur);
        expect(next.has_value());
        cur = *next;
        expect(aloe::vector_size(cur) == static_cast<aloe::U32>(i));
      }
      expect(!aloe::vector_pop(state, cur).has_value());

      auto a = aloe::aux::vector(state, std::array{ aloe::value_integer(1), aloe::value_integer(2) });
      auto b = aloe::aux::vector(state, std::array{ aloe::value_integer(3) });
      auto c = aloe::vector_concat(state, a, b);
      expect(aloe::vector_size(c) == 3u);
      return c;
    });

    auto res = vm.eval("@test_vec()");
    expect(res.has_value() and aloe::value_to_string(*res) == "[1, 2, 3]");
  };

  "hash api insert/lookup/remove"_test = [] {
    auto vm = aloe::Vm::create();
    vm.define("test_hash", 0, [](aloe::State* state, std::span<const aloe::Value>) -> aloe::RuntimeResult<aloe::Value> {
      auto h = aloe::aux::hash(state);
      expect(aloe::value_is<aloe::Type::Hash>(h));
      expect(aloe::hash_size(h) == 0u);
      expect(!aloe::hash_lookup(h, aloe::value_integer(0)).has_value());

      // Remove from empty map
      h = aloe::hash_remove(state, h, aloe::value_integer(0));
      expect(aloe::hash_size(h) == 0u);

      // Insert 200 entries across multiple CHAMP levels
      for (aloe::I64 i = 0; i < 200; i++) {
        h = aloe::hash_insert(state, h, aloe::value_integer(i), aloe::value_integer(i * 10));
      }
      expect(aloe::hash_size(h) == 200u);

      // Missing key remove is a no-op
      h = aloe::hash_remove(state, h, aloe::value_integer(999));
      expect(aloe::hash_size(h) == 200u);

      // Overwrite preserves size
      h = aloe::hash_insert(state, h, aloe::value_integer(42), aloe::value_integer(4242));
      expect(aloe::hash_size(h) == 200u);
      expect(aloe::value_as<aloe::I64>(*aloe::hash_lookup(h, aloe::value_integer(42))) == 4242);

      // Remove 199 entries down to 1 (exercises singleton bubbling + root re-anchor!)
      for (aloe::I64 i = 0; i < 199; i++) {
        h = aloe::hash_remove(state, h, aloe::value_integer(i));
        expect(aloe::hash_size(h) == static_cast<aloe::U32>(199 - i));
        expect(!aloe::hash_lookup(h, aloe::value_integer(i)).has_value());
      }
      expect(aloe::hash_size(h) == 1u);
      expect(aloe::value_as<aloe::I64>(*aloe::hash_lookup(h, aloe::value_integer(199))) == 1990);

      // Remove final entry
      auto empty = aloe::hash_remove(state, h, aloe::value_integer(199));
      expect(aloe::hash_size(empty) == 0u);
      expect(!aloe::hash_lookup(empty, aloe::value_integer(199)).has_value());

      return h;
    });

    auto res = vm.eval("@test_hash()");
    expect(res.has_value() and aloe::value_to_string(*res) == "#{199: 1990}");
  };
};
