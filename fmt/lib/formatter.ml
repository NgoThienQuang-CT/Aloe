open Cst
open Doc
open Doc.Node

type t =
  { mutable id : int
  ; mutable curr_line : int option
  ; cmnts : Comment.map
  }

let init cmnts = { id = 0; curr_line = None; cmnts }

let next_id state =
  let curr_id = state.id in
  state.id <- state.id + 1;
  curr_id
;;

let checkpoint state fn =
  let saveln = state.curr_line in
  state.curr_line <- None;
  let result = fn () in
  state.curr_line <- saveln;
  result
;;

let text str = Text str
let indent n = (if n <= 0 then "" else String.make n ' ') |> text
let group state nodes = Group (next_id state, nodes)
let width node = width IntSet.empty node

let max_width hanlde lst =
  lst
  |> List.fold_left
       (fun acc elt -> elt |> hanlde |> width |> Option.fold ~some:(max acc) ~none:acc)
       0
;;

let alignment max_width node =
  node
  |> width
  |> Option.fold ~some:(fun node_width -> max_width - node_width) ~none:0
  |> indent
;;

let interleave sep lst =
  let rec aux acc = function
    | [] -> acc
    | [ elt ] -> elt :: acc
    | head :: tail -> aux (sep :: head :: acc) tail
  in
  lst |> aux [] |> List.rev
;;

let newline state ~next =
  state.curr_line
  |> Option.fold
       ~some:(fun line -> if next - line > 1 then [ Line; Line ] else [ Line ])
       ~none:[]
;;

let format_group_of_comments state groups =
  groups
  |> List.fold_left
       (fun acc -> function
          | [] -> acc
          | (head : cmnt) :: _ as group ->
            let break = newline state ~next:head.line in
            let nodes =
              group |> List.map (fun comment -> Text comment.text) |> interleave Line
            in
            state.curr_line <- Some (group |> List.rev |> List.hd).line;
            acc @ break @ nodes)
       []
;;

let format_preceded_comments ~next ~id state =
  let comments = format_group_of_comments state (Comment.precede state.cmnts id) in
  comments @ newline state ~next
;;

let format_in_delim_comments ~id state =
  match Comment.between state.cmnts id with
  | [] -> []
  | groups ->
    Node.Line :: checkpoint state (fun () -> format_group_of_comments state groups)
;;

let align_comments lst =
  let max_elt_width =
    lst
    |> List.filter_map (fun (node, comment) -> comment |> Option.map (fun _ -> node))
    |> max_width Fun.id
  in
  lst
  |> List.map (fun (node, comment) ->
    comment
    |> Option.fold
         ~some:(fun comment ->
           Nodes [ node; node |> alignment max_elt_width; Text "  "; Text comment.text ])
         ~none:node)
;;

let trailing_comma ~id ~is_last ~is_multiline =
  if (not is_last) || is_multiline then Text "," else IfWrap (id, Text ",", Text "")
;;

let list_comma_sep ~id ~is_multiline lst =
  let len = List.length lst in
  lst
  |> List.mapi (fun index (node, comment) ->
    Nodes [ node; trailing_comma ~id ~is_last:(index = len - 1) ~is_multiline ], comment)
  |> align_comments
  |> interleave (if is_multiline then Line else SpaceOrLine)
;;

let format_list state ~id ~ltoken ~rtoken format_handle = function
  | [] -> Text (ltoken ^ rtoken)
  | lst ->
    let comments = format_in_delim_comments state ~id in
    let items = lst |> List.map format_handle in
    let is_multiline =
      comments <> [] || items |> List.exists (fun (_, comment) -> Option.is_some comment)
    in
    let outer_sep = if is_multiline then Line else EmptyOrLine in
    let node_id = next_id state in
    Group
      ( node_id
      , [ Text ltoken
        ; Indent ((outer_sep :: list_comma_sep ~id:node_id ~is_multiline items) @ comments)
        ; outer_sep
        ; Text rtoken
        ] )
;;

