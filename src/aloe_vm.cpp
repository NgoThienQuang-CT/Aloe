#include <algorithm>
#include <ranges>

#include "aloe_core.h"
#include "aloe_number.h"
#include "aloe_vm.h"

namespace aloe::internal {
template <typename... Args>
[[gnu::noinline]] static auto make_error(const Vm* vm, std::format_string<Args...> fmt, Args&&... args) -> RuntimeErr;

static auto check_arity(const Vm* vm, U32 expected, Usize actual) -> RuntimeResult<Unit>;
static auto make_closure(const Vm* vm, Value func, Usize arity) -> RuntimeResult<ObjectClosure*>;
static auto make_native(const Vm* vm, Value func, Usize arity) -> RuntimeResult<ObjectNative*>;

auto Vm::init(CompileFn&& compile) -> std::unique_ptr<Vm> {
  auto vm     = std::make_unique<Vm>();
  vm->compile = std::move(compile);
  core_initialize(vm.get());
  return vm;
}

Vm::~Vm() {
  cargo.deinit(&gc.mem);
  nativetable.deinit(&gc.mem);
  gc.deinit();
}

auto Vm::load(Crate&& new_crate) -> RuntimeResult<Value> {
  next_frame = 0;

  auto* crate   = cargo.push(std::move(new_crate));
  auto* script  = gc.create<ObjectClosure>(&crate->protos[0]);
  auto  res     = unwrap(call(Value::from(script), {}));
  crate->shared = res;
  crate->status = Crate::Status::Loaded;
  return res;
}

auto Vm::invoke_native(Value func, std::span<const Value> args) -> RuntimeResult<NativeResult> {
  auto*      native     = unwrap(make_native(this, func, args.size()));
  const auto curr_frame = next_frame;

  auto res = native->function(this, args);
  if (!res) [[unlikely]] {
    return make_error(this, "{} in @{}", res.error(), native->name->data);
  }

  if (next_frame > curr_frame) {
    return NativeMakeFrame;
  }

  return *res;
}

auto Vm::call(Value func, std::span<const Value> args) -> RuntimeResult<Value> {
  const auto curr_frame = next_frame;

  switch (func.type) {
    case ValueType::Closure: {
      auto* fn = unwrap(make_closure(this, func, args.size()));

      if (curr_frame == SCRIPT) {
        unwrap(push_frame(fn, stack.data(), nullptr, nullptr, Frame::Exit::Host));
        std::ranges::copy(args, stack.data());
        return execute();
      }

      const auto& curr = frames[curr_frame - 1];
      auto*       regs = &curr.regs[curr.fn->proto->peakreg];
      unwrap(push_frame(fn, regs, nullptr, nullptr, Frame::Exit::Host));
      std::ranges::copy(args, regs);
      return execute();
    }
    case ValueType::Native:
      if (auto result = unwrap(invoke_native(func, args)); result != NativeMakeFrame) {
        return *result;
      }
      else {
        frames[next_frame - 1].on_return = Frame::Exit::Host;
        return execute();
      }
    [[unlikely]] default:
      return make_error(this, "type error: cannot call value of type {}", func.type_name());
  }
}

auto Vm::execute() -> RuntimeResult<Value> {
  Frame*       frame = nullptr;
  const U32*   ip    = nullptr;
  const Value* k     = nullptr;
  U32          instr = 0;

#define R (frame->regs)
#define K (k)
#define U (frame->fn->upvals.ptr)

#define A  (i.a)
#define B  (i.b)
#define Bx (i.bx)
#define C  (i.c)

  auto load_frame = [&] {
    frame = &frames[next_frame - 1];
    ip    = frame->ip;
    k     = frame->fn->proto->crate->constants.ptr;
  };

  auto save_frame = [&] {
    frame->ip = ip;
  };

  auto trace = [&] {
    if constexpr (trace_vm) {
      const auto* proto = frame->fn->proto;
      for (U8 idx = 0; idx < proto->peakreg; idx++) {
        std::println("    R{}  [ {} ]", idx, R[idx].to_string());
      }
      std::println();
      proto->disassemble_instr(static_cast<Usize>(ip - proto->code.ptr));
    }
  };

  static constexpr auto dispatch = std::to_array<const void*>({
#define JUMP(type, ...) &&opcode_##type,
    OPCODE(JUMP)
#undef JUMP
  });

#define fetch()                                              \
  do {                                                       \
    trace();                                                 \
    goto* dispatch[static_cast<U8>((instr = *ip++) & 0xFF)]; \
  } while (false)

#define loop \
  do {       \
    fetch(); \
  } while (false);

#define when(type) opcode_##type : if (auto i = instr_from<OpCode::type>(instr); true)

#define return_error(fmt, ...)                               \
  do {                                                       \
    save_frame();                                            \
    return make_error(this, fmt __VA_OPT__(, ) __VA_ARGS__); \
  } while (false)

#define binary(op, int_fn, real_fn)                                                                                      \
  do {                                                                                                                   \
    auto x = R[B];                                                                                                       \
    auto y = R[C];                                                                                                       \
    if (x.type == ValueType::Integer and y.type == ValueType::Integer) {                                                 \
      if (auto z = int_fn(x.as_integer(), y.as_integer()); !z) [[unlikely]] {                                            \
        return_error("arithmetic error: {}", z.error());                                                                 \
      }                                                                                                                  \
      else {                                                                                                             \
        R[A] = *z;                                                                                                       \
      }                                                                                                                  \
    }                                                                                                                    \
    else if (x.is_numeric() and y.is_numeric()) {                                                                        \
      if (auto z = real_fn(x.as_numeric(), y.as_numeric()); !z) [[unlikely]] {                                           \
        return_error("arithmetic error: {}", z.error());                                                                 \
      }                                                                                                                  \
      else {                                                                                                             \
        R[A] = *z;                                                                                                       \
      }                                                                                                                  \
    }                                                                                                                    \
    else [[unlikely]] {                                                                                                  \
      return_error("type error: operator '{}' is not supported for types {} and {}", #op, x.type_name(), y.type_name()); \
    }                                                                                                                    \
  } while (false)

#define binary_add() binary(+, int_add, real_add)
#define binary_sub() binary(-, int_sub, real_sub)
#define binary_mul() binary(*, int_mul, real_mul)
#define binary_div() binary(/, int_div, real_div)
#define binary_mod() binary(%, int_mod, real_mod)
#define binary_lss() binary(<, int_lss, real_lss)
#define binary_leq() binary(<=, int_leq, real_leq)

#define jump() ip += Bx

#define remaining_regs_when_tailcall (stack.end() - R - fn->proto->peakreg)

#define fn_invoke_native()                                                                \
  invoke_native(R[A], { &R[A + 1], B }).transform([&](NativeResult val) -> NativeResult { \
    if (val == NativeMakeFrame) {                                                         \
      frames[next_frame - 1].exit = &R[A];                                                \
    }                                                                                     \
    return val;                                                                           \
  })

#define fn_invoke_closure()                         \
  do {                                              \
    auto* fn = unwrap(make_closure(this, R[A], B)); \
    unwrap(push_frame(fn, &R[A + 1], &R[A]));       \
  } while (false)

#define fn_invoke_closure_tail()                         \
  do {                                                   \
    auto* fn = unwrap(make_closure(this, R[A], B));      \
    if (remaining_regs_when_tailcall < 0) [[unlikely]] { \
      return_error("stack error: stack overflow");       \
    }                                                    \
                                                         \
    /* ///>>> reuses values onto new function call */    \
    std::copy_n(&R[A + 1], B, R);                        \
                                                         \
    /* ///>>> updates current frame */                   \
    frame->fn = fn;                                      \
    ip        = fn->proto->code.ptr;                     \
    k         = fn->proto->crate->constants.ptr;         \
  } while (false)

  load_frame();

  loop {
    when(Mov) {
      R[A] = R[B];
      fetch();
    }
    when(LoadK) {
      R[A] = K[Bx];
      fetch();
    }
    when(LoadNull) {
      R[A] = Value::null();
      fetch();
    }
    when(LoadBool) {
      R[A] = Value::from(B != 0);
      fetch();
    }
    when(LoadNative) {
      const auto* name = K[Bx].as_object<ObjectString>();
      const auto* it   = nativetable.lookup(name);
      if (!it or it->val == Value::null()) [[unlikely]] {
        return_error("native not found error: no native function named '{}'", name->data);
      }

      R[A] = it->val;
      fetch();
    }
    when(GetUpval) {
      R[A] = U[B];
      fetch();
    }
    when(GetIndex) {
      auto target = R[A];
      auto index  = R[B];

      switch (target.type) {
        case ValueType::Vector: {
          if (index.type != ValueType::Integer) [[unlikely]] {
            return_error("type error: vector index must be integer, got {}", index.type_name());
          }

          auto idx = index.as_integer();
          if (idx < 0 or !std::in_range<U32>(idx)) [[unlikely]] {
            return_error("index out of bound");
          }

          if (auto val = target.as_object<ObjectVector>()->get(static_cast<U32>(idx)); val) [[likely]] {
            R[A] = *val;
            fetch();
          }
          return_error("index out of bound");
        }
        case ValueType::Hash:
          R[A] = target.as_object<ObjectHash>()->lookup(index).value_or(Value::null());
          fetch();
        [[unlikely]] default:
          return_error("type error: cannot index value of type {}", target.type_name());
      }
    }
    when(GetField) {
      auto target = R[A];
      auto field  = K[Bx];

      switch (target.type) {
        case ValueType::Hash:
          R[A] = target.as_object<ObjectHash>()->lookup(field).value_or(Value::null());
          fetch();
        case ValueType::Refcell:
          if (field.type == ValueType::String and Str{ field.as_object<ObjectString>()->data } == "val") [[likely]] {
            R[A] = target.as_object<ObjectRefcell>()->val;
            fetch();
          }
          return_error("field error: refcell has no field '{}'", field.to_string());
        case ValueType::Pair:
          if (field.type == ValueType::String) [[likely]] {
            auto name = Str{ field.as_object<ObjectString>()->data };
            if (name == "fst") {
              R[A] = target.as_object<ObjectPair>()->fst;
              fetch();
            }
            if (name == "snd") {
              R[A] = target.as_object<ObjectPair>()->snd;
              fetch();
            }
          }
          return_error("field error: pair has no field '{}'", field.to_string());
        [[unlikely]] default:
          return_error("type error: cannot access field on value of type {}", target.type_name());
      }
    }
    when(Add) {
      binary_add();
      fetch();
    }
    when(Sub) {
      binary_sub();
      fetch();
    }
    when(Mul) {
      binary_mul();
      fetch();
    }
    when(Div) {
      binary_div();
      fetch();
    }
    when(Mod) {
      binary_mod();
      fetch();
    }
    when(Concat) {
      auto fst = R[B];
      auto snd = R[C];

      if (fst.type == ValueType::String and snd.type == ValueType::String) {
        auto* fst_str = fst.as_object<ObjectString>();
        auto* snd_str = snd.as_object<ObjectString>();
        auto* new_str = fst_str->concat(&gc, snd_str);

        R[A] = Value::from(new_str);
        collect();
        fetch();
      }
      else if (fst.type == ValueType::Vector and snd.type == ValueType::Vector) {
        auto* fst_vec = fst.as_object<ObjectVector>();
        auto* snd_vec = snd.as_object<ObjectVector>();
        auto* new_vec = fst_vec->concat(&gc, snd_vec);

        R[A] = Value::from(new_vec);
        collect();
        fetch();
      }
      else [[unlikely]] {
        return_error("type error: operator '++' is not supported for types {} and {}", fst.type_name(), snd.type_name());
      }
    }
    when(Neg) {
      switch (R[B].type) {
        case ValueType::Integer:
          if (auto z = int_neg(R[B].as_integer()); !z) [[unlikely]] {
            return_error("arithmetic error: {}", z.error());
          }
          else {
            R[A] = *z;
          }
          break;
        case ValueType::Real:
          R[A] = Value::from(-R[B].as_real());
          break;
        [[unlikely]] default:
          return_error("type error: operator '-' is not supported for type {}", R[B].type_name());
      }
      fetch();
    }
    when(Not) {
      R[A] = Value::from(!R[B].is_truthy());
      fetch();
    }
    when(Jmp) {
      jump();
      fetch();
    }
    when(Jit) {
      if (R[A].is_truthy()) {
        jump();
      }

      fetch();
    }
    when(Jif) {
      if (not R[A].is_truthy()) {
        jump();
      }

      fetch();
    }
    when(Jnn) {
      if (R[A].type != ValueType::Null) {
        jump();
      }

      fetch();
    }
    when(Eql) {
      R[A] = Value::from(R[B] == R[C]);
      fetch();
    }
    when(Neq) {
      R[A] = Value::from(R[B] != R[C]);
      fetch();
    }
    when(Lss) {
      binary_lss();
      fetch();
    }
    when(Leq) {
      binary_leq();
      fetch();
    }
    when(Call) {
      switch (R[A].type) {
        case ValueType::Closure:
          save_frame();  ///>>> saves old frame
          fn_invoke_closure();
          load_frame();  ///>>> loads new frame
          fetch();
        case ValueType::Native:
          save_frame();
          if (auto val = unwrap(fn_invoke_native()); val != NativeMakeFrame) {
            R[A] = *val;
            fetch();
          }
          else {
            load_frame();
            fetch();
          }
        [[unlikely]] default:
          return_error("type error: cannot call value of type {}", R[A].type_name());
      }
    }
    when(TailCall) {
      switch (R[A].type) {
        case ValueType::Closure:
          save_frame();
          fn_invoke_closure_tail();
          fetch();
        case ValueType::Native:
          save_frame();
          if (auto val = unwrap(fn_invoke_native()); val != NativeMakeFrame) {
            R[A] = *val;
            goto opcode_Return;
          }
          else {
            load_frame();
            fetch();
          }
        [[unlikely]] default:
          return_error("type error: cannot call value of type {}", R[A].type_name());
      }
    }
    when(Return) {
      if (frame->exporter) {
        frame->exporter->shared = R[A];
        frame->exporter->status = Crate::Status::Loaded;
      }

      next_frame--;
      switch (frame->on_return) {
        case Frame::Exit::Host:
          return R[A];
        case Frame::Exit::Call:
          *frame->exit = R[A];
          load_frame();
          fetch();
      }
    }
    when(NewPair) {
      R[A] = Value::from(gc.create<ObjectPair>(R[B], R[C]));
      collect();
      fetch();
    }
    when(NewHash) {
      auto* hash = gc.create<ObjectHash>();
      for (Usize idx = 0; idx < B; idx++) {
        hash = hash->insert(&gc, R[A + idx * 2], R[A + idx * 2 + 1]);
      }

      R[A] = Value::from(hash);
      collect();
      fetch();
    }
    when(NewVector) {
      auto* vec = gc.create<ObjectVector>();
      for (Usize idx = 0; idx < B; idx++) {
        vec = vec->push(&gc, R[A + idx]);
      }

      R[A] = Value::from(vec);
      collect();
      fetch();
    }
    when(NewRefcell) {
      R[A] = Value::from(gc.create<ObjectRefcell>(R[B]));
      collect();
      fetch();
    }
    when(SetRefcell) {
      if (R[A].type != ValueType::Refcell) [[unlikely]] {
        return_error("type error: cannot assign to value of type {}", R[A].type_name());
      }
      R[A].as_object<ObjectRefcell>()->val = R[B];
      fetch();
    }
    when(Closure) {
      auto* crate = frame->fn->proto->crate;
      auto* fn    = gc.create<ObjectClosure>(&crate->protos[Bx]);

      R[A] = Value::from(fn);
      for (Usize vidx = 0; auto& [instack, uidx] : fn->proto->upvals) {
        fn->upvals[vidx++] = instack ? R[uidx] : U[uidx];
      }

      collect();
      fetch();
    }
  }

#undef R
#undef K
#undef U
#undef A
#undef B
#undef Bx
#undef C
#undef fetch
#undef loop
#undef when
#undef return_error
#undef binary
#undef binary_add
#undef binary_sub
#undef binary_mul
#undef binary_div
#undef binary_mod
#undef binary_lss
#undef binary_leq
#undef jump
#undef remaining_regs_when_tailcall
#undef fn_invoke_native
#undef fn_invoke_closure
#undef fn_invoke_closure_tail
}

auto Vm::define_native(Str name, U8 arity, NativeFn&& function) -> void {
  auto* string = gc.intern(name);
  auto* native = gc.create<ObjectNative>(string, arity, std::move(function));
  nativetable.insert(&gc.mem, string, Value::from(native));
}

auto Vm::push_frame(ObjectClosure* fn, Value* regs, Value* exit, Crate* exporter, Frame::Exit on_return) -> RuntimeResult<Unit> {
  if (next_frame >= MAX_FRAME_SIZE or regs + fn->proto->peakreg > stack.end()) [[unlikely]] {
    return make_error(this, "stack error: stack overflow");
  }

  frames[next_frame++] = Frame{
    .fn        = fn,
    .ip        = fn->proto->code.ptr,
    .exit      = exit,
    .regs      = regs,
    .exporter  = exporter,
    .on_return = on_return,
  };

  return Unit{};
}

auto Gc::deinit() -> void {
  for (auto* obj = std::exchange(first, nullptr); obj;) {
    destroy(std::exchange(obj, obj->next));
  }

  stringtable.deinit(&mem);
  gray_stack.clear();
  gray_stack.shrink_to_fit();
}

auto Gc::destroy(Object* obj) -> void {
  if (!obj) {
    return;
  }

  print("{:p} destroy", static_cast<void*>(obj));

  switch (obj->type) {
    case Object::Type::Refcell:
      mem.release(Value::from(obj).as_object<ObjectRefcell>()->destroy(&mem));
      return;
    case Object::Type::Pair:
      mem.release(Value::from(obj).as_object<ObjectPair>()->destroy(&mem));
      return;
    case Object::Type::Vector:
      mem.release(Value::from(obj).as_object<ObjectVector>()->destroy(&mem));
      return;
    case Object::Type::VectorNode:
      mem.release(Value::from(obj).as_object<ObjectVectorNode>()->destroy(&mem));
      return;
    case Object::Type::Hash:
      mem.release(Value::from(obj).as_object<ObjectHash>()->destroy(&mem));
      return;
    case Object::Type::HashNode:
      mem.release(Value::from(obj).as_object<ObjectHashNode>()->destroy(&mem));
      return;
    case Object::Type::String:
      mem.release(Value::from(obj).as_object<ObjectString>()->destroy(&mem));
      return;
    case Object::Type::Native:
      mem.release(Value::from(obj).as_object<ObjectNative>()->destroy(&mem));
      return;
    case Object::Type::Closure:
      mem.release(Value::from(obj).as_object<ObjectClosure>()->destroy(&mem));
      return;
  }
}

auto Gc::intern(Str sv) -> ObjectString* {
  auto hash = Value::hash_str(sv);
  if (const auto* entry = stringtable.lookup(sv, hash)) {
    return entry->key;
  }

  auto* string = create<ObjectString>(sv);
  stringtable.insert(&mem, string);
  return string;
}

auto Gc::track(Object* obj, Usize size) -> void {
  print("{:p} acquire {} bytes", static_cast<void*>(obj), size);
  obj->next = first;
  first     = obj;
}

auto Gc::needs_collect() const -> bool {
  return ovrld_gc or mem.allocated() > next_gc;
}

auto Vm::collect() -> void {
  if (!gc.needs_collect()) [[likely]] {
    return;
  }

  gc.collect([this] {
    for (const auto& frame : std::span{ frames.data(), next_frame }) {
      gc.mark(&frame.fn->obj);
      for (const auto& val : std::span{ frame.regs, frame.fn->proto->peakreg }) {
        gc.mark(val);
      }
    }

    for (const auto& crate : cargo) {
      gc.mark(crate.shared);
      for (const auto& k : crate.constants) {
        gc.mark(k);
      }
    }

    for (const auto& [key, val, status] : nativetable) {
      if (status == Entry::Status::Alive) {
        gc.mark(&key->obj);
        gc.mark(val);
      }
    }
  });

  //> wipe frame to clean after free (garbage values)
  auto* nextreg = stack.data();
  for (const auto& frame : std::span{ frames.data(), next_frame }) {
    nextreg = std::max(nextreg, frame.regs + frame.fn->proto->peakreg);
  }
  std::fill(nextreg, stack.end(), Value::null());
}

auto Gc::sweep() -> void {
  auto** pos = &first;
  while (auto* obj = *pos) {
    if (std::exchange(obj->is_marked, false)) {
      pos = &obj->next;
    }
    else {
      destroy(std::exchange(*pos, obj->next));
    }
  }
}

auto Gc::trace() -> void {
  while (!gray_stack.empty()) {
    auto* obj = gray_stack.back();
    gray_stack.pop_back();
    blacken(obj);
  }
}

auto Gc::blacken(Object* obj) -> void {
  print("{:p} blacken", static_cast<void*>(obj));

  switch (obj->type) {
    case Object::Type::Refcell:
      mark(Value::from(obj).as_object<ObjectRefcell>()->val);
      break;
    case Object::Type::Pair: {
      const auto* pair = Value::from(obj).as_object<ObjectPair>();
      mark(pair->fst);
      mark(pair->snd);
      break;
    }
    case Object::Type::Vector: {
      const auto* vec = Value::from(obj).as_object<ObjectVector>();
      if (vec->root) {
        mark(&vec->root->obj);
      }
      if (vec->tail) {
        mark(&vec->tail->obj);
      }
      break;
    }
    case Object::Type::VectorNode:
      for (const auto& child : Value::from(obj).as_object<ObjectVectorNode>()->children) {
        mark(child);
      }
      break;
    case Object::Type::Hash:
      if (auto* root = Value::from(obj).as_object<ObjectHash>()->root) {
        mark(&root->obj);
      }
      break;
    case Object::Type::HashNode: {
      const auto* node = Value::from(obj).as_object<ObjectHashNode>();
      for (const auto& [key, val] : node->entries) {
        mark(key);
        mark(val);
      }
      for (auto* child : node->children) {
        mark(&child->obj);
      }
      break;
    }
    case Object::Type::String:
      break;
    case Object::Type::Native:
      mark(&Value::from(obj).as_object<ObjectNative>()->name->obj);
      break;
    case Object::Type::Closure:
      for (const auto& upval : Value::from(obj).as_object<ObjectClosure>()->upvals) {
        mark(upval);
      }
      break;
  }
}

auto Gc::mark(Value value) -> void {
  switch (value.type) {
    case ValueType::Null:
    case ValueType::Real:
    case ValueType::Integer:
    case ValueType::Boolean:
      return;
    case ValueType::Refcell:
    case ValueType::Pair:
    case ValueType::Vector:
    case ValueType::VectorNode:
    case ValueType::Hash:
    case ValueType::HashNode:
    case ValueType::String:
    case ValueType::Native:
    case ValueType::Closure:
      mark(value.as_object());
      return;
  }
}

auto Gc::mark(Object* obj) -> void {
  if (!obj or obj->is_marked) {
    return;
  }

  print("{:p} mark", static_cast<void*>(obj));

  obj->is_marked = true;
  gray_stack.push_back(obj);
}

auto Frame::render() const -> String {
  const auto* proto  = fn->proto;
  const auto& source = proto->crate->source;
  auto        errip  = static_cast<Usize>(std::max<std::ptrdiff_t>(1, ip - proto->code.ptr) - 1);
  auto [lno, cno]    = source.position(proto->locs[errip]);
  return std::format("   [{} {} {}] in {}\n      {}\n", source.path(), lno, cno, Str{ proto->name }, source.line(lno));
}

auto check_arity(const Vm* vm, U32 expected, Usize actual) -> RuntimeResult<Unit> {
  if (actual != expected) [[unlikely]] {
    return make_error(vm, "arity error: expected {} arguments, got {}", expected, actual);
  }
  return Unit{};
}

auto make_closure(const Vm* vm, Value func, Usize arity) -> RuntimeResult<ObjectClosure*> {
  auto* fn = func.as_object<ObjectClosure>();
  unwrap(check_arity(vm, fn->proto->arity, arity));
  return fn;
}

auto make_native(const Vm* vm, Value func, Usize arity) -> RuntimeResult<ObjectNative*> {
  auto* native = func.as_object<ObjectNative>();
  unwrap(check_arity(vm, native->arity, arity));
  return native;
}

template <typename... Args>
auto make_error(const Vm* vm, std::format_string<Args...> fmt, Args&&... args) -> RuntimeErr {
  auto message = std::format(fmt, std::forward<Args>(args)...);

  auto frames = std::span{ vm->frames.data(), vm->next_frame };
  if (!frames.empty()) {
    auto out = std::format("error at {}: {}\n", Str{ frames.back().fn->proto->name }, message);
    out += frames.back().render();
    out += frames.first(frames.size() - 1)     //>
      | std::views::transform(&Frame::render)  //>
      | std::views::join                       //>
      | std::ranges::to<String>();

    return RuntimeErr(std::move(out));
  }

  return RuntimeErr(std::move(message));
}

}  // namespace aloe::internal
