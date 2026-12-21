# Contributing

External contributions are not officially open yet (per README.md), but
technical feedback and discussion are welcome via the discussion forum, or
by contacting the author (see README.md).

## Build

```bash
make build-c      # compile the CLI programs -> build/bin/{ra_prng2,ra_prng2_thread,ra_prng3}
make build-ext     # compile the shared library -> build/lib/libra_prng2.so
make install        # editable install of the pure-Python ra_prng2 module (pip install -e .)
make dev-install     # same, plus dev dependencies (pytest, build)
make test             # run tests/ (currently an empty scaffold - see tests/)
make clean             # remove build/

pip install .          # end-user install on a fresh machine: also compiles + bundles
                        # bindings.cpython's C engine (requires gcc on that machine)
```

All build output goes to `build/` (gitignored). Do not compile in-place into
`src/`/`bindings/` directories - that produces stray untracked binaries.

## Coding conventions

- C sources compile with `gcc -std=gnu17 -include stdalign.h` (see `Makefile`)
  - GNU extensions are relied on (`clock_gettime`), and `-include stdalign.h`
    supplies the `alignas` macro the sources use without requiring C23.
- Some comments and identifiers are still in Indonesian and have not yet been
  translated to English (noted in README.md) - this is expected, not a bug.
- This PRNG is **not** designed or intended for cryptographic use.

## Benchmarks

`benchmarks/results/` holds precomputed statistical-test output (Dieharder,
NIST STS, TestU01, PractRand) produced manually against the environment
described in README.md ("Benchmarking and Evaluation"). There is currently no
automated benchmark runner (`make bench` prints a pointer to the raw files);
adding one is future work, not part of this refactor.

## Branching & Multi-Versioning

Because bit-exact stream reproducibility is a core guarantee for PRNGs, algorithm
research and production releases follow strict branch and version separation:

- **`main` (production):** Always holds the latest released, CI-passing version
  tagged with SemVer (`vX.Y.Z`). Do not run exploratory experiments directly on
  `main`.
- **`exp/<topic>` (experiments):** Branch from `main` for active research
  (e.g., `exp/stage-a-ablation`). Edit core sources directly under
  `src/ra_core/` on that branch instead of duplicating C files into
  `experiments/`. Keep `experiments/<date>_<topic>/` for `RESULTS.md`,
  configuration, and compact result logs.
- **`promo/vX` (release candidate staging):** Merge selected work from
  `exp/<topic>` here to run the full **Tier 3 Promotion Gate** in
  [`docs/TESTING_SOP.md`](docs/TESTING_SOP.md) before merging into `main` and
  tagging `vX.0.0`.
- **Stream stability rule:** Any change that alters the output stream for the
  same `(key, addr_hi)` **must** bump the major version (e.g., `v2` → `v3`) or
  introduce a new named variant. Never silently mutate an existing released
  stream.
- **Multi-version maintenance (`release/v2.x`):** Once `v3` lands on `main`,
  maintain `v2` (compiler fixes, wrapper/NumPy compatibility, doc patches) on a
  dedicated `release/v2.x` branch tagged `v2.x.y` so existing users keep
  bit-exact reproducibility without blocking `main`.

## Repository layout

See `docs/STRUCTURE.md`. Testing gates and promotion requirements are defined
in [`docs/TESTING_SOP.md`](docs/TESTING_SOP.md).
