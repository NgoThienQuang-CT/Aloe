type map =
  { table : (int, entry) Hashtbl.t
  ; trail : Cst.cmnt_group list
  }

and entry =
  { precede : Cst.cmnt_group list
  ; between : Cst.cmnt_group list
  ; succeed : Cst.cmnt option
  }

let empty = { precede = []; between = []; succeed = None }

let group = function
  | [] -> []
  | first :: rest ->
    let rec aux current_group acc = function
      | [] -> List.rev current_group :: acc
      | cmnt :: rest ->
        (match current_group with
         | prev_cmnt :: _ when cmnt.Cst.line = prev_cmnt.Cst.line + 1 ->
           aux (cmnt :: current_group) acc rest
         | continued -> aux [ cmnt ] (List.rev continued :: acc) rest)
    in
    aux [ first ] [] rest |> List.rev
;;

let assign stmts cmnts =
  let queue = ref cmnts in
  let table = Hashtbl.create 64 in
  let take_precede ~line =
    let rec aux acc = function
      | cmnt :: rest when cmnt.Cst.line < line -> aux (cmnt :: acc) rest
      | cmnts ->
        queue := cmnts;
        acc |> List.rev |> group
    in
    aux [] !queue
  in
  let take_succeed ~line ~elno =
    match !queue with
    | cmnt :: rest when line < elno && cmnt.Cst.line = line ->
      queue := rest;
      Some cmnt
    | _ -> None
  in
  let store ?(precede = []) ?(between = []) ?succeed id =
    if precede <> [] || between <> [] || Option.is_some succeed
    then (
      let prev = Hashtbl.find_opt table id |> Option.value ~default:empty in
      Hashtbl.replace
        table
        id
        { precede = prev.precede @ precede
        ; between = prev.between @ between
        ; succeed = succeed |> Option.fold ~some:Option.some ~none:prev.succeed
        })
  in
  let rec assign_sequence (seq : Cst.sequence) =
    seq.desc |> List.iter (assign_stmt ~elno:seq.span.elno);
    let between = take_precede ~line:seq.span.elno in
    store seq.id ~between
  and assign_param ~elno (param : Cst.param) =
    let Cst.{ id; span; _ } = param in
    let precede = take_precede ~line:span.slno in
    let succeed = take_succeed ~line:span.elno ~elno in
    store id ~precede ?succeed
  and assign_params (params : Cst.param list Cst.node) =
    let Cst.{ id; desc; span } = params in
    assign_list id ~elno:span.elno (fun ~elno -> desc |> List.iter (assign_param ~elno))
  and assign_stmt ~elno stmt =
    let Cst.{ id; desc; span } = stmt in
    let precede = take_precede ~line:span.slno in
    (match desc with
     | Cst.StmtLet { expr; _ } | Cst.StmtExpr expr -> assign_expr expr
     | Cst.StmtLetDestruct { name_list; expr } ->
       assign_params name_list;
       assign_expr expr
     | Cst.StmtDef { params; body = BodySequence seq; _ } ->
       assign_params params;
       assign_sequence seq
     | Cst.StmtDef { params; body = BodyExpr expr; _ } ->
       assign_params params;
       assign_expr expr
     | Cst.StmtWith { params; call } ->
       assign_params params;
       assign_expr call
     | Cst.StmtAssign { target; expr } ->
       assign_expr target;
       assign_expr expr);
    let succeed = take_succeed ~line:span.elno ~elno in
    store id ~precede ?succeed
  and assign_item ~elno (item : Cst.expr) =
    let Cst.{ id; span; _ } = item in
    let precede = take_precede ~line:span.slno in
    assign_expr item;
    let succeed = take_succeed ~line:span.elno ~elno in
    store id ~precede ?succeed
  and assign_list id ~elno fn =
    fn ~elno;
    let between = take_precede ~line:elno in
    store id ~between
  and assign_expr (expr : Cst.expr) =
    let Cst.{ id; desc; span } = expr in
    let elno = span.elno in
    match desc with
    | Cst.ExprNull
    | Cst.ExprBool _
    | Cst.ExprInt _
    | Cst.ExprTag _
    | Cst.ExprDouble _
    | Cst.ExprString _
    | Cst.ExprSymbol _
    | Cst.ExprExtern _ -> ()
    | Cst.ExprRefcell expr
    | Cst.ExprPrefix (_, expr)
    | Cst.ExprExistential expr
    | Cst.ExprField (expr, _) -> assign_expr expr
    | Cst.ExprFunction { params; body } ->
      assign_params params;
      assign_expr body
    | Cst.ExprInfix (_, lhs, rhs) | Cst.ExprPipe (lhs, rhs) | Cst.ExprIndex (lhs, rhs) ->
      assign_expr lhs;
      assign_expr rhs
    | Cst.ExprSequence seq -> assign_sequence seq
    | Cst.ExprCond { cond; then_; else_ } ->
      assign_expr cond;
      assign_sequence then_;
      (match else_ with
       | None -> ()
       | Some (Cst.ElseSequence seq) -> assign_sequence seq
       | Some (Cst.ElseCond expr) -> assign_expr expr)
    | Cst.ExprPair elts | Cst.ExprVector elts ->
      assign_list id ~elno (fun ~elno -> elts |> List.iter (assign_item ~elno))
    | Cst.ExprCall (func, args) ->
      assign_expr func;
      assign_list id ~elno (fun ~elno -> args |> List.iter (assign_item ~elno))
    | Cst.ExprHash kvs ->
      assign_list id ~elno (fun ~elno ->
        kvs
        |> List.iter (fun (kv : Cst.hash_kv Cst.node) ->
          let Cst.{ id; desc; span } = kv in
          let precede = take_precede ~line:span.slno in
          assign_expr desc.k;
          assign_expr desc.v;
          let succeed = take_succeed ~line:span.elno ~elno in
          store id ~precede ?succeed))
    | Cst.ExprCase { subject; whens; default } ->
      subject |> Option.iter assign_expr;
      assign_list id ~elno (fun ~elno ->
        whens
        |> List.iter (fun (arm : Cst.case_arm) ->
          let Cst.{ lhs; rhs } = arm in
          let precede = take_precede ~line:lhs.span.slno in
          assign_expr lhs;
          assign_expr rhs;
          let succeed = take_succeed ~line:rhs.span.elno ~elno in
          store lhs.id ~precede;
          store rhs.id ?succeed);
        default
        |> Option.iter (fun (body : Cst.expr) ->
          let Cst.{ id; span; _ } = body in
          let precede = take_precede ~line:span.slno in
          assign_expr body;
          let succeed = take_succeed ~line:span.elno ~elno in
          store id ~precede ?succeed))
  in
  stmts |> List.iter (assign_stmt ~elno:max_int);
  { table; trail = group !queue }
;;

let find map id = Hashtbl.find_opt map.table id |> Option.value ~default:empty
let precede map id = (find map id).precede
let between map id = (find map id).between
let succeed map id = (find map id).succeed
let trail map = map.trail
let has_precede map id = precede map id <> []