let rec format_stmt_list state ?(in_delim = []) =
  let rec aux = function
    | [] -> format_group_of_comments state in_delim
    | ({ id; desc = StmtLet _ | StmtLetDestruct _; span } as stmt) :: tail ->
      let precede = format_preceded_comments state ~id ~next:span.slno in
      let stmts, tail, curr =
        let rec take ~curr consecutive = function
          | ({ id; desc = StmtLet { name; expr }; span } as stmt) :: tail
            when List.is_empty consecutive
                 || not (span.slno - curr > 1 || Comment.has_precede state.cmnts id) ->
            take ~curr:span.elno ((stmt, Text name, expr) :: consecutive) tail
          | ({ id; desc = StmtLetDestruct { name_list; expr }; span } as stmt) :: tail
            when List.is_empty consecutive
                 || not (span.slno - curr > 1 || Comment.has_precede state.cmnts id) ->
            let lhs = name_list |> format_name_list state ~ltoken:"(" ~rtoken:")" in
            take ~curr:span.elno ((stmt, lhs, expr) :: consecutive) tail
          | stmts -> List.rev consecutive, stmts, curr
        in
        take ~curr:span.elno [] (stmt :: tail)
      in
      state.curr_line <- Some curr;
      let nodes =
        let max_lhs_width = stmts |> max_width (fun (_, lhs, _) -> lhs) in
        stmts
        |> List.map (fun ((stmt : stmt), lhs, expr) ->
          ( Node.Nodes
              [ text "let "
              ; lhs
              ; lhs |> alignment max_lhs_width
              ; text " = "
              ; expr |> format_expr state
              ]
          , Comment.succeed state.cmnts stmt.id ))
        |> align_comments
        |> interleave Line
      in
      precede @ nodes @ aux tail
    | ({ id; span; _ } as stmt) :: tail ->
      let precede = format_preceded_comments state ~id ~next:span.slno in
      let stmts, tail, curr =
        let rec take ~curr consecutive = function
          | Cst.{ desc = StmtLet _ | StmtLetDestruct _; _ } :: _ as stmts ->
            List.rev consecutive, stmts, curr
          | ({ id; span; _ } as stmt) :: tail
            when not (span.slno - curr > 1 || Comment.has_precede state.cmnts id) ->
            take ~curr:span.elno (stmt :: consecutive) tail
          | stmts -> List.rev consecutive, stmts, curr
        in
        take ~curr:span.elno [ stmt ] tail
      in
      state.curr_line <- Some curr;
      let nodes =
        stmts
        |> List.map (fun (stmt : stmt) ->
          stmt |> format_stmt state, Comment.succeed state.cmnts stmt.id)
        |> align_comments
        |> interleave Line
      in
      precede @ nodes @ aux tail
  in
  aux

and format_stmt state stmt =
  let { desc; span; _ } = stmt in
  match desc with
  | StmtLet { name; expr } ->
    Nodes [ Text "let "; Text name; Text " = "; expr |> format_expr state ]
  | StmtLetDestruct { name_list; expr } ->
    Nodes
      [ Text "let "
      ; name_list |> format_name_list state ~ltoken:"(" ~rtoken:")"
      ; Text " = "
      ; expr |> format_expr state
      ]
  | StmtDef { name; params; body = BodySequence stmts } ->
    Nodes
      [ Text "def "
      ; Text name
      ; params |> format_name_list state ~ltoken:"(" ~rtoken:")"
      ; Text " "
      ; stmts |> format_sequence state ~force_newline:(span.elno > span.slno)
      ]
  | StmtDef { name; params; body = BodyExpr expr } ->
    expr
    |> format_body
         state
         ~force_newline:(expr.span.slno > span.slno)
         ~head:
           [ Text "def "
           ; Text name
           ; params |> format_name_list state ~ltoken:"(" ~rtoken:")"
           ; Text " ->"
           ]
  | StmtWith { params; call } ->
    Nodes
      ((Text "with "
        ::
        (if List.is_empty params.desc
         then []
         else [ params |> format_name_list state ~ltoken:"" ~rtoken:""; Text " " ]))
       @ [ Text "<- "; call |> format_expr state ])
  | StmtAssign { target; expr } ->
    Nodes [ target |> format_expr state; Text " := "; expr |> format_expr state ]
  | StmtExpr ({ desc = ExprPipe _; _ } as expr) ->
    expr |> format_pipe state ~indented:false
  | StmtExpr expr -> expr |> format_expr state

