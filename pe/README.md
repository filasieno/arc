# Partial evaluator and CESK interpreter

This package is part of the Arc project. It is the oracle for a later self-interpreter. Correctness is the mix equation: for source program `s` and dynamic input `d`, `residual(d)` equals `source(s, d)`. Pointer operators stay out. Existing `addr`/`frame` plus `load`/`store` remain.

The offline structure follows Jones, Gomard, and Sestoft: binding-time analysis computes a congruent finite division, annotations record that division, and the specialist obeys the annotations. Specialization starts at `main`.

This package is a partial evaluator for a small IR with two unit kinds:

- **routine** — classic call/return.
- **sprite** — only tail-called. A sprite may call a sprite (tail) or a routine (classic). `main` is a sprite.

A frame class is declared by name, `class stream;`. Every sprite uses one frame class and names that class before its parameters, `sprite main(stream frame, x)`. The first argument is an instance of that frame class. A sprite may also take extra frame parameters, `sprite copy(stream frame01, stream frame02)`. The fields and size of a class are the variables of every sprite that uses it. A sprite variable is a location in a frame instance and is named `<frame>.<sprite>.<var-name>`. The shorter forms `<sprite>.<var-name>` and `<var-name>` bind to the sprite's current frame instance. Assignment may copy a slot from one instance to another, `frame01.copy.a = frame02.copy.b`. Sprite variables are readable only inside that sprite. Frame locals and parameters live in the current frame environment; they are not global names.

Frame allocation is explicit and names the class. `let other = alloc stream;` creates a new instance of that class. A sprite call passes an instance of the callee's frame class as the first argument, `tail worker(other, 6);`, and may pass further frame instances after that. The runtime allocates the class instance that `main` receives, and it also allocates any extra frame parameters of `main`.

The CESK environment is a persistent Env tree from variables to addresses. The memory store is a persistent piece table. The partial evaluator checkpoints abstract state as a pair of those roots: an Env point and a piece-table point.

## Frontend

The frontend parses with a top-down operator-precedence parser. Expression operators come from a precedence table, and the parser uses an explicit stack. Statements, including nested `if` bodies, also use an explicit stack.

The AST keeps expression trees. The IR is the same language after lowering those trees to ANF statements. AST typechecking always runs. IR typechecking runs only in the debug build. A successful AST typecheck is the condition for lowering.

Expression operators follow C precedence: unary `+` `-` `!` `~`, casts `(i32) x`, `sizeof`, `*` `/` `%`, `+` `-`, `<<` `>>`, `<` `>` `<=` `>=`, `=` `==` `!=`, `&`, `^`, `|`, `&&`, `||`, `?:`, and the comma operator inside parentheses. Arithmetic, bitwise, shift, and remainder operands are numeric or integer as in C. Comparisons are not chained. `&&` and `||` require `bool` operands. A cast converts among numeric types and `bool`. `sizeof` yields the byte width of a primitive type. Locals stay SSA, so assignment, `++`, and `--` remain statements or are omitted. Memory still uses `load` and `store`.

## Access paths

1. **Parser / validator.** Walk the source once, intern names, then classify statements onto routine and sprite job lists. Kernels check call targets and terminators. A qualified sprite variable is accepted only in its owning sprite.
2. **CESK stepper.** Load the packed statement tag, append the current PC to one job list, then run that kernel. `alloc` writes a class header, then one cell per field of that class, and returns the instance base. A sprite tail reads the first argument as that base, checks the header class, then binds the current sprite's private slots at base plus the class field offset. Atom lookup walks the Env key column, then loads the store payload on a hit.
3. **Scope graph, typechecker, and binding-time analysis.** Names live in a scope graph: scopes, declarations, references, and lexical parent edges in SoA columns. Resolution walks parent edges from the reference scope and takes the nearest declaration in the matching namespace. The typechecker reads each resolved name's type from that declaration. Binding-time analysis seeds a worklist with `main`, then analyzes only units reached through `call`, `tail`, and `tail-frame`. Each unit classifies reachable statements onto opcode job lists and lifts a name from static to dynamic when any operand is dynamic. Call-site divisions join by least upper bound; a later polyvariant pass rechecks a call whose arguments are static. An increasing static phi with no static bound is marked `Generalize`. A static annotation that the analysis cannot keep constant is an error.
4. **Residual program calculation.** Binding-time analysis computes a division for every primitive value, including memory cells, routine results, and call arguments. `static` requires that name to stay static and therefore specialized. Specialization updates partially persistent structures: the Env environment, the piece-table store, frame bases, and addresses. Static statements reduce by writing those structures. Dynamic statements are residualized, and a static value used dynamically is lifted to a constant. Each specialization saves and restores the Env root and piece-table root.

## Commands

```bash
nix develop -c make -C pe test
nix develop -c ./pe/build/pe run pe/examples/loop.sprite
nix develop -c ./pe/build/pe specialize pe/examples/loop.sprite
nix develop -c ./pe/build/pe division pe/examples/loop.sprite
nix develop -c ./pe/build/pe residual pe/examples/loop.sprite
```

## Surface syntax

```
routine int add(int a, int b) {
  return a + b;
}

class stream;

sprite main(stream frame, int x) {
  var int main.n;
  frame.main.n = x;
  let int s = add(frame.main.n, 1);
  halt s;
}
```

Every variable and argument is typed. Primitive types are `int`, `bool`, `addr`, signed integers `i8` `i16` `i32` `i64`, unsigned integers `u8` `u16` `u32` `u64`, and floats `f16` `f32` `f64`. `int` is the 64-bit signed integer. Arithmetic requires both operands to have the same numeric type. A frame local uses its class name, `let stream other = alloc stream;`. A frame value may be used as an address. A routine declares its result type, `routine int add(int a, int b)`.

Control flow may use labels, jumps, and SSA joins:

```
label start;
let int i = phi(entry: n, body: k);
br done, finish, body;
jmp start;
```

Memory access uses an address and an integer offset: `let int x = load int frame, 1;` and `store frame, 1, x;`.

Global buffers are declared by name and may be marked `static` or `dynamic`. `buffer data;` is unallocated until `alloc data, n;`. `lazy buffer data, n;` uses Kotlin-style lazy initialization: the first load, store, realloc, or free allocates `n` zeroed cells once, then later accesses reuse that allocation. After `free`, the lazy initializer does not run again. `fixed buffer data, n;` allocates `n` zeroed cells when the program starts, like a C data area. Every buffer still supports `alloc`, `realloc`, and `free`. `realloc data, n;` resizes the cells and keeps the same handle. `free data;` releases the cells; the handle stays and may be allocated again. Cells are read and written with the buffer name, `let int x = load int data, i;` and `store data, i, x;`. The handle is second class: it cannot be bound with `let`, returned, halted, or stored in another buffer. Static partial evaluation of a static buffer matches dynamic evaluation, so a static map or a static interpreter over static data can reduce to a residual constant.

A `static` annotation means the binding-time analysis expects a constant. The residual program is calculated from that division: static statements are reduced, and dynamic statements remain in the residual program. An unannotated parameter follows the division of the specialization inputs.

A sprite call is written `tail next(frame, ...)`, and the first argument is an instance of the callee's frame class. Extra frame arguments follow that first instance. Every sprite call is a tail call. A routine call is written `let int s = add(...)`. A new frame instance is written `let stream other = alloc stream;`.
