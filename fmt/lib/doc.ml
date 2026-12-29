module IntSet = Set.Make (Int)

module Node = struct
  type t =
    | Group of int * t list
    | Nodes of t list
    | IfWrap of int * t * t
    | Text of string
    | SpaceOrLine
    | EmptyOrLine
    | Line
    | Indent of t list

  let rec width wrapped = function
    | Nodes nodes | Group (_, nodes) | Indent nodes ->
      nodes
      |> List.fold_left
           (fun acc node ->
              Option.bind acc (fun a -> node |> width wrapped |> Option.map (Int.add a)))
           (Some 0)
    | IfWrap (id, node, _) when IntSet.mem id wrapped -> width wrapped node
    | IfWrap (_, _, node) -> width wrapped node
    | Text s -> Some (String.length s)
    | SpaceOrLine -> Some 1
    | EmptyOrLine -> Some 0
    | Line -> None
  ;;
end

module Wrap = struct
  type t =
    | Enable
    | Detect

  let enable = function
    | Enable -> true
    | Detect -> false
  ;;
end

module Generator = struct
  type t =
    { buf : Buffer.t
    ; max : int
    ; mutable indent : int
    ; mutable length : int
    ; mutable wrapped : IntSet.t
    }

  let init max =
    { buf = Buffer.create 256; max; indent = 0; length = 0; wrapped = IntSet.empty }
  ;;

  let indent_str = "  "
  let indent_len = String.length indent_str

  let text gen str =
    gen.length <- gen.length + String.length str;
    Buffer.add_string gen.buf str
  ;;

  let newline gen =
    gen.length <- gen.indent * indent_len;
    Buffer.add_char gen.buf '\n';
    for _ = 1 to gen.indent do
      Buffer.add_string gen.buf indent_str
    done
  ;;

  let rec node gen wrap =
    let open Node in
    function
    | Nodes nodes -> nodes |> List.iter (node gen wrap)
    | Group (id, nodes) as node' ->
      let wrap =
        match node' |> width gen.wrapped with
        | Some w when gen.length + w <= gen.max -> Wrap.Detect
        | _ ->
          gen.wrapped <- gen.wrapped |> IntSet.add id;
          Wrap.Enable
      in
      nodes |> List.iter (node gen wrap)
    | IfWrap (id, node', _) when IntSet.mem id gen.wrapped ->
      node' |> node gen Wrap.Enable
    | IfWrap (_, _, node') -> node' |> node gen wrap
    | Text str -> text gen str
    | Line -> newline gen
    | SpaceOrLine when Wrap.enable wrap -> newline gen
    | SpaceOrLine -> text gen " "
    | EmptyOrLine when Wrap.enable wrap -> newline gen
    | EmptyOrLine -> ()
    | Indent nodes ->
      gen.indent <- gen.indent + 1;
      nodes |> List.iter (node gen wrap);
      gen.indent <- gen.indent - 1
  ;;

  let generate gen = node gen Wrap.Detect
  let to_string gen = Buffer.contents gen.buf
end