and format_expr state expr =
  let { id; desc; span } = expr in
  match desc with
  | ExprNil -> Text "nil"
  | ExprBool true -> Text "true"
  | ExprBool false -> Text "false"
  | ExprInt int -> Text int
  | ExprDouble dbl -> Text dbl
  | ExprString str -> Nodes [ Text "\""; Text str; Text "\"" ]
  | ExprTag tag -> Text (":" ^ tag)
  | ExprExtern ext -> Text ("@" ^ ext)
  | ExprSymbol sym -> Text sym
  | ExprRef expr -> Nodes [ Text "ref "; expr |> format_expr state ]
  | ExprPair [ expr ] -> Nodes [ Text "("; expr |> format_expr state; Text ")" ]
  | ExprPair elts -> elts |> format_expr_list state ~id ~ltoken:"(" ~rtoken:")"
  | ExprVector elts -> elts |> format_expr_list state ~id ~ltoken:"[" ~rtoken:"]"
  | ExprHash kvs -> kvs |> format_hash state ~id ~span
  | ExprSequence stmts ->
    stmts |> format_sequence state ~force_newline:(span.elno > span.slno)
  | ExprCond { cond; then_; else_ } -> format_cond state ~span ~cond ~then_ ~else_
  | ExprCase { subject; whens; default } -> format_case state ~id ~subject ~whens ~default
  | ExprFunction { params; body } ->
    body
    |> format_body
         state
         ~head:[ params |> format_name_list state ~ltoken:"|" ~rtoken:"|" ]
  | ExprPrefix (op, expr) -> Nodes [ Text op; expr |> format_expr state ]
  | ExprInfix (op, lhs, rhs) ->
    group
      state
      [ lhs |> format_expr state
      ; Indent [ SpaceOrLine; Text op; Text " "; rhs |> format_expr state ]
      ]
  | ExprPipe _ -> expr |> format_pipe state ~indented:true
  | ExprCall (func, args) ->
    Nodes
      [ func |> format_expr state
      ; args |> format_expr_list state ~id ~ltoken:"(" ~rtoken:")"
      ]
  | ExprIndex (target, index) ->
    Nodes [ target |> format_expr state; Text "["; index |> format_expr state; Text "]" ]
  | ExprField (target, field) ->
    Nodes [ target |> format_expr state; Text "."; Text field ]
  | ExprExistential expr -> Nodes [ expr |> format_expr state; Text "?" ]

and format_pipe state ~indented expr =
  let head, tail =
    let rec join_pipes acc = function
      | { desc = ExprPipe (lhs, rhs); _ } -> join_pipes (rhs :: acc) lhs
      | lhs ->
        ( lhs
        , acc
          |> List.map (fun rhs ->
            Nodes [ SpaceOrLine; Text "|> "; rhs |> format_expr state ]) )
    in
    join_pipes [] expr
  in
  group
    state
    [ head |> format_expr state; (if indented then Indent tail else Nodes tail) ]

and format_body state ?(force_newline = false) ~head body =
  match body.desc with
  | ExprSequence _ -> Nodes (head @ [ Text " "; body |> format_expr state ])
  | _ ->
    group
      state
      (head
       @ [ Indent
             [ (if force_newline then Line else SpaceOrLine); body |> format_expr state ]
         ])

and format_cond state ~span ~cond ~then_ ~else_ =
  let force_newline = span.elno > span.slno in
  let rec aux ~cond ~then_ ~else_ =
    let head =
      [ Text "if "
      ; cond |> format_expr state
      ; Text " "
      ; then_ |> format_sequence state ~force_newline ~single:false
      ]
    in
    let tail =
      match else_ with
      | None -> []
      | Some (ElseSequence stmts) ->
        [ Text " else "; stmts |> format_sequence state ~force_newline ~single:false ]
      | Some (ElseCond { desc = ExprCond { cond; then_; else_ }; _ }) ->
        Text " else " :: aux ~cond ~then_ ~else_
      | Some (ElseCond expr) -> [ Text " else "; expr |> format_expr state ]
    in
    head @ tail
  in
  group state (aux ~cond ~then_ ~else_)

