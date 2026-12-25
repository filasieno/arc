# Agent notes (arc)

## Nix development environment

Always use the flake Nix development shell for builds and tests.

```bash
nix develop
make -C pe test
```

If you cannot keep an interactive shell:

```bash
nix develop -c make -C pe test
```

Do not install host clang/gtest to bypass the flake.

## Data-oriented design

Follow Data-Oriented Design. Access paths first. Process homogeneous tables. Do not switch on enums or flags while processing.

## Layout

- Do not call `malloc` / `calloc` / `realloc` / `free`.
- Header style: one line per function declaration, and every struct before any routine.
