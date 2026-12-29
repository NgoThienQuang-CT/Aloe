type span =
  { slno : int
  ; elno : int
  }

type cmnt =
  { line : int
  ; text : string
  }

type cmnt_group = cmnt list

type 'a node =
  { id : int
  ; desc : 'a
  ; span : span
  }

and stmt = stmt_desc node

and stmt_desc =
  | StmtLet of
      { name : string
      ; expr : expr
      }
  | StmtLetDestruct of
      { name_list : param list node
      ; expr : expr
      }
  | StmtDef of
      { name : string
      ; params : param list node
      ; body : function_body
      }
  | StmtWith of
      { params : param list node
      ; call : expr
      }
  | StmtAssign of
      { target : expr
      ; expr : expr
      }
  | StmtExpr of expr

and sequence = stmt list node
and param = string node

and function_body =
  | BodySequence of sequence
  | BodyExpr of expr

and expr = expr_desc node

and expr_desc =
  | ExprNull
  | ExprBool of bool
  | ExprInt of string
  | ExprTag of string
  | ExprDouble of string
  | ExprString of string
  | ExprSymbol of string
  | ExprExtern of string
  | ExprRefcell of expr
  | ExprPair of expr list
  | ExprVector of expr list
  | ExprHash of hash_kv node list
  | ExprSequence of sequence
  | ExprCond of
      { cond : expr
      ; then_ : sequence
      ; else_ : else_branch option
      }
  | ExprCase of
      { subject : expr option
      ; whens : case_arm list
      ; default : expr option
      }
  | ExprFunction of
      { params : param list node
      ; body : expr
      }
  | ExprPrefix of string * expr
  | ExprInfix of string * expr * expr
  | ExprPipe of expr * expr
  | ExprCall of expr * expr list
  | ExprIndex of expr * expr
  | ExprField of expr * string
  | ExprExistential of expr

and hash_kv =
  { k : expr
  ; v : expr
  }

and case_arm =
  { lhs : expr
  ; rhs : expr
  }

and else_branch =
  | ElseSequence of sequence
  | ElseCond of expr

let next_id = ref 0

let at span desc =
  let id = !next_id in
  incr next_id;
  { id; desc; span }
;;

let span_of_lexpos (s, e) = { slno = s.Lexing.pos_lnum; elno = e.Lexing.pos_lnum }
