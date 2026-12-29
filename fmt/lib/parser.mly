%{ open Cst %}

%token DOT
%token COMMA
%token COLON
%token WALRUS
%token SEMICOLON
%token LPAREN
%token RPAREN
%token LCURLY
%token RCURLY
%token HASH_LCURLY
%token LBRACK
%token RBRACK
%token ADD
%token SUB
%token MUL
%token DIV
%token MOD
%token NOT
%token QUESTION
%token EQL
%token DEQ
%token NEQ
%token LSS
%token GTR
%token LEQ
%token GEQ
%token BAR
%token CONCAT
%token RARROW
%token LARROW
%token PIPELINE
%token AND
%token CASE
%token CASE_LCURLY
%token DEF
%token ELSE
%token ELSE_RARROW
%token FALSE
%token IF
%token LET
%token REF
%token NULL
%token OR
%token ORELSE
%token TRUE
%token WHEN
%token WITH
%token <string> INTEGER
%token <string> DOUBLE
%token <string> STRING
%token <string> SYMBOL
%token <string> EXTERN
%token <string> TAG
%token EOF

%start <Cst.stmt list> prog

%nonassoc LOWEST
%left PIPELINE
%left ORELSE
%left OR
%left AND
%left DEQ NEQ
%left LSS LEQ GTR GEQ
%left ADD SUB CONCAT
%left MUL DIV MOD
%right UPREFIX
%left LPAREN LBRACK DOT QUESTION

%%

%inline wrap(X):
| x = X { at (span_of_lexpos $loc) x }

sep_list(SEP, X):
| { [] }
| x = X { [ x ] }
| x = X SEP xs = sep_list(SEP, X) { x :: xs }

%inline sequence:
| s = wrap(delimited(LCURLY, sep_list(SEMICOLON, stmt), RCURLY)) {
    s
  }

%inline binop:
| ORELSE { "orelse" }
| OR { "or" }
| AND { "and" }
| DEQ { "==" }
| NEQ { "!=" }
| LSS { "<" }
| LEQ { "<=" }
| GTR { ">" }
| GEQ { ">=" }
| ADD { "+" }
| SUB { "-" }
| CONCAT { "++" }
| MUL { "*" }
| DIV { "/" }
| MOD { "%" }

%inline prefix_op:
| SUB { "-" }
| NOT { "!" }

prog:
| stmts = terminated(sep_list(SEMICOLON, stmt), EOF) { stmts }

stmt:
| stmt = wrap(stmt_desc) { stmt }

stmt_desc:
| LET name = SYMBOL EQL expr = expr { StmtLet { name; expr } }
| LET name_list = wrap(delimited(LPAREN, sep_list(COMMA, wrap(SYMBOL)), RPAREN)) EQL expr = expr {
    StmtLetDestruct { name_list; expr }
  }
| DEF name = SYMBOL
  params = wrap(delimited(LPAREN, sep_list(COMMA, wrap(SYMBOL)), RPAREN))
  body = def_body { StmtDef { name; params; body } }
| WITH params = wrap(sep_list(COMMA, wrap(SYMBOL))) LARROW call = expr {
    StmtWith { params; call }
  }
| target = expr WALRUS expr = expr {
    StmtAssign { target; expr }
  }
| expr = expr { StmtExpr expr }

def_body:
| s = sequence { BodySequence s }
| e = preceded(RARROW, expr) { BodyExpr e }

expr:
| e = primary { e }
| e = wrap(expr_desc) { e }

expr_desc:
| l = expr PIPELINE r = expr { ExprPipe (l, r) }
| l = expr op = binop r = expr { ExprInfix (op, l, r) }
| op = prefix_op e = expr %prec UPREFIX { ExprPrefix (op, e) }
| f = expr
  args = delimited(LPAREN, sep_list(COMMA, expr), RPAREN) {
    ExprCall (f, args)
  }
| t = expr i = delimited(LBRACK, expr, RBRACK) {
    ExprIndex (t, i)
  }
| t = expr DOT f = SYMBOL { ExprField (t, f) }
| e = expr QUESTION { ExprExistential e }

primary:
| e = wrap(primary_desc) { e }

primary_desc:
| NULL { ExprNull }
| TRUE { ExprBool true }
| FALSE { ExprBool false }
| i = INTEGER { ExprInt i }
| d = DOUBLE { ExprDouble d }
| s = STRING { ExprString s }
| t = TAG { ExprTag t }
| x = EXTERN { ExprExtern x }
| s = SYMBOL { ExprSymbol s }
| e = preceded(REF, expr) %prec LOWEST { ExprRefcell e }
| params = wrap(delimited(BAR, sep_list(COMMA, wrap(SYMBOL)), BAR))
  body = expr
  %prec LOWEST { ExprFunction { params; body } }
| elts = delimited(
    LPAREN,
    separated_nonempty_list(COMMA, expr),
    RPAREN
  ) { ExprPair elts }
| elts = delimited(LBRACK, sep_list(COMMA, expr), RBRACK) {
    ExprVector elts
  }
| kvs = delimited(HASH_LCURLY, sep_list(COMMA, hash_kv), RCURLY) {
    ExprHash kvs
  }
| stmts = sequence { ExprSequence stmts }
| e = if_desc { e }
| e = case_desc { e }

hash_kv:
| kv = wrap(hash_kv_desc) { kv }

hash_kv_desc:
| kv = separated_pair(expr, COLON, expr) {
    { k = fst kv; v = snd kv }
  }

if_desc:
| IF cond = expr then_ = sequence {
    ExprCond { cond; then_; else_ = None }
  }
| IF cond = expr then_ = sequence else_ = preceded(ELSE, sequence) {
    ExprCond { cond; then_; else_ = Some (ElseSequence else_) }
  }
| IF cond = expr then_ = sequence
  else_ = preceded(ELSE, wrap(if_desc)) {
    ExprCond { cond; then_; else_ = Some (ElseCond else_) }
  }

case_desc:
| CASE_LCURLY whens = list(case_arm)
  default = option(case_default) RCURLY {
    ExprCase { subject = None; whens; default }
  }
| CASE subject = expr LCURLY whens = list(case_arm)
  default = option(case_default) RCURLY {
    ExprCase { subject = Some subject; whens; default }
  }

case_arm:
| arm = delimited(
    WHEN,
    separated_pair(expr, RARROW, expr),
    option(SEMICOLON)
  ) { { lhs = fst arm; rhs = snd arm } }

case_default:
| body = delimited(ELSE_RARROW, expr, option(SEMICOLON)) {
    body
  }
