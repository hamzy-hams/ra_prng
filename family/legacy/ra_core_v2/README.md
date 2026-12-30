# `legacy/ra_core_v2/` — Generation 2 (`RA-Core v2`)

Historical archive bridge for `ra_core v2` (`Opsi_A3 + W2_D2 + eng_v2_E2`), the
swap-free lag-2 buffered 32-bit 2D addressable generator (`3,520 B` state)
currently frozen as the production baseline on `main`.

- **Canonical Source:** [`../../../src/ra_core/c/`](../../../src/ra_core/c/) (`ra_core.h`, `ra_core.c`, `ra_core_engine.h`, `ra_core_engine.c`)
- **Python / NumPy Package:** [`../../../pip-ra-core/`](../../../pip-ra-core/)
- **Manuscript & Integrity Manifest:** [`../../../research/2026-9_ra-core-paper/MANIFEST.sha256`](../../../research/2026-9_ra-core-paper/MANIFEST.sha256)
- **Statistical Benchmarks:** [`../../../benchmarks/statistical/legacy/ra_core_v2/`](../../../benchmarks/statistical/legacy/ra_core_v2/)
- **Verification:** `python3 tools/ra_dev.py check --quick` from the repository root.

> **Preservation note:** `src/ra_core/c/` remains untouched here so
> `MANIFEST.sha256`, `pip-ra-core/`, and `tools/ra_dev.py` stay 100% green until
> formal promotion to `main`.
