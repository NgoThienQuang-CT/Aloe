#include <boost/ut.hpp>

#include "aloe.h"

namespace ut = boost::ut;

namespace {

struct Test {
  aloe::Str input;
  aloe::Str expected;
};

auto test_vm() -> aloe::Vm& {
  static auto vm = aloe::Vm{};
  return vm;
}

}  // namespace

static ut::suite<"core"> core_suite = [] {
  using namespace ut;

  "assert"_test = [] {
    Test ok[]{
      {
        .input    = R"(@assert(true, "ok"))",
        .expected = "nil",
      },
      {
        .input    = R"(@assert(1, "ok"))",
        .expected = "nil",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = R"(@assert(false, "boom"))",
        .expected = "boom",
      },
      {
        .input    = R"(@assert(nil, "boom"))",
        .expected = "boom",
      },
      {
        .input    = "@assert(false, 1)",
        .expected = "type error",
      },
      {
        .input    = R"(@panic("boom"))",
        .expected = "boom",
      },
      {
        .input    = "@panic(1)",
        .expected = "type error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };

  "ref"_test = [] {
    Test ok[]{
      {
        .input    = "let c = @ref_new(1); @ref_get(c)",
        .expected = "1",
      },
      {
        .input    = "let c = @ref_new(1); let old = @ref_set(c, 2); (old, @ref_get(c))",
        .expected = "(1, 2)",
      },
      {
        .input    = "let a = @ref_new(1); let b = @ref_new(2); @ref_swap(a, b); (@ref_get(a), @ref_get(b))",
        .expected = "(2, 1)",
      },
      {
        .input    = "let c = @ref_new(nil); @ref_set(c, c); @to_string(c)",
        .expected = "<ref>",
      },
      {
        .input = R"(
          let make = || {
            let n = @ref_new(0)
            || {
              @ref_set(n, @ref_get(n) + 1)
              @ref_get(n)
            }
          }
          let inc = make()
          inc()
          inc()
        )",
        .expected = "2",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = "@ref_get(1)",
        .expected = "type error",
      },
      {
        .input    = "@ref_set(1, 2)",
        .expected = "type error",
      },
      {
        .input    = "@ref_swap(1, @ref_new(2))",
        .expected = "type error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };

  "pair"_test = [] {
    Test ok[]{
      {
        .input    = "@pair_new(1, 2)",
        .expected = "(1, 2)",
      },
      {
        .input    = "@pair_fst(@pair_new(1, 2))",
        .expected = "1",
      },
      {
        .input    = "@pair_snd(@pair_new(1, 2))",
        .expected = "2",
      },
      {
        .input    = "@pair_swap(@pair_new(1, 2))",
        .expected = "(2, 1)",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = "@pair_fst(1)",
        .expected = "type error",
      },
      {
        .input    = "@pair_snd(1)",
        .expected = "type error",
      },
      {
        .input    = "@pair_swap(1)",
        .expected = "type error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };

  "vector"_test = [] {
    Test ok[]{
      {
        .input    = "@vector_push([1, 2], 3)",
        .expected = "[1, 2, 3]",
      },
      {
        .input    = "@vector_pop([1, 2, 3])",
        .expected = "[1, 2]",
      },
      {
        .input    = "@vector_set([1, 2, 3], 1, 4)",
        .expected = "[1, 4, 3]",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = "@vector_pop([])",
        .expected = "value error",
      },
      {
        .input    = "@vector_set([1, 2], 2, 3)",
        .expected = "index error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };

  "hash"_test = [] {
    Test ok[]{
      {
        .input    = "@hash_insert(#{}, :a, 1)",
        .expected = "#{a: 1}",
      },
      {
        .input    = "@hash_lookup(#{ a: 1 }, :a)",
        .expected = "(some, 1)",
      },
      {
        .input    = "@hash_lookup(#{ a: 1 }, :b)",
        .expected = "nil",
      },
      {
        .input    = "@hash_member(#{ a: 1 }, :a)",
        .expected = "true",
      },
      {
        .input    = "@hash_member(#{ a: 1 }, :b)",
        .expected = "false",
      },
      {
        .input    = "@hash_remove(#{ a: 1 }, :a)",
        .expected = "#{}",
      },
      {
        .input    = "@hash_keys(#{ a: 1 })",
        .expected = "[a]",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    auto bad = test_vm().eval("@hash_keys(1)");
    expect(!bad.has_value() and bad.error().contains("type error"));
  };

  "string"_test = [] {
    Test ok[]{
      {
        .input    = R"(@string_contains("aloe", "lo"))",
        .expected = "true",
      },
      {
        .input    = R"(@string_contains("aloe", "zz"))",
        .expected = "false",
      },
      {
        .input    = R"(@string_starts_with("aloe", "al"))",
        .expected = "true",
      },
      {
        .input    = R"(@string_starts_with("aloe", "oe"))",
        .expected = "false",
      },
      {
        .input    = R"(@string_ends_with("aloe", "oe"))",
        .expected = "true",
      },
      {
        .input    = R"(@string_ends_with("aloe", "al"))",
        .expected = "false",
      },
      {
        .input    = R"(@string_index_of("aloe", "lo"))",
        .expected = "1",
      },
      {
        .input    = R"(@string_index_of("aloe", "zz"))",
        .expected = "nil",
      },
      {
        .input    = R"(@string_slice("aloe", 1, 3))",
        .expected = "lo",
      },
      {
        .input    = R"(@string_slice("aloe", 0, 4))",
        .expected = "aloe",
      },
      {
        .input    = R"(@string_slice("aloe", 2, 2))",
        .expected = "",
      },
      {
        .input    = R"(@string_trim("  aloe  "))",
        .expected = "aloe",
      },
      {
        .input    = R"(@string_trim("   "))",
        .expected = "",
      },
      {
        .input    = R"(@string_trim_start("  aloe  "))",
        .expected = "aloe  ",
      },
      {
        .input    = R"(@string_trim_end("  aloe  "))",
        .expected = "  aloe",
      },
      {
        .input    = R"(@string_to_upper("aloe"))",
        .expected = "ALOE",
      },
      {
        .input    = R"(@string_to_lower("ALOE"))",
        .expected = "aloe",
      },
      {
        .input    = R"(@string_replace("a-b-c", "-", ":"))",
        .expected = "a:b:c",
      },
      {
        .input    = R"(@string_replace("aloe", "", ":"))",
        .expected = "aloe",
      },
      {
        .input    = R"(@string_replace("aloe", "z", "x"))",
        .expected = "aloe",
      },
      {
        .input    = R"(@string_repeat("a", 3))",
        .expected = "aaa",
      },
      {
        .input    = R"(@string_repeat("a", 0))",
        .expected = "",
      },
      {
        .input    = R"(@string_repeat("", 3))",
        .expected = "",
      },
      {
        .input    = R"(@string_char_at("aloe", 0))",
        .expected = "a",
      },
      {
        .input    = R"(@string_char_at("aloe", 3))",
        .expected = "e",
      },
      {
        .input    = R"(@string_split("a,b,c", ","))",
        .expected = "[a, b, c]",
      },
      {
        .input    = R"(@string_split("abc", ""))",
        .expected = "[a, b, c]",
      },
      {
        .input    = R"(@string_join(["a", "b", "c"], ","))",
        .expected = "a,b,c",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = R"(@string_contains(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@string_starts_with(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@string_ends_with(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@string_index_of(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@string_slice("aloe", 3, 1))",
        .expected = "index error",
      },
      {
        .input    = R"(@string_slice("aloe", -1, 2))",
        .expected = "index error",
      },
      {
        .input    = R"(@string_slice("aloe", 0, 9))",
        .expected = "index error",
      },
      {
        .input    = "@string_slice(1, 0, 1)",
        .expected = "type error",
      },
      {
        .input    = "@string_trim(1)",
        .expected = "type error",
      },
      {
        .input    = "@string_trim_start(1)",
        .expected = "type error",
      },
      {
        .input    = "@string_trim_end(1)",
        .expected = "type error",
      },
      {
        .input    = "@string_to_upper(1)",
        .expected = "type error",
      },
      {
        .input    = "@string_to_lower(1)",
        .expected = "type error",
      },
      {
        .input    = R"(@string_replace(1, "a", "b"))",
        .expected = "type error",
      },
      {
        .input    = R"(@string_repeat("a", -1))",
        .expected = "value error",
      },
      {
        .input    = R"(@string_repeat("a", 1.5))",
        .expected = "type error",
      },
      {
        .input    = "@string_repeat(1, 2)",
        .expected = "type error",
      },
      {
        .input    = R"(@string_char_at("aloe", -1))",
        .expected = "index error",
      },
      {
        .input    = R"(@string_char_at("aloe", 4))",
        .expected = "index error",
      },
      {
        .input    = R"(@string_char_at("aloe", 1.5))",
        .expected = "type error",
      },
      {
        .input    = "@string_char_at(1, 0)",
        .expected = "type error",
      },
      {
        .input    = R"(@string_join([1], ","))",
        .expected = "type error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };

  "type"_test = [] {
    Test ok[]{
      {
        .input    = "@type(nil)",
        .expected = "nil",
      },
      {
        .input    = "@type(true)",
        .expected = "boolean",
      },
      {
        .input    = "@type(1)",
        .expected = "integer",
      },
      {
        .input    = "@type(1.5)",
        .expected = "real",
      },
      {
        .input    = R"(@type("a"))",
        .expected = "string",
      },
      {
        .input    = "@type(|| 1)",
        .expected = "function",
      },
      {
        .input    = "@type(@type)",
        .expected = "function",
      },
      {
        .input    = "@type(ref 1)",
        .expected = "ref",
      },
      {
        .input    = "@type((1, 2))",
        .expected = "pair",
      },
      {
        .input    = "@type([1, 2])",
        .expected = "vector",
      },
      {
        .input    = "@type(#{})",
        .expected = "hash",
      },
      {
        .input    = R"(@length("abc"))",
        .expected = "3",
      },
      {
        .input    = "@length([1, 2, 3])",
        .expected = "3",
      },
      {
        .input    = "@length(#{ a: 1, b: 2 })",
        .expected = "2",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    auto bad = test_vm().eval("@length(1)");
    expect(!bad.has_value() and bad.error().contains("type error"));
  };

  "convert"_test = [] {
    Test ok[]{
      {
        .input    = "@to_string(nil)",
        .expected = "nil",
      },
      {
        .input    = "@to_string(true)",
        .expected = "true",
      },
      {
        .input    = "@to_string(1)",
        .expected = "1",
      },
      {
        .input    = R"(@to_string("aloe"))",
        .expected = "aloe",
      },
      {
        .input    = "@to_string([])",
        .expected = "[]",
      },
      {
        .input    = "@to_string([1, 2])",
        .expected = "[1, 2]",
      },
      {
        .input    = "@to_integer(1)",
        .expected = "1",
      },
      {
        .input    = "@to_integer(1.9)",
        .expected = "1",
      },
      {
        .input    = R"(@to_integer("-3"))",
        .expected = "-3",
      },
      {
        .input    = "@to_real(1)",
        .expected = "1",
      },
      {
        .input    = "@to_real(1.5)",
        .expected = "1.5",
      },
      {
        .input    = R"(@to_real("1.5"))",
        .expected = "1.5",
      },
      {
        .input    = "@to_vector([1, 2])",
        .expected = "[1, 2]",
      },
      {
        .input    = R"(@to_vector("abc"))",
        .expected = "[a, b, c]",
      },
      {
        .input    = "@to_vector(#{ a: 1 })",
        .expected = "[(a, 1)]",
      },
      {
        .input    = "@to_hash([(:a, 1)])",
        .expected = "#{a: 1}",
      },
      {
        .input    = "@to_hash(#{ a: 1 })",
        .expected = "#{a: 1}",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = "@to_integer(true)",
        .expected = "type error",
      },
      {
        .input    = "@to_integer(nil)",
        .expected = "type error",
      },
      {
        .input    = R"(@to_integer("1.5"))",
        .expected = "value error",
      },
      {
        .input    = R"(@to_integer("99999999999999999999999"))",
        .expected = "value error",
      },
      {
        .input    = "@to_real(true)",
        .expected = "type error",
      },
      {
        .input    = "@to_real(nil)",
        .expected = "type error",
      },
      {
        .input    = R"(@to_real(""))",
        .expected = "value error",
      },
      {
        .input    = R"(@to_real("abc"))",
        .expected = "value error",
      },
      {
        .input    = R"(@to_real("1.5x"))",
        .expected = "value error",
      },
      {
        .input    = "@to_vector(1)",
        .expected = "type error",
      },
      {
        .input    = "@to_hash([1])",
        .expected = "type error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };

  "math"_test = [] {
    Test ok[]{
      {
        .input    = "@abs(-1)",
        .expected = "1",
      },
      {
        .input    = "@abs(1)",
        .expected = "1",
      },
      {
        .input    = "@abs(-1.5)",
        .expected = "1.5",
      },
      {
        .input    = "@min(1, 2)",
        .expected = "1",
      },
      {
        .input    = "@min(1.5, 2)",
        .expected = "1.5",
      },
      {
        .input    = "@max(1, 2)",
        .expected = "2",
      },
      {
        .input    = "@floor(1.9)",
        .expected = "1",
      },
      {
        .input    = "@floor(-1.1)",
        .expected = "-2",
      },
      {
        .input    = "@floor(2)",
        .expected = "2",
      },
      {
        .input    = "@ceil(1.1)",
        .expected = "2",
      },
      {
        .input    = "@ceil(-1.9)",
        .expected = "-1",
      },
      {
        .input    = "@ceil(2)",
        .expected = "2",
      },
      {
        .input    = "@pow(2, 3)",
        .expected = "8",
      },
      {
        .input    = "@pow(4, 0.5)",
        .expected = "2",
      },
      {
        .input    = "@sqrt(9)",
        .expected = "3",
      },
      {
        .input    = "@log(1)",
        .expected = "0",
      },
      {
        .input    = "@log(@e())",
        .expected = "1",
      },
      {
        .input    = "@log10(100)",
        .expected = "2",
      },
      {
        .input    = "@max(1, 2.5)",
        .expected = "2.5",
      },
      {
        .input    = "@pi()",
        .expected = "3.141592653589793",
      },
      {
        .input    = "@e()",
        .expected = "2.718281828459045",
      },
      {
        .input    = "@min_int()",
        .expected = "-9223372036854775808",
      },
      {
        .input    = "@max_int()",
        .expected = "9223372036854775807",
      },
      {
        .input    = "let r = @rand(); r >= 0.0 and r < 1.0",
        .expected = "true",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = R"(@abs("a"))",
        .expected = "type error",
      },
      {
        .input    = "@abs(-9223372036854775807 - 1)",
        .expected = "integer overflow",
      },
      {
        .input    = R"(@min("a", 1))",
        .expected = "type error",
      },
      {
        .input    = R"(@max(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@floor("a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@ceil("a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@pow("a", 2))",
        .expected = "type error",
      },
      {
        .input    = "@pow(-1, 0.5)",
        .expected = "not a number result",
      },
      {
        .input    = "@pow(10, 1000)",
        .expected = "numeric overflow",
      },
      {
        .input    = R"(@sqrt("a"))",
        .expected = "type error",
      },
      {
        .input    = "@sqrt(-1)",
        .expected = "arithmetic error",
      },
      {
        .input    = R"(@log("a"))",
        .expected = "type error",
      },
      {
        .input    = "@log(0)",
        .expected = "arithmetic error",
      },
      {
        .input    = R"(@log10("a"))",
        .expected = "type error",
      },
      {
        .input    = "@log10(-1)",
        .expected = "arithmetic error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };

  "runtime"_test = [] {
    auto t = test_vm().eval("@clock()");
    expect(t.has_value() and t->is(aloe::Type::Real));

    auto req = test_vm().eval(R"(
      let v = @require("vector")
      let m = @require("math")
      (v.length([1, 2]), m.abs(-3))
    )");
    expect(req.has_value() and req->to_string() == "(2, 3)");

    auto try_res = test_vm().eval(R"(
      let (t1, v1) = @try(|| 1)
      let (t2, _)  = @try(|| 1 / 0)
      (t1, v1, t2)
    )");
    expect(try_res.has_value() and try_res->to_string() == "(ok, (1, err))");

    auto ast_res = test_vm().eval(R"(@ast("let x = 1 + 2 * 3"))");
    expect(ast_res.has_value() and ast_res->as_str() == "(define x (+ 1 (* 2 3)))");

    auto ast_eq = test_vm().eval(R"(@ast("1 == 2"))");
    expect(ast_eq.has_value() and ast_eq->as_str() == "(expr (== 1 2))");

    auto ast_ext = test_vm().eval(R"code(@ast("@print(1)"))code");
    expect(ast_ext.has_value() and ast_ext->as_str() == "(expr ((extern print) 1))");

    auto ast_bad = test_vm().eval(R"(@ast("let = 1"))");
    expect(!ast_bad.has_value());

    auto compile_res = test_vm().eval(R"(let f = @compile("1 + 2"); f())");
    expect(compile_res.has_value() and compile_res->to_string() == "3");

    auto compile_multi = test_vm().eval(R"(
      let f1 = @compile("1")
      let f2 = @compile("2")
      (f1(), f2())
    )");
    expect(compile_multi.has_value() and compile_multi->to_string() == "(1, 2)");

    auto compile_closure = test_vm().eval(R"(
      let f = @compile("let x = 1; |y| x + y")
      f()(2)
    )");
    expect(compile_closure.has_value() and compile_closure->to_string() == "3");

    auto eval_res = test_vm().eval(R"(@eval("let x = 1; x + 2"))");
    expect(eval_res.has_value() and eval_res->to_string() == "3");

    auto try_eval = test_vm().eval(R"(let (tag, _) = @try(|| @eval("1 / 0")); tag)");
    expect(try_eval.has_value() and try_eval->as_str() == "err");

    Test err[]{
      {
        .input    = "@ast(1)",
        .expected = "type error",
      },
      {
        .input    = "@compile(1)",
        .expected = "type error",
      },
      {
        .input    = R"(@compile("let = 1"))",
        .expected = "error:",
      },
      {
        .input    = "@eval(1)",
        .expected = "type error",
      },
      {
        .input    = R"(@eval("let = 1"))",
        .expected = "error:",
      },
      {
        .input    = R"(@eval("1 / 0"))",
        .expected = "division by zero",
      },
      {
        .input    = "@require(1)",
        .expected = "type error",
      },
      {
        .input    = R"(@require("missing_module"))",
        .expected = "error opening",
      },
      {
        .input    = "@try(1)",
        .expected = "type error",
      },
    };

    for (const auto& tt : err) {
      auto result = test_vm().eval(tt.input);
      expect(!result.has_value() and result.error().contains(tt.expected));
    }
  };
};
