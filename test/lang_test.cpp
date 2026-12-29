#include <boost/ut.hpp>

#include "aloe.h"

namespace ut = boost::ut;

namespace {

struct Test {
  aloe::Str input;
  aloe::Str expected;
};

auto test_vm() -> aloe::Vm& {
  static auto vm = [] {
    auto vm = aloe::Vm{};
    vm.define("test_add2", 2, [](aloe::State*, aloe::Args args) -> aloe::Result<aloe::Value> {
      return aloe::aux::check(args, aloe::Type::Integer, aloe::Type::Integer).transform([&](aloe::Unit) {
        return aloe::value_integer(args[0].as_i64() + args[1].as_i64());
      });
    });
    return vm;
  }();
  return vm;
}

}  // namespace

static ut::suite<"lang"> lang_suite = [] {
  using namespace ut;

  "primitive"_test = [] {
    "null"_test = [] {
      auto result = test_vm().eval("null");
      expect(result.has_value() and result->to_string() == "null");
    };

    "bool"_test = [] {
      Test tests[]{
        {
          .input    = "true",
          .expected = "true",
        },
        {
          .input    = "false",
          .expected = "false",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "integer"_test = [] {
      Test tests[]{
        {
          .input    = "0",
          .expected = "0",
        },
        {
          .input    = "1",
          .expected = "1",
        },
        {
          .input    = "-7",
          .expected = "-7",
        },
        {
          .input    = "9223372036854775807",
          .expected = "9223372036854775807",
        },
        {
          .input    = "-9223372036854775807 - 1",
          .expected = "-9223372036854775808",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "real"_test = [] {
      Test tests[]{
        {
          .input    = "0.0",
          .expected = "0",
        },
        {
          .input    = "1.5",
          .expected = "1.5",
        },
        {
          .input    = "-3.25",
          .expected = "-3.25",
        },
        {
          .input    = "3.14159",
          .expected = "3.14159",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "string"_test = [] {
      Test tests[]{
        {
          .input    = R"("")",
          .expected = "",
        },
        {
          .input    = R"("a")",
          .expected = "a",
        },
        {
          .input    = R"("aloe")",
          .expected = "aloe",
        },
        {
          .input    = R"("a\nb\tc\r\"\\")",
          .expected = "a\nb\tc\r\"\\",
        },
        {
          .input    = R"("\\n")",
          .expected = R"(\n)",
        },
        {
          .input    = "\"a\\\nb\"",
          .expected = "ab",
        },
        {
          .input    = "\"a\\\r\nb\"",
          .expected = "ab",
        },
        {
          .input    = ":ok",
          .expected = "ok",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };
  };

  "compound"_test = [] {
    "pair"_test = [] {
      Test tests[]{
        {
          .input    = "(1, 2)",
          .expected = "(1, 2)",
        },
        {
          .input    = "(1, (2, 3))",
          .expected = "(1, (2, 3))",
        },
        {
          .input    = "(1, 2, 3)",
          .expected = "(1, (2, 3))",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "vector"_test = [] {
      Test tests[]{
        {
          .input    = "[]",
          .expected = "[]",
        },
        {
          .input    = "[1]",
          .expected = "[1]",
        },
        {
          .input    = "[1, 2, 3]",
          .expected = "[1, 2, 3]",
        },
        {
          .input    = "[1, 2,]",
          .expected = "[1, 2]",
        },
        {
          .input    = "[[1, 2], [3]]",
          .expected = "[[1, 2], [3]]",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "hash"_test = [] {
      Test tests[]{
        {
          .input    = "#{}",
          .expected = "#{}",
        },
        {
          .input    = "#{a: 1}",
          .expected = "#{a: 1}",
        },
        {
          .input    = "#{1: 2}",
          .expected = "#{1: 2}",
        },
        {
          .input    = "#{[1, 2]: :ok}",
          .expected = "#{[1, 2]: ok}",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "refcell"_test = [] {
      Test tests[]{
        {
          .input    = "ref 1",
          .expected = "<refcell>",
        },
        {
          .input    = "ref null",
          .expected = "<refcell>",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };
  };

  "function"_test = [] {
    Test tests[]{
      {
        .input    = "|| 1",
        .expected = "<fn <anonymous>>",
      },
      {
        .input    = "|x| x",
        .expected = "<fn <anonymous>>",
      },
      {
        .input    = "|a, b| a + b",
        .expected = "<fn <anonymous>>",
      },
      {
        .input    = "|_, x| x",
        .expected = "<fn <anonymous>>",
      },
      {
        .input    = "|x| |y| x + y",
        .expected = "<fn <anonymous>>",
      },
      {
        .input    = "|| { let x = 1; x }",
        .expected = "<fn <anonymous>>",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "extern"_test = [] {
    Test tests[]{
      {
        .input    = "@test_add2",
        .expected = "<fn test_add2>",
      },
      {
        .input    = "@length",
        .expected = "<fn length>",
      },
      {
        .input    = "@type",
        .expected = "<fn type>",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "prefix"_test = [] {
    "neg"_test = [] {
      Test tests[]{
        {
          .input    = "-0",
          .expected = "0",
        },
        {
          .input    = "-7",
          .expected = "-7",
        },
        {
          .input    = "--7",
          .expected = "7",
        },
        {
          .input    = "-3.5",
          .expected = "-3.5",
        },
        {
          .input    = "--3.5",
          .expected = "3.5",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "not"_test = [] {
      Test tests[]{
        {
          .input    = "!true",
          .expected = "false",
        },
        {
          .input    = "!false",
          .expected = "true",
        },
        {
          .input    = "!null",
          .expected = "true",
        },
        {
          .input    = "!0",
          .expected = "false",
        },
        {
          .input    = "!1",
          .expected = "false",
        },
        {
          .input    = R"(!"")",
          .expected = "false",
        },
        {
          .input    = R"(!"a")",
          .expected = "false",
        },
        {
          .input    = "!!true",
          .expected = "true",
        },
        {
          .input    = "!!false",
          .expected = "false",
        },
        {
          .input    = "!!null",
          .expected = "false",
        },
        {
          .input    = "!!5",
          .expected = "true",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };
  };

  "infix"_test = [] {
    "arithmetic"_test = [] {
      Test tests[]{
        {
          .input    = "1 + 2",
          .expected = "3",
        },
        {
          .input    = "1.5 + 2",
          .expected = "3.5",
        },
        {
          .input    = "1 + 2.5",
          .expected = "3.5",
        },
        {
          .input    = "1.5 + 2.5",
          .expected = "4",
        },
        {
          .input    = "1 - 2",
          .expected = "-1",
        },
        {
          .input    = "1.5 - 2",
          .expected = "-0.5",
        },
        {
          .input    = "1 - 2.5",
          .expected = "-1.5",
        },
        {
          .input    = "1.5 - 2.5",
          .expected = "-1",
        },
        {
          .input    = "1 * 2",
          .expected = "2",
        },
        {
          .input    = "1.5 * 2",
          .expected = "3",
        },
        {
          .input    = "1 * 2.5",
          .expected = "2.5",
        },
        {
          .input    = "1.5 * 2.5",
          .expected = "3.75",
        },
        {
          .input    = "1 / 2",
          .expected = "0",
        },
        {
          .input    = "1.5 / 2",
          .expected = "0.75",
        },
        {
          .input    = "1 / 2.5",
          .expected = "0.4",
        },
        {
          .input    = "1.5 / 2.5",
          .expected = "0.6",
        },
        {
          .input    = "1 % 2",
          .expected = "1",
        },
        {
          .input    = "1.5 % 2",
          .expected = "1.5",
        },
        {
          .input    = "1 % 2.5",
          .expected = "1",
        },
        {
          .input    = "1.5 % 2.5",
          .expected = "1.5",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "concatenation"_test = [] {
      Test tests[]{
        {
          .input    = R"("foo" ++ "bar")",
          .expected = "foobar",
        },
        {
          .input    = R"("" ++ "a")",
          .expected = "a",
        },
        {
          .input    = "[1, 2] ++ [3, 4]",
          .expected = "[1, 2, 3, 4]",
        },
        {
          .input    = "[] ++ [1]",
          .expected = "[1]",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "comparison"_test = [] {
      Test tests[]{
        {
          .input    = "1 == 1",
          .expected = "true",
        },
        {
          .input    = "1 == 2",
          .expected = "false",
        },
        {
          .input    = "1 == 1.0",
          .expected = "true",
        },
        {
          .input    = "null == null",
          .expected = "true",
        },
        {
          .input    = "null == false",
          .expected = "false",
        },
        {
          .input    = R"("a" == "a")",
          .expected = "true",
        },
        {
          .input    = R"(:ok == "ok")",
          .expected = "true",
        },
        {
          .input    = "(1, 2) == (1, 2)",
          .expected = "true",
        },
        {
          .input    = "[1, 2] == [1, 2]",
          .expected = "true",
        },
        {
          .input    = "#{ a: 1 } == #{ a: 1 }",
          .expected = "true",
        },
        {
          .input    = "1 != 2",
          .expected = "true",
        },
        {
          .input    = "1 != 1",
          .expected = "false",
        },
        {
          .input    = "1 != 1.0",
          .expected = "false",
        },
        {
          .input    = "true != false",
          .expected = "true",
        },
        {
          .input    = "1 < 2",
          .expected = "true",
        },
        {
          .input    = "2 < 1",
          .expected = "false",
        },
        {
          .input    = "1 < 2.5",
          .expected = "true",
        },
        {
          .input    = "2 > 1",
          .expected = "true",
        },
        {
          .input    = "1 > 2",
          .expected = "false",
        },
        {
          .input    = "2 <= 2",
          .expected = "true",
        },
        {
          .input    = "3 <= 2",
          .expected = "false",
        },
        {
          .input    = "2 >= 2",
          .expected = "true",
        },
        {
          .input    = "1 >= 2",
          .expected = "false",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "logical"_test = [] {
      Test tests[]{
        {
          .input    = "true and false",
          .expected = "false",
        },
        {
          .input    = "true and 42",
          .expected = "42",
        },
        {
          .input    = "false and 42",
          .expected = "false",
        },
        {
          .input    = "true or 42",
          .expected = "true",
        },
        {
          .input    = "false or 42",
          .expected = "42",
        },
        {
          .input    = "null or 42",
          .expected = "42",
        },
        {
          .input    = "null orelse 42",
          .expected = "42",
        },
        {
          .input    = "false orelse 42",
          .expected = "false",
        },
        {
          .input    = "0 orelse 42",
          .expected = "0",
        },
        {
          .input    = "1 orelse 42",
          .expected = "1",
        },
        {
          .input    = "false and (1 / 0)",
          .expected = "false",
        },
        {
          .input    = "null and (1 / 0)",
          .expected = "null",
        },
        {
          .input    = "true or (1 / 0)",
          .expected = "true",
        },
        {
          .input    = "1 or (1 / 0)",
          .expected = "1",
        },
        {
          .input    = "false orelse (1 / 0)",
          .expected = "false",
        },
        {
          .input    = "0 orelse (1 / 0)",
          .expected = "0",
        },
        {
          .input    = "1 orelse (1 / 0)",
          .expected = "1",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };
  };

  "postfix"_test = [] {
    "index"_test = [] {
      Test tests[]{
        {
          .input    = "[1, 2, 3][0]",
          .expected = "1",
        },
        {
          .input    = "[1, 2, 3][2]",
          .expected = "3",
        },
        {
          .input    = "[[1, 2], [3]][0][1]",
          .expected = "2",
        },
        {
          .input    = R"(#{ a: 1 }["a"])",
          .expected = "1",
        },
        {
          .input    = "#{ a: 1 }[:a]",
          .expected = "1",
        },
        {
          .input    = R"(#{ a: 1 }["missing"])",
          .expected = "null",
        },
        {
          .input    = "#{ 1: 2 }[1]",
          .expected = "2",
        },
        {
          .input    = "#{ true: 1 }[true]",
          .expected = "1",
        },
        {
          .input    = "#{ [1, 2]: :ok }[[1, 2]]",
          .expected = "ok",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "field"_test = [] {
      Test tests[]{
        {
          .input    = "#{ a: 1 }.a",
          .expected = "1",
        },
        {
          .input    = "#{ a: 1 }.missing",
          .expected = "null",
        },
        {
          .input    = "#{ a: #{ b: 2 } }.a.b",
          .expected = "2",
        },
        {
          .input    = "(1, 2).fst",
          .expected = "1",
        },
        {
          .input    = "(1, 2).snd",
          .expected = "2",
        },
        {
          .input    = "(1, (2, 3)).snd.fst",
          .expected = "2",
        },
        {
          .input    = "(ref 1).val",
          .expected = "1",
        },
        {
          .input    = "#{ count: ref 1 }.count.val",
          .expected = "1",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "existential"_test = [] {
      Test tests[]{
        {
          .input    = "null?",
          .expected = "false",
        },
        {
          .input    = "false?",
          .expected = "true",
        },
        {
          .input    = "true?",
          .expected = "true",
        },
        {
          .input    = "0?",
          .expected = "true",
        },
        {
          .input    = "1?",
          .expected = "true",
        },
        {
          .input    = R"(""?)",
          .expected = "true",
        },
        {
          .input    = R"("a"?)",
          .expected = "true",
        },
        {
          .input    = "[1][0]?",
          .expected = "true",
        },
        {
          .input    = "#{ a: 1 }.a?",
          .expected = "true",
        },
        {
          .input    = "#{ a: 1 }.missing?",
          .expected = "false",
        },
        {
          .input    = "#{ a: null }.a?",
          .expected = "false",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };

    "call"_test = [] {
      Test tests[]{
        {
          .input    = "(|| 1)()",
          .expected = "1",
        },
        {
          .input    = "(|x| x + 1)(1)",
          .expected = "2",
        },
        {
          .input    = "(|a, b| a + b)(1, 2)",
          .expected = "3",
        },
        {
          .input    = "(|_, x| x)(1, 2)",
          .expected = "2",
        },
        {
          .input    = "@test_add2(1, 2)",
          .expected = "3",
        },
        {
          .input    = "@abs(-1)",
          .expected = "1",
        },
        {
          .input    = "(|x| |y| x + y)(1)(2)",
          .expected = "3",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(result.has_value() and result->to_string() == tt.expected);
      }
    };
  };

  "pipeline"_test = [] {
    Test tests[]{
      {
        .input    = "1 |> @test_add2(2)",
        .expected = "3",
      },
      {
        .input    = "1 |> @test_add2(2) |> @test_add2(3)",
        .expected = "6",
      },
      {
        .input    = "1 |> |x| x + 2 |> |x| x + 3",
        .expected = "6",
      },
      {
        .input    = R"(
          1
          |> @test_add2(2)
          |> @test_add2(3)
        )",
        .expected = "6",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "precedence"_test = [] {
    Test tests[]{
      {
        .input    = "5 + 5 + 5 + 5 - 10",
        .expected = "10",
      },
      {
        .input    = "2 * 2 * 2 * 2 * 2",
        .expected = "32",
      },
      {
        .input    = "-50 + 100 + -50",
        .expected = "0",
      },
      {
        .input    = "5 * 2 + 10",
        .expected = "20",
      },
      {
        .input    = "5 + 2 * 10",
        .expected = "25",
      },
      {
        .input    = "20 + 2 * -10",
        .expected = "0",
      },
      {
        .input    = "50 / 2 * 2 + 10",
        .expected = "60",
      },
      {
        .input    = "2 * (5 + 10)",
        .expected = "30",
      },
      {
        .input    = "3 * 3 * 3 + 10",
        .expected = "37",
      },
      {
        .input    = "3 * (3 * 3) + 10",
        .expected = "37",
      },
      {
        .input    = "(5 + 10 * 2 + 15 / 3) * 2 + -10",
        .expected = "50",
      },
      {
        .input    = "10 - 3 - 2",
        .expected = "5",
      },
      {
        .input    = "24 / 6 / 2",
        .expected = "2",
      },
      {
        .input    = "17 % 5 % 2",
        .expected = "0",
      },
      {
        .input    = "10 / 3 * 3",
        .expected = "9",
      },
      {
        .input    = "2 * 7 % 4",
        .expected = "2",
      },
      {
        .input    = "-2 * -3",
        .expected = "6",
      },
      {
        .input    = "1 - -2",
        .expected = "3",
      },
      {
        .input    = "-(1 + 2) * 3",
        .expected = "-9",
      },
      {
        .input    = "(1 < 2) == true",
        .expected = "true",
      },
      {
        .input    = "(1 < 2) == false",
        .expected = "false",
      },
      {
        .input    = "(1 > 2) == true",
        .expected = "false",
      },
      {
        .input    = "(1 > 2) == false",
        .expected = "true",
      },
      {
        .input    = "1 + 2 == 3",
        .expected = "true",
      },
      {
        .input    = "1 + 2 < 2 * 2",
        .expected = "true",
      },
      {
        .input    = R"("a" ++ "b" == "ab")",
        .expected = "true",
      },
      {
        .input    = "[1] ++ [2] == [1, 2]",
        .expected = "true",
      },
      {
        .input    = "true or false and false",
        .expected = "true",
      },
      {
        .input    = "false and true or true",
        .expected = "true",
      },
      {
        .input    = "false orelse false or 42",
        .expected = "false",
      },
      {
        .input    = "null or true orelse 42",
        .expected = "true",
      },
      {
        .input    = "null orelse null orelse 42",
        .expected = "42",
      },
      {
        .input    = "null orelse 1 + 2",
        .expected = "3",
      },
      {
        .input    = "!false and false",
        .expected = "false",
      },
      {
        .input    = "!false == true",
        .expected = "true",
      },
      {
        .input    = "!null?",
        .expected = "true",
      },
      {
        .input    = "!0?",
        .expected = "false",
      },
      {
        .input    = "null? == false",
        .expected = "true",
      },
      {
        .input    = "[1][0]? and 0?",
        .expected = "true",
      },
      {
        .input    = "-[10, 20][0]",
        .expected = "-10",
      },
      {
        .input    = "!#{ a: false }.a",
        .expected = "true",
      },
      {
        .input    = "#{ a: 1 }.a + #{ b: 2 }.b * 3",
        .expected = "7",
      },
      {
        .input    = "[1, 2][0] + [3, 4][1]",
        .expected = "5",
      },
      {
        .input    = "(1, 2).fst + (3, 4).snd * 2",
        .expected = "9",
      },
      {
        .input    = "1 + 2 |> |x| x * 3",
        .expected = "9",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "block"_test = [] {
    Test tests[]{
      {
        .input    = "{}",
        .expected = "null",
      },
      {
        .input    = "{ 1 }",
        .expected = "1",
      },
      {
        .input    = "{ 1; 2; 3 }",
        .expected = "3",
      },
      {
        .input    = "{ 1; { 2; 3 } }",
        .expected = "3",
      },
      {
        .input    = "{ 1; {} }",
        .expected = "null",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "let"_test = [] {
    Test tests[]{
      {
        .input    = "let a = 1; a",
        .expected = "1",
      },
      {
        .input    = "let a = 2 * 3; a",
        .expected = "6",
      },
      {
        .input    = "let a = 1; let b = a; let c = a + b + 3; c",
        .expected = "5",
      },
      {
        .input    = "let a = 1; let a = 2; a",
        .expected = "2",
      },
      {
        .input    = "let a = 1; { let a = 2; a } + a",
        .expected = "3",
      },
      {
        .input    = "{ let a = 1 }",
        .expected = "null",
      },
      {
        .input    = "let f = |x| x + 1; f(1)",
        .expected = "2",
      },
      {
        .input    = "let (a, b) = (1, 2); (a, b)",
        .expected = "(1, 2)",
      },
      {
        .input    = "let (a, b, c) = (1, 2, 3); (a, b, c)",
        .expected = "(1, (2, 3))",
      },
      {
        .input    = "let (_, b) = (1, 2); b",
        .expected = "2",
      },
      {
        .input    = "let (a, _) = (1, 2); a",
        .expected = "1",
      },
      {
        .input    = "let (_, b, _) = (1, 2, 3); b",
        .expected = "2",
      },
      {
        .input    = "let a = 1; let b = 2; let (a, b) = (b, a); (a, b)",
        .expected = "(2, 1)",
      },
      {
        .input    = "{ let (a, b) = (1, 2) }",
        .expected = "null",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "assign"_test = [] {
    Test tests[]{
      {
        .input    = "let x = ref 1; x := 2; x.val",
        .expected = "2",
      },
      {
        .input    = "let x = ref 1; x := x.val + 2; x.val",
        .expected = "3",
      },
      {
        .input    = "let x = ref 1; x := \"aloe\"; x.val",
        .expected = "aloe",
      },
      {
        .input    = "let x = ref 1; x := null; x.val",
        .expected = "null",
      },
      {
        .input    = "let x = ref 1; { x := 2 }",
        .expected = "null",
      },
      {
        .input    = "let obj = #{ count: ref 1 }; obj.count := obj.count.val + 2; obj.count.val",
        .expected = "3",
      },
      {
        .input    = R"(
          let make = || {
            let n = ref 0
            || {
              n := n.val + 1
              n.val
            }
          }
          let inc = make()
          inc()
          inc()
          inc()
        )",
        .expected = "3",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "if"_test = [] {
    Test tests[]{
      {
        .input    = "if true { 1 }",
        .expected = "1",
      },
      {
        .input    = "if false { 1 }",
        .expected = "null",
      },
      {
        .input    = "if null { 1 }",
        .expected = "null",
      },
      {
        .input    = "if 0 { 1 }",
        .expected = "1",
      },
      {
        .input    = R"(if "" { 1 })",
        .expected = "1",
      },
      {
        .input    = "if 1 > 2 { 1 } else { 2 }",
        .expected = "2",
      },
      {
        .input    = "if 1 < 2 { 1 } else { 2 }",
        .expected = "1",
      },
      {
        .input    = "if true { 1 } else if true { 2 } else { 3 }",
        .expected = "1",
      },
      {
        .input    = "if false { 1 } else if true { 2 } else { 3 }",
        .expected = "2",
      },
      {
        .input    = "if false { 1 } else if false { 2 } else { 3 }",
        .expected = "3",
      },
      {
        .input    = "let x = if 1 < 2 { 1 } else { 2 }; x + 3",
        .expected = "4",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "case"_test = [] {
    Test tests[]{
      {
        .input    = "case 1 {}",
        .expected = "null",
      },
      {
        .input    = "case 1 { else -> 2 }",
        .expected = "2",
      },
      {
        .input    = "case 2 { when 1 -> 1; when 2 -> 2; else -> 3 }",
        .expected = "2",
      },
      {
        .input    = "case 3 { when 1 -> 1; when 2 -> 2 }",
        .expected = "null",
      },
      {
        .input    = "case :ok { when :err -> 0; when :ok -> 1 }",
        .expected = "1",
      },
      {
        .input    = "case { when false -> 1; when true -> 2; else -> 3 }",
        .expected = "2",
      },
      {
        .input    = "case { when false -> 1; when false -> 2 }",
        .expected = "null",
      },
      {
        .input    = "case { when false -> 1; else -> 2 }",
        .expected = "2",
      },
      {
        .input    = R"(
          let n = ref 0
          let inc = || { n := n.val + 1; n.val }
          let r = case inc() {
            when 0 -> 0
            when 1 -> 2
            else -> 3
          }
          (r, n.val)
        )",
        .expected = "(2, 1)",
      },
      {
        .input    = R"(
          let sum = |n, acc| case {
            when n == 0 -> acc
            else -> sum(n - 1, acc + n)
          }
          sum(1000, 0)
        )",
        .expected = "500500",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "def"_test = [] {
    Test tests[]{
      {
        .input    = "def f() -> 1; f()",
        .expected = "1",
      },
      {
        .input    = "def add(a, b) -> a + b; add(1, 2)",
        .expected = "3",
      },
      {
        .input    = "def calc(x) { let y = x + 1; y + 2 }; calc(1)",
        .expected = "4",
      },
      {
        .input    = "def fact(n) -> if n <= 1 { 1 } else { n * fact(n - 1) }; fact(5)",
        .expected = "120",
      },
      {
        .input    = "def sum(n, acc) -> if n == 0 { acc } else { sum(n - 1, acc + n) }; sum(1000, 0)",
        .expected = "500500",
      },
      {
        .input    = "let k = 1; def addk(x) -> x + k; addk(2)",
        .expected = "3",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "with"_test = [] {
    Test tests[]{
      {
        .input    = R"(
          let give = |x, cb| cb(x)
          with x <- give(1)
          x + 2
        )",
        .expected = "3",
      },
      {
        .input    = R"(
          let give2 = |a, b, cb| cb(a, b)
          with a, b <- give2(1, 2)
          a + b
        )",
        .expected = "3",
      },
      {
        .input    = R"(
          let run = |cb| cb()
          with <- run()
          1
        )",
        .expected = "1",
      },
      {
        .input    = R"(
          let run = |cb| cb()
          with <- run
          1
        )",
        .expected = "1",
      },
      {
        .input    = R"(
          let give = |x, cb| cb(x)
          with a <- give(1)
          with b <- give(2)
          a + b
        )",
        .expected = "3",
      },
      {
        .input    = R"(
          let give = |x, cb| cb(x)
          let r = {
            with x <- give(1)
            x + 2
          }
          r + 3
        )",
        .expected = "6",
      },
    };

    for (const auto& tt : tests) {
      auto result = test_vm().eval(tt.input);
      expect(result.has_value() and result->to_string() == tt.expected);
    }
  };

  "errors"_test = [] {
    "lexer"_test = [] {
      Test tests[]{
        {
          .input    = R"("bad\q")",
          .expected = "unknown escape sequence",
        },
        {
          .input    = "\"unterminated",
          .expected = "unterminated string",
        },
        {
          .input    = "1 $ 2",
          .expected = "unexpected symbol",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(!result.has_value() and result.error().contains(tt.expected));
      }
    };

    "parser"_test = [] {
      Test tests[]{
        {
          .input    = "let x 1",
          .expected = "expected '=' after name",
        },
        {
          .input    = "|x, x| x",
          .expected = "duplicate parameter 'x'",
        },
        {
          .input    = "def bad(x) x + 1",
          .expected = "expected '->' or '{'",
        },
        {
          .input    = "case 1 { else -> 1; when 2 -> 2 }",
          .expected = "unexpected 'when' after 'else' in case",
        },
        {
          .input    = "case 1 { else -> 1; else -> 2 }",
          .expected = "duplicate 'else' in case",
        },
        {
          .input    = "let give = |x, cb| cb(x); with x <- give(1)",
          .expected = "expected at least one statement after 'with'",
        },
        {
          .input    = "let give = |x, cb| cb(x); let a = with x <- give(1)",
          .expected = "expected expression, got 'with'",
        },
        {
          .input    = "1..2",
          .expected = "expected field name after '.'",
        },
        {
          .input    = "let () = (1, 2)",
          .expected = "expected at least 2 names",
        },
        {
          .input    = "let (a) = 1",
          .expected = "expected at least 2 names",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(!result.has_value() and result.error().contains(tt.expected));
      }
    };

    "runtime"_test = [] {
      Test tests[]{
        {
          .input    = "10 / 0",
          .expected = "division by zero",
        },
        {
          .input    = "9223372036854775807 + 1",
          .expected = "integer overflow",
        },
        {
          .input    = "-9223372036854775807 - 2",
          .expected = "integer overflow",
        },
        {
          .input    = "(-9223372036854775807 - 1) / -1",
          .expected = "integer overflow",
        },
        {
          .input    = "-(-9223372036854775807 - 1)",
          .expected = "integer overflow",
        },
        {
          .input    = "missing",
          .expected = "variable 'missing' is not defined",
        },
        {
          .input    = "let _ = 1; _",
          .expected = "variable '_' is not defined",
        },
        {
          .input    = "let (_, b) = (1, 2); _",
          .expected = "variable '_' is not defined",
        },
        {
          .input    = "let (a, b) = 1",
          .expected = "cannot access field on value of type integer",
        },
        {
          .input    = "let n = 123; n()",
          .expected = "cannot call value of type integer",
        },
        {
          .input    = "let f = |a, b| a + b; f(1)",
          .expected = "arity error: expected 2 arguments, got 1",
        },
        {
          .input    = R"("a" < "b")",
          .expected = "operator '<' is not supported",
        },
        {
          .input    = R"("a" ++ 1)",
          .expected = "operator '++' is not supported",
        },
        {
          .input    = R"(-"abc")",
          .expected = "operator '-' is not supported for type string",
        },
        {
          .input    = "let x = 1; x := 2",
          .expected = "cannot assign to value of type integer",
        },
        {
          .input    = "(ref 1).foo",
          .expected = "refcell has no field 'foo'",
        },
        {
          .input    = "(1, 2).foo",
          .expected = "pair has no field 'foo'",
        },
        {
          .input    = "123.foo",
          .expected = "cannot access field on value of type integer",
        },
        {
          .input    = "[1, 2][2]",
          .expected = "index out of bound",
        },
        {
          .input    = "[1, 2][-1]",
          .expected = "index out of bound",
        },
        {
          .input    = R"([1, 2]["a"])",
          .expected = "vector index must be integer",
        },
        {
          .input    = "123[0]",
          .expected = "cannot index",
        },
        {
          .input    = "@test_add2(1)",
          .expected = "arity error: expected 2 arguments, got 1",
        },
        {
          .input    = "@missing_fn(1)",
          .expected = "no native function named 'missing_fn'",
        },
        {
          .input    = R"(@abs("x"))",
          .expected = "expected number",
        },
      };

      for (const auto& tt : tests) {
        auto result = test_vm().eval(tt.input);
        expect(!result.has_value() and result.error().contains(tt.expected));
      }
    };
  };
};
