# `legacy/ra_prng2/` — Generation 1 (`RA-PRNG2`)

Historical archive bridge for the first-generation dual-array (`2 x 256` word)
32-bit swap generator documented in the CSAI 2025 / ICCS 2026 manuscripts.

- **Canonical Source:** [`../../../src/ra_prng2/`](../../../src/ra_prng2/) (`c/ra_prng2.c`, `c/ra_prng2_struct.c`, `c/ra_prng2_thread.c`, `python/ra_prng2.py`)
- **Python Binding:** [`../../../bindings/cpython/`](../../../bindings/cpython/)
- **Statistical Benchmarks:** [`../../../benchmarks/statistical/legacy/ra_prng2_original/`](../../../benchmarks/statistical/legacy/ra_prng2_original/)
- **Build & Test:** `make build-c build-ext test` from the repository root.

> **Preservation note:** Source files stay under `src/ra_prng2/` so `Makefile`,
> `setup.py`, `pyproject.toml`, and `tests/` remain unbroken until formal `main`
> consolidation.
