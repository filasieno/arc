# arc

Arc project repository. The partial evaluator lives in [`pe/`](pe/README.md).

```bash
nix develop
make -C pe test
./pe/build/pe run pe/examples/loop.sprite
```

Or:

```bash
nix build .#pe
nix develop -c make -C pe test
```

## Manifesto

### Layouts and data

Everything is a storage engine under a certain point of view. The general-purpose object model is an illusion. Software runs on real hardware with real bandwidth and RAM. Thinking in values and objects is an illusion. Thinking in storage, memory layout, file layout, and compression is the real thing. Data orientation is simpler and can be orders of magnitude faster. It is all about data, transform, and context.

Layouts specify file and memory formats as code. Buffers are managed linearly, with slices. Calls pass primitives and buffer handles. Layouts can encode variable-sized structures, similar to Kaitai Struct. Pointers are replaced by layouts and offsets.

### Partial evaluation

Most transforms should be designed as formal interpreters, with great attention to semantics. This is better than macros because it avoids two language layers: interpretation overhead can be removed, one language is used, and once the user is exposed to partial evaluation they can design formal transformations with efficient implementations. Hiding partial evaluation as an optimizer pass is like providing optimized tail recursion: it is there, but you cannot design around it.

### Offline compilation

Smalltalk showed how powerful a dynamic system is. Once specifications are live and compilation can happen at runtime, a system can be extremely flexible. Templating and macros are poor man's JIT systems.

For example, take a table with a typed payload. Readers, writers, and renderers can be expressed as interpreters, then compiled or partially evaluated at runtime by an offline partial evaluator and code generator, done at runtime. Many database systems do this ad hoc. It should be a key feature of the programming system.
