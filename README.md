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
