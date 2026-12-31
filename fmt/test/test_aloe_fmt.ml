open OUnit2
open Aloe_fmt

let format ?max src =
  let lexbuf = Lexing.from_string src in
  let state = ref Lexer.init_state in
  let next lexbuf =
    let tok, st = Lexer.token !state lexbuf in
    state := st;
    tok
  in
  let stmts = Parser.prog next lexbuf in
  let cmnts = Lexer.comments !state |> Comment.assign stmts in
  Formatter.format ?max stmts cmnts
;;

let case ?max name ~input ~expected =
  name
  >:: fun _ ->
  let actual = format ?max input in
  assert_equal ~printer:(fun s -> "\n" ^ s) expected actual;
  let again = format ?max actual in
  assert_equal ~msg:"idempotency" ~printer:(fun s -> "\n" ^ s) actual again
;;

let suite =
  "aloe-fmt"
  >::: [ (* comments *)
         case
           "preceding comment on def"
           ~input:"// doc comment\ndef f(x) -> x\n"
           ~expected:"// doc comment\ndef f(x) -> x\n"
       ; case
           "preceding comments on let"
           ~input:"// greeting\nlet x = 1\n// next\nlet y = 2\n"
           ~expected:"// greeting\nlet x = 1\n// next\nlet y = 2\n"
       ; case
           "blank line preservation"
           ~input:"let a = 1\nlet b = 2\n\nlet c = 3\n"
           ~expected:"let a = 1\nlet b = 2\n\nlet c = 3\n"
       ; case
           "trailing comments aligned in list"
           ~input:"let xs = [\n  1, // first\n  1000, // second\n  2,\n]\n"
           ~expected:"let xs = [\n  1,     // first\n  1000,  // second\n  2,\n]\n"
       ; (* wrapping & indentation *)
         case
           "short call stays single line"
           ~input:"f( 1 ,  2 , 3 )\n"
           ~expected:"f(1, 2, 3)\n"
       ; case
           "long call wraps with trailing comma"
           ~input:
             "some_very_long_function_name(first_argument_name, second_argument_name, \
              third_argument_name)\n"
           ~expected:
             "some_very_long_function_name(\n\
             \  first_argument_name,\n\
             \  second_argument_name,\n\
             \  third_argument_name,\n\
              )\n"
       ; case
           "def body wraps before params when params fit"
           ~input:
             "def compute(first_parameter_name, second_parameter_name, \
              third_parameter_name) -> first_parameter_name\n"
           ~expected:
             "def compute(first_parameter_name, second_parameter_name, \
              third_parameter_name) ->\n\
             \  first_parameter_name\n"
       ; case
           "long def params wrap"
           ~input:
             "def compute(first_parameter_name, second_parameter_name, \
              third_parameter_name, fourth_parameter_name) -> first_parameter_name\n"
           ~expected:
             "def compute(\n\
             \  first_parameter_name,\n\
             \  second_parameter_name,\n\
             \  third_parameter_name,\n\
             \  fourth_parameter_name,\n\
              ) ->\n\
             \  first_parameter_name\n"
       ; (* constructs *)
         case
           "consecutive let alignment"
           ~input:"let a = 1\nlet long_name = 2\n"
           ~expected:"let a         = 1\nlet long_name = 2\n"
       ; case
           "let destructuring"
           ~input:"let ( a , b ) = pair\n"
           ~expected:"let (a, b) = pair\n"
       ; case
           "let destructuring alignment"
           ~input:"let x = 1\nlet (a, b) = pair\nlet long = 2\n"
           ~expected:"let x      = 1\nlet (a, b) = pair\nlet long   = 2\n"
       ; case
           "hash literal single line"
           ~input:"let h = #{ a : 1 , b : 2 }\n"
           ~expected:"let h = #{ a: 1, b: 2 }\n"
       ; case
           "hash literal multiline aligns values"
           ~input:"let h = #{\n  a : 1,\n  longer : 2,\n}\n"
           ~expected:"let h = #{\n  a:      1,\n  longer: 2,\n}\n"
       ; case
           "case expression aligns arrows"
           ~input:"case x { when :some -> 1; else -> 0 }\n"
           ~expected:"case x {\n  when :some -> 1\n  else       -> 0\n}\n"
       ; case
           "with expression"
           ~input:"def f() {\n  with x <- get()\n  x + 1\n}\n"
           ~expected:"def f() {\n  with x <- get()\n  x + 1\n}\n"
       ; case
           "if else expression"
           ~input:"if cond { a } else { b }\n"
           ~expected:"if cond { a } else { b }\n"
       ]
;;

let () = run_test_tt_main suite
