# 9. Searching and reading

```sh
rg --files test_project/tests -g 'test_*.gd'      # suite inventory (-g globs the BASENAME)
rg -n "push_error|emit_signal" src/bullet_volley/   # fail-loud sites (pin exact text in tests)
rg -n "^func test_" test_project/tests/volley/test_volley_bounce.gd
rg -n 'BulletSpawner2D::shoot_once' src/           # where a method lives (files are split, §11/§12)
rg -n "PATTERN_ARGS_ring" src/patterns/            # a generator's signature row
```

- Big files: read the region you need (`Read` with offset/limit); never edit
  a file you have not read.
- Includes are root-relative (`"data/..."`). New `.cpp` files under `src/`
  are picked up automatically (recursive glob).