and format_sequence state ~force_newline ?(single = true) (seq : sequence) =
  let { id; desc; _ } = seq in
  let in_delim = Comment.between state.cmnts id in
  match desc, in_delim with
  | [], [] -> Text "{}"
  | [ stmt ], [] when not force_newline ->
    let body =
      [ Text "{"
      ; Indent [ SpaceOrLine; stmt |> format_stmt state ]
      ; SpaceOrLine
      ; Text "}"
      ]
    in
    if single then group state body else Nodes body
  | stmts, _ ->
    Nodes
      [ Text "{"
      ; Indent
          (Line :: checkpoint state (fun () -> stmts |> format_stmt_list state ~in_delim))
      ; Line
      ; Text "}"
      ]

and format_expr_list state ~id ~ltoken ~rtoken elts =
  format_list
    state
    ~id
    ~ltoken
    ~rtoken
    (fun (expr : expr) -> expr |> format_expr state, Comment.succeed state.cmnts expr.id)
    elts

and format_name_list state ~ltoken ~rtoken params =
  format_list
    state
    ~id:params.id
    ~ltoken
    ~rtoken
    (fun (param : param) -> Text param.desc, Comment.succeed state.cmnts param.id)
    params.desc

and format_hash state ~id ~span = function
  | [] -> Text "#{}"
  | kvs ->
    let comments = format_in_delim_comments state ~id in
    let entries =
      kvs
      |> List.map (fun (kv : hash_kv node) ->
        kv.desc.k |> format_expr state, kv.desc.v, Comment.succeed state.cmnts kv.id)
    in
    let max_key_width = entries |> max_width (fun (key, _, _) -> key) in
    let is_multiline = span.slno < span.elno in
    let outer_sep = if is_multiline then Line else SpaceOrLine in
    let id = next_id state in
    let docs =
      entries
      |> List.map (fun (key, value, comment) ->
        let padding = key |> alignment max_key_width in
        ( Nodes
            [ key
            ; Text ": "
            ; (if is_multiline then padding else IfWrap (id, padding, Text ""))
            ; value |> format_expr state
            ]
        , comment ))
      |> list_comma_sep ~id ~is_multiline
    in
    Group (id, [ Text "#{"; Indent ((outer_sep :: docs) @ comments); outer_sep; Text "}" ])

and format_case state ~id ~subject ~whens ~default =
  let head =
    subject
    |> Option.fold
         ~some:(fun subj -> Nodes [ Text "case "; subj |> format_expr state; Text " " ])
         ~none:(Text "case ")
  in
  let arms =
    (whens
     |> List.map (fun (arm : case_arm) ->
       Nodes [ Text "when "; arm.lhs |> format_expr state ], arm.rhs))
    @ (default |> Option.to_list |> List.map (fun (body : expr) -> Text "else", body))
  in
  match arms with
  | [] -> Nodes [ head; Text "{}" ]
  | _ ->
    let max_lhs_width = max_width fst arms in
    let items =
      arms
      |> List.map (fun (lhs, rhs) ->
        ( rhs
          |> format_body state ~head:[ lhs; lhs |> alignment max_lhs_width; Text " ->" ]
        , Comment.succeed state.cmnts rhs.id ))
      |> align_comments
      |> interleave Line
    in
    Nodes
      [ head
      ; Text "{"
      ; Indent ((Line :: items) @ format_in_delim_comments state ~id)
      ; Line
      ; Text "}"
      ]
;;

let format ?(max = 80) stmts cmnts =
  let state = init cmnts in
  let nodes = stmts |> format_stmt_list state ~in_delim:(Comment.trail cmnts) in
  let gen = Generator.init max in
  Generator.generate gen (Nodes nodes);
  let out = Generator.to_string gen in
  if String.length out = 0 then "" else out ^ "\n"
;;
