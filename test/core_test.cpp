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
        .expected = "null",
      },
      {
        .input    = R"(@assert(1, "ok"))",
        .expected = "null",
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
        .input    = R"(@assert(null, "boom"))",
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

  "refcell"_test = [] {
    Test ok[]{
      {
        .input    = "let c = @refcellNew(1); @refcellGet(c)",
        .expected = "1",
      },
      {
        .input    = "let c = @refcellNew(1); let old = @refcellSet(c, 2); (old, @refcellGet(c))",
        .expected = "(1, 2)",
      },
      {
        .input    = "let a = @refcellNew(1); let b = @refcellNew(2); @refcellSwap(a, b); (@refcellGet(a), @refcellGet(b))",
        .expected = "(2, 1)",
      },
      {
        .input    = "let c = @refcellNew(null); @refcellSet(c, c); @toString(c)",
        .expected = "<refcell>",
      },
      {
        .input = R"(
          let make = || {
            let n = @refcellNew(0)
            || {
              @refcellSet(n, @refcellGet(n) + 1)
              @refcellGet(n)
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
        .input    = "@refcellGet(1)",
        .expected = "type error",
      },
      {
        .input    = "@refcellSet(1, 2)",
        .expected = "type error",
      },
      {
        .input    = "@refcellSwap(1, @refcellNew(2))",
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
        .input    = "@pairNew(1, 2)",
        .expected = "(1, 2)",
      },
      {
        .input    = "@pairFst(@pairNew(1, 2))",
        .expected = "1",
      },
      {
        .input    = "@pairSnd(@pairNew(1, 2))",
        .expected = "2",
      },
      {
        .input    = "@pairSwap(@pairNew(1, 2))",
        .expected = "(2, 1)",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = "@pairFst(1)",
        .expected = "type error",
      },
      {
        .input    = "@pairSnd(1)",
        .expected = "type error",
      },
      {
        .input    = "@pairSwap(1)",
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
        .input    = "@vectorPush([1, 2], 3)",
        .expected = "[1, 2, 3]",
      },
      {
        .input    = "@vectorPop([1, 2, 3])",
        .expected = "[1, 2]",
      },
      {
        .input    = "@vectorSet([1, 2, 3], 1, 4)",
        .expected = "[1, 4, 3]",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = "@vectorPop([])",
        .expected = "value error",
      },
      {
        .input    = "@vectorSet([1, 2], 2, 3)",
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
        .input    = "@hashInsert(#{}, :a, 1)",
        .expected = "#{a: 1}",
      },
      {
        .input    = "@hashLookup(#{ a: 1 }, :a)",
        .expected = "(some, 1)",
      },
      {
        .input    = "@hashLookup(#{ a: 1 }, :b)",
        .expected = "null",
      },
      {
        .input    = "@hashMember(#{ a: 1 }, :a)",
        .expected = "true",
      },
      {
        .input    = "@hashMember(#{ a: 1 }, :b)",
        .expected = "false",
      },
      {
        .input    = "@hashRemove(#{ a: 1 }, :a)",
        .expected = "#{}",
      },
      {
        .input    = "@hashKeys(#{ a: 1 })",
        .expected = "[a]",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    auto bad = test_vm().eval("@hashKeys(1)");
    expect(!bad.has_value() and bad.error().contains("type error"));
  };

  "string"_test = [] {
    Test ok[]{
      {
        .input    = R"(@stringContains("aloe", "lo"))",
        .expected = "true",
      },
      {
        .input    = R"(@stringContains("aloe", "zz"))",
        .expected = "false",
      },
      {
        .input    = R"(@stringStartsWith("aloe", "al"))",
        .expected = "true",
      },
      {
        .input    = R"(@stringStartsWith("aloe", "oe"))",
        .expected = "false",
      },
      {
        .input    = R"(@stringEndsWith("aloe", "oe"))",
        .expected = "true",
      },
      {
        .input    = R"(@stringEndsWith("aloe", "al"))",
        .expected = "false",
      },
      {
        .input    = R"(@stringIndexOf("aloe", "lo"))",
        .expected = "1",
      },
      {
        .input    = R"(@stringIndexOf("aloe", "zz"))",
        .expected = "null",
      },
      {
        .input    = R"(@stringSlice("aloe", 1, 3))",
        .expected = "lo",
      },
      {
        .input    = R"(@stringSlice("aloe", 0, 4))",
        .expected = "aloe",
      },
      {
        .input    = R"(@stringSlice("aloe", 2, 2))",
        .expected = "",
      },
      {
        .input    = R"(@stringTrim("  aloe  "))",
        .expected = "aloe",
      },
      {
        .input    = R"(@stringTrim("   "))",
        .expected = "",
      },
      {
        .input    = R"(@stringTrimStart("  aloe  "))",
        .expected = "aloe  ",
      },
      {
        .input    = R"(@stringTrimEnd("  aloe  "))",
        .expected = "  aloe",
      },
      {
        .input    = R"(@stringToUpper("aloe"))",
        .expected = "ALOE",
      },
      {
        .input    = R"(@stringToLower("ALOE"))",
        .expected = "aloe",
      },
      {
        .input    = R"(@stringReplace("a-b-c", "-", ":"))",
        .expected = "a:b:c",
      },
      {
        .input    = R"(@stringReplace("aloe", "", ":"))",
        .expected = "aloe",
      },
      {
        .input    = R"(@stringReplace("aloe", "z", "x"))",
        .expected = "aloe",
      },
      {
        .input    = R"(@stringRepeat("a", 3))",
        .expected = "aaa",
      },
      {
        .input    = R"(@stringRepeat("a", 0))",
        .expected = "",
      },
      {
        .input    = R"(@stringRepeat("", 3))",
        .expected = "",
      },
      {
        .input    = R"(@stringCharAt("aloe", 0))",
        .expected = "a",
      },
      {
        .input    = R"(@stringCharAt("aloe", 3))",
        .expected = "e",
      },
      {
        .input    = R"(@stringSplit("a,b,c", ","))",
        .expected = "[a, b, c]",
      },
      {
        .input    = R"(@stringSplit("abc", ""))",
        .expected = "[a, b, c]",
      },
      {
        .input    = R"(@stringJoin(["a", "b", "c"], ","))",
        .expected = "a,b,c",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = R"(@stringContains(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@stringStartsWith(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@stringEndsWith(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@stringIndexOf(1, "a"))",
        .expected = "type error",
      },
      {
        .input    = R"(@stringSlice("aloe", 3, 1))",
        .expected = "index error",
      },
      {
        .input    = R"(@stringSlice("aloe", -1, 2))",
        .expected = "index error",
      },
      {
        .input    = R"(@stringSlice("aloe", 0, 9))",
        .expected = "index error",
      },
      {
        .input    = "@stringSlice(1, 0, 1)",
        .expected = "type error",
      },
      {
        .input    = "@stringTrim(1)",
        .expected = "type error",
      },
      {
        .input    = "@stringTrimStart(1)",
        .expected = "type error",
      },
      {
        .input    = "@stringTrimEnd(1)",
        .expected = "type error",
      },
      {
        .input    = "@stringToUpper(1)",
        .expected = "type error",
      },
      {
        .input    = "@stringToLower(1)",
        .expected = "type error",
      },
      {
        .input    = R"(@stringReplace(1, "a", "b"))",
        .expected = "type error",
      },
      {
        .input    = R"(@stringRepeat("a", -1))",
        .expected = "value error",
      },
      {
        .input    = R"(@stringRepeat("a", 1.5))",
        .expected = "type error",
      },
      {
        .input    = "@stringRepeat(1, 2)",
        .expected = "type error",
      },
      {
        .input    = R"(@stringCharAt("aloe", -1))",
        .expected = "index error",
      },
      {
        .input    = R"(@stringCharAt("aloe", 4))",
        .expected = "index error",
      },
      {
        .input    = R"(@stringCharAt("aloe", 1.5))",
        .expected = "type error",
      },
      {
        .input    = "@stringCharAt(1, 0)",
        .expected = "type error",
      },
      {
        .input    = R"(@stringJoin([1], ","))",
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
        .input    = "@type(null)",
        .expected = "null",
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
        .expected = "refcell",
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
        .input    = "@toString(null)",
        .expected = "null",
      },
      {
        .input    = "@toString(true)",
        .expected = "true",
      },
      {
        .input    = "@toString(1)",
        .expected = "1",
      },
      {
        .input    = R"(@toString("aloe"))",
        .expected = "aloe",
      },
      {
        .input    = "@toString([])",
        .expected = "[]",
      },
      {
        .input    = "@toString([1, 2])",
        .expected = "[1, 2]",
      },
      {
        .input    = "@toInteger(1)",
        .expected = "1",
      },
      {
        .input    = "@toInteger(1.9)",
        .expected = "1",
      },
      {
        .input    = R"(@toInteger("-3"))",
        .expected = "-3",
      },
      {
        .input    = "@toReal(1)",
        .expected = "1",
      },
      {
        .input    = "@toReal(1.5)",
        .expected = "1.5",
      },
      {
        .input    = R"(@toReal("1.5"))",
        .expected = "1.5",
      },
      {
        .input    = "@toVector([1, 2])",
        .expected = "[1, 2]",
      },
      {
        .input    = R"(@toVector("abc"))",
        .expected = "[a, b, c]",
      },
      {
        .input    = "@toVector(#{ a: 1 })",
        .expected = "[(a, 1)]",
      },
      {
        .input    = "@toHash([(:a, 1)])",
        .expected = "#{a: 1}",
      },
      {
        .input    = "@toHash(#{ a: 1 })",
        .expected = "#{a: 1}",
      },
    };

    for (const auto& tt : ok) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }

    Test err[]{
      {
        .input    = "@toInteger(true)",
        .expected = "type error",
      },
      {
        .input    = "@toInteger(null)",
        .expected = "type error",
      },
      {
        .input    = R"(@toInteger("1.5"))",
        .expected = "value error",
      },
      {
        .input    = R"(@toInteger("99999999999999999999999"))",
        .expected = "value error",
      },
      {
        .input    = "@toReal(true)",
        .expected = "type error",
      },
      {
        .input    = "@toReal(null)",
        .expected = "type error",
      },
      {
        .input    = R"(@toReal(""))",
        .expected = "value error",
      },
      {
        .input    = R"(@toReal("abc"))",
        .expected = "value error",
      },
      {
        .input    = R"(@toReal("1.5x"))",
        .expected = "value error",
      },
      {
        .input    = "@toVector(1)",
        .expected = "type error",
      },
      {
        .input    = "@toHash([1])",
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
        .input    = "@minInt()",
        .expected = "-9223372036854775808",
      },
      {
        .input    = "@maxInt()",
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
