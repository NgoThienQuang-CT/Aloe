open Aloe_fmt

let read_all ic =
  let buf = Buffer.create 1024 in
  (try
     while true do
       Buffer.add_channel buf ic 4096
     done
   with
   | End_of_file -> ());
  Buffer.contents buf
;;

let read_file path =
  let ic = open_in path in
  let content = read_all ic in
  close_in ic;
  content
;;

let () =
  let max, src =
    match Sys.argv with
    | [| _ |] -> None, read_all stdin
    | [| _; "--max"; width |] -> Some (int_of_string width), read_all stdin
    | [| _; path |] -> None, read_file path
    | [| _; "--max"; width; path |] | [| _; path; "--max"; width |] ->
      Some (int_of_string width), read_file path
    | _ ->
      prerr_endline "usage: aloe-fmt [--max N] [file]";
      exit 2
  in
  let lexbuf = Lexing.from_string src in
  let state = ref Lexer.init_state in
  let next lexbuf =
    let tok, st = Lexer.token !state lexbuf in
    state := st;
    tok
  in
  let stmts = Parser.prog next lexbuf in
  let cmnts = Lexer.comments !state |> Comment.assign stmts in
  print_string (Formatter.format ?max stmts cmnts)
;;
