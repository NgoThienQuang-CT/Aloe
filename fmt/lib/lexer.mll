{
  open Parser

  exception LexErr of string

  type enclosure = Empty | Paren | Block | Bracket | Hash

  type state = {
    cmnts : Cst.cmnt list;
    prev : token * Lexing.position * Lexing.position;
    curr : (token * Lexing.position * Lexing.position) option;
    enclosures : enclosure list;
  }

  let init_state =
    {
      cmnts = [];
      prev = (SEMICOLON, Lexing.dummy_pos, Lexing.dummy_pos);
      curr = None;
      enclosures = [ Empty ];
    }

  let comments state = List.rev state.cmnts

  let lookup = function
    | "and" -> AND
    | "case" -> CASE
    | "def" -> DEF
    | "else" -> ELSE
    | "false" -> FALSE
    | "if" -> IF
    | "let" -> LET
    | "ref" -> REF
    | "null" -> NULL
    | "or" -> OR
    | "orelse" -> ORELSE
    | "true" -> TRUE
    | "when" -> WHEN
    | "with" -> WITH
    | sym -> SYMBOL sym

  let newline lexbuf =
    String.iter (fun c -> if c = '\n' then Lexing.new_line lexbuf)
}

let digit = ['0'-'9']

let letter = ['a'-'z' 'A'-'Z']

let symbol = (letter | '_') (letter | digit | '_')*

rule read state = parse
| [' ' '\t' '\r'] { read state lexbuf }
| '\n' { Lexing.new_line lexbuf; read state lexbuf }
| "//" ([^'\r' '\n']* as text)
  {
    let line = (Lexing.lexeme_start_p lexbuf).Lexing.pos_lnum in
    let cmnts = { Cst.line; text = "//" ^ text } :: state.cmnts in
    read { state with cmnts } lexbuf
  }
| "case" ([' ' '\t' '\r' '\n']* as ws) '{'
  { newline lexbuf ws; (CASE_LCURLY, state) }
| "else" ([' ' '\t' '\r' '\n']* as ws) "->"
  { newline lexbuf ws; (ELSE_RARROW, state) }
| digit+ '.' digit+ as d { DOUBLE d, state }
| digit+ as i { INTEGER i, state }
| "->" { RARROW, state }
| "<-" { LARROW, state }
| "|>" { PIPELINE, state }
| "++" { CONCAT, state }
| ":=" { WALRUS, state }
| "==" { DEQ, state }
| "!=" { NEQ, state }
| "<=" { LEQ, state }
| ">=" { GEQ, state }
| "#{" { HASH_LCURLY, state }
| "." { DOT, state }
| "," { COMMA, state }
| ":" { COLON, state }
| ";" { SEMICOLON, state }
| "(" { LPAREN, state }
| ")" { RPAREN, state }
| "{" { LCURLY, state }
| "}" { RCURLY, state }
| "[" { LBRACK, state }
| "]" { RBRACK, state }
| "+" { ADD, state }
| "-" { SUB, state }
| "*" { MUL, state }
| "/" { DIV, state }
| "%" { MOD, state }
| "!" { NOT, state }
| "?" { QUESTION, state }
| "=" { EQL, state }
| "<" { LSS, state }
| ">" { GTR, state }
| "|" { BAR, state }
| '"' { read_string (Buffer.create 32) lexbuf, state }
| ':' (symbol as sym) { TAG sym, state }
| '@' (symbol as sym) { EXTERN sym, state }
| (symbol '!'?) as sym { lookup sym, state }
| eof { EOF, state }
| _ as c
  { raise (LexErr (Printf.sprintf "unexpected character: %c" c)) }

and read_string buf = parse
| '"' { STRING (Buffer.contents buf) }
| '\\' (_ as c)
  {
    Buffer.add_char buf '\\';
    Buffer.add_char buf c;
    read_string buf lexbuf
  }
| [^'"' '\\' '\n']+ as s
  { Buffer.add_string buf s; read_string buf lexbuf }
| '\n' | eof { raise (LexErr "unterminated string literal") }

{
  let can_insert_semi_before = function
    | ELSE | ELSE_RARROW | PIPELINE -> false
    | _ -> true

  let can_insert_semi_after = function
    | SYMBOL _ | EXTERN _ | TAG _ | INTEGER _ | DOUBLE _ | STRING _ | NULL | TRUE
    | FALSE | RPAREN | RCURLY | RBRACK | QUESTION ->
        true
    | _ -> false

  let can_insert_semi_here state =
    match state.enclosures with (Empty | Block) :: _ -> true | _ -> false

  let push_enclosure curr enclosures =
    match (curr, enclosures) with
    | LPAREN, _ -> Paren :: enclosures
    | (LCURLY | CASE_LCURLY), _ -> Block :: enclosures
    | HASH_LCURLY, _ -> Hash :: enclosures
    | LBRACK, _ -> Bracket :: enclosures
    | RPAREN, Paren :: rest -> rest
    | RCURLY, (Block | Hash) :: rest -> rest
    | RBRACK, Bracket :: rest -> rest
    | _ -> enclosures

  let accept state (curr, spos, epos) =
    {
      state with
      prev = (curr, spos, epos);
      enclosures = push_enclosure curr state.enclosures;
    }

  let set_pos lexbuf spos epos =
    lexbuf.Lexing.lex_start_p <- spos;
    lexbuf.Lexing.lex_curr_p <- epos

  let token state lexbuf =
    match state.curr with
    | Some ((curr, spos, epos) as spanned) ->
        set_pos lexbuf spos epos;
        (curr, accept { state with curr = None } spanned)
    | None ->
        let curr, state = read state lexbuf in
        let spos = lexbuf.Lexing.lex_start_p in
        let epos = lexbuf.Lexing.lex_curr_p in
        let prev, _, prev_epos = state.prev in
        let has_newline = prev_epos.Lexing.pos_lnum < spos.Lexing.pos_lnum in
        if
          has_newline && can_insert_semi_here state && can_insert_semi_after prev
          && can_insert_semi_before curr
        then (
          set_pos lexbuf prev_epos prev_epos;
          let state =
            accept
              { state with curr = Some (curr, spos, epos) }
              (SEMICOLON, prev_epos, prev_epos)
          in
          (SEMICOLON, state))
        else (curr, accept state (curr, spos, epos))
}