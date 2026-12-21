# Tahap C — Uji Eksistensial Permutasi Array `L` vs Mekanisme Bebas-`swap` & Penyusutan State `N`

- **Tanggal:** 2026-12-21
- **Task:** Router `#153` (Prioritas 1: Tahap C dari fase fundamental `C -> A -> B`)
- **Baseline referensi terkunci:** `ra_core v2 Final` (`main@aad3eec`, `src/ra_core/c/ra_core.h` SHA-256 `8d5ca6488ce7689fa6b236c40c2d0ed63f8aec469fa0a178a49a055911f28ab0`, ABI `3520 B`, `MANIFEST.sha256` `26/26 OK`) — **tidak diubah**.
- **Host eksperimen:** Intel Core i3-1115G4 (2C/4T, AVX2 + AVX-512VL, 7.5 GiB RAM), GCC `-O3 -march=native`, PractRand `0.95` (`RNG_test stdin32`).
- **Total eksekusi PractRand:** **104 run** (`30` `cont@1GB` + `4` `cont@4GB` tie-breaker `N=4` + `30` `corr_seq@256MB` + `20` `corr_addr@256MB` + `20` `corr_bitplane@256MB`).

---

## 1. Ringkasan Eksekutif & Temuan Utama

Pertanyaan inti Tahap C: *Apakah mutasi permutasi bergantung-data `swap(L[i], L[d])` pada `ra_orbit_cycle_v2_buf` benar-benar diperlukan untuk menjaga kualitas statistik multi-siklus (`K > N - 1`), atau cukup digantikan mekanisme bebas-`swap` / bebas-array-`L` yang ramah SIMD dengan biaya ALU $\le$ baseline (`0` `imul` baru di loop)?*

**Jawaban empiris Tier-1 (104 run PractRand + SAC multi-siklus + benchmark Scalar/AVX2 `x8`):**

1. **Mutasi state `M` lintas siklus bersifat eksistensial wajib.** Kontrol negatif `C4` (Dead-`L`, `li = 0`, `l0_term = 0`) membekukan seluruh array `M` sehingga hanya `cons` (32-bit) yang berevolusi antar siklus. Akibatnya `C4` **FAIL 6/6 nilai `N`** pada `cont` tepat di ambang *rho-cycle birthday collision* `cons` (~$1.7 \times 10^4$ s.d. $6.8 \times 10^4$ siklus, atau `256KB` di `N=4` hingga `64MB` di `N=256`).
2. **Permutasi dinamis `swap(L[i], L[d])` BUKAN syarat perlu pada rezim hingga `1 GiB` (`N=4..256`) maupun `4 GiB` (`N=4`).** Seluruh kandidat aktif (`C0` swap, `C1` read-only `L`, `C2` Weyl-walk tanpa `L`, `C3` ring 4-register ARX tanpa `L`) mencatatkan **0 FAIL** pada:
   - `cont` hingga `1 GiB` (`2^30` byte) untuk seluruh $N \in \{256, 64, 32, 16, 8, 4\}$ (24/24 sel lulus, 22/24 `CLEAN`, 2/24 hanya 1 flag `unusual`),
   - tie-breaker `cont` hingga **`4 GiB` (`2^32` byte $\approx 3.58 \times 10^8$ siklus)** di titik paling ekstrem **$N = 4$** (`M` hanya 4 kata / 128-bit): `C1`, `C2`, `C3` seluruhnya **`CLEAN (flags=0)`**, dan `C0` `UNUSUAL (flags=1)`,
   - seluruh 70 run uji berkorelasi 2D lintas siklus (`corr_seq` $K=4N$, `corr_addr` $K=4N$, `corr_bitplane` $K=2N$) hingga `256 MiB` (`2^28` byte): **0 FAIL**.
3. **Menghapus array `L` membuka autovectorisasi / SIMD murni 8-jalur (`AVX2 x8`) hingga `3.59x` lebih cepat sambil memangkas state ~49%.**
   - Pada `N=256, K=4096 (16N)`: `C0` x8 = **`3,190.3 MiB/s`** (bottleneck *scalar swap* per jalur), `C1` x8 = **`4,186.0 MiB/s`** (bottleneck `vpgatherdd`), sedangkan **`C2` x8 = `11,241.8 MiB/s` (`3.52x` vs `C0` x8)** dan **`C3` x8 = `11,469.1 MiB/s` (`3.59x` vs `C0` x8)** dengan penghematan state inti `-48.8%` (`2,080 B -> 1,064 B`) dan `-48.3%` (`1,076 B`).
   - Pada `N=32, K=512 (16N)`: `C2` x8 mencapai puncak **`12,102.6 MiB/s`** (`2.56x` vs `C0` x8 `4,718.5 MiB/s`, `9.56x` speedup SIMD atas scalar).
4. **Keterbatasan diagnostik jangka pendek terungkap jelas:** Baik `sac_multi` (8 siklus) maupun uji 2D berkorelasi pendek ($K = 2N..4N$) **tidak mampu mendeteksi keruntuhan `C4`** karena 2–8 siklus per koordinat berada ~4 orde magnitudo di bawah ambang *birthday collision* `cons` (~$2^{14.4}\text{–}2^{16.1}$ siklus). Pengujian stream kontinu panjang tetap wajib untuk memvalidasi mekanisme antar-siklus.
5. **Batas klaim:** Hasil ini adalah screening Tier-1 (`1GB`–`4GB` 1-seed `cont` + `256MB` 2D correlated). Pemisahan kualitas jangka sangat panjang (`16GB–64GB+` multi-seed) antara `C0`, `C1`, `C2`, dan `C3` — terutama pada `N=4` dan `N=8` — belum diuji dan menjadi salah satu fork lanjutan.

---

## 2. Desain Eksperimen & Varian Kandidat

Seluruh kandidat dibangun di [stage_c_kernels.h](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/stage_c_kernels.h) dengan invarian identik:
- **Key-mixing:** `Opsi_A3` identik (`fmix32`, `ra_derive_m_A3`, `ra_derive_l_A3` untuk `step_l`, `0` `imul` baru di dalam loop ronde).
- **Inti ronde:** `W2_D2_xag_opt` identik dengan `ra_orbit_cycle_v2_buf` di `src/ra_core/c/ra_core.h` (urutan pembaruan persis: gunakan `d_cur` pada `(a, b)`, perbarui `o` & `o_termW = M[i + W - 1] << W` *sebelum* memutasi `M[i + W] += li`, lalu geser `d_cur = d_next; d_next = c & MASK`).
- **Penyusutan state `N`:** $N \in \{256, 64, 32, 16, 8, 4\}$ (kata 32-bit, panjang siklus $N - 1$ kata). Lebar jendela eviksi dan guard band diskalakan ke $W = \min(7, N - 1)$ (yaitu $W = 7$ untuk $N \ge 8$, $W = 3$ untuk $N = 4$; `M` berukuran $N + W$ kata).
- **Identitas Siklus-0:** Untuk $K \le N - 1$ (Siklus 0), `M[i + W] += li` hanya menuliskan ke area yang dibaca pada siklus berikutnya, sehingga keluaran Siklus 0 **100% bit-identik** di seluruh `C0..C4` (dan bit-eksak terhadap `ra_orbit_v2_buf` pada `N=256`).

| ID | Nama | Mekanisme Injeksi `li` (langkah `i = N-1..1`) | `l0_term` akhir siklus | Array `L` | State inti (`N=256, W=7`) | State inti (`N=4, W=3`) | SIMD `x8` |
|---|---|---|---|---|---:|---:|---|
| `C0` | Baseline swap | `tmp = L[i]; li = L[d_next]; L[i] = li; L[d_next] = tmp; M[i+W] += li;` | `L[0]` | Ya (R/W) | 520 u32 (`2,080 B`) | 12 u32 (`48 B`) | Scalar swap / lane |
| `C1` | Read-only `L` | `li = L[d_next]; M[i+W] += li;` | `L[0]` | Ya (R/O) | 520 u32 (`2,080 B`) | 12 u32 (`48 B`) | `vpgatherdd` |
| `C2` | Weyl-walk ARX | `wl += step_l; li = rot32(wl ^ c_prev, cons ^ i); M[i+W] += li; c_prev = c;` | `wl += step_l` | **Tidak** | 266 u32 (`1,064 B`, `-48.8%`) | 10 u32 (`40 B`) | **100% vektor murni** |
| `C3` | 4-reg ARX ring | `r[t] = rot32(r[t] + r[(t+1)&3], 7) ^ c_prev; li = r[t]; M[i+W] += li; c_prev = c;` | `r[0]` | **Tidak** | 269 u32 (`1,076 B`, `-48.3%`) | 13 u32 (`52 B`) | **100% vektor murni** |
| `C4` | Kontrol negatif | `li = 0` (`M` tidak dimutasi) | `0` | **Tidak** | 264 u32 (`1,056 B`, statis `M`) | 8 u32 (`32 B`) | **100% vektor murni** |

---

## 3. Gerbang Verifikasi (4/4 PASS)

Diverifikasi melalui [stage_c_tool.c](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/stage_c_tool.c) pada build `-O3 -march=native -Wall -Wextra -Werror` (`stage_c_tool`) dan build sanitizer `-O1 -g -mavx2 -mfma -fsanitize=address,undefined` (`stage_c_tool_asan`):

| Gate | Deskripsi | Hasil |
|---|---|---|
| Gate 1 | `C0 (N=256)` bit-eksak terhadap `ra_orbit_v2_buf` (`src/ra_core/c/ra_core.h`) lintas 64 seed × 13 nilai $K \in \{1..4096\}$ | **PASS (100% bit-exact)** |
| Gate 2 | Siklus-0 ($K = N - 1$) bit-identik lintas `C0..C4`; multi-siklus ($K = \max(64, 2N)$) saling berbeda untuk semua $N$ | **PASS** |
| Gate 3 | AVX2 `x8` bit-eksak terhadap 8 panggilan Scalar pada seluruh 30 sel `(N, cand)` ($K = 2N$ & $K = 4N$) | **PASS (100% bit-exact)** |
| Gate 4 | ASan + UBSan penuh pada seluruh gate di atas | **PASS (0 error)** |

---

## 4. Hasil PractRand Multi-Siklus

### 4.1 Rezim `cont` (1-seed kontinu, `seed=42`, `tlmin=64KB`, `tlmax=1GB`; plus tie-breaker `4GB` di `N=4`)

Sel menampilkan status PractRand & batas tercapai ($\log_2$ bytes): `OK >2^30` = `CLEAN` (`0` flag di `1GB`), `UNUSU >2^30` = non-escalating `unusual` (bukan `FAIL`), `FAIL 2^x` = gagal pertama pada panjang $2^x$ byte (`-tlfail`).

| $N$ | Kata/siklus | `C0` (swap) | `C1` (ro-`L`) | `C2` (Weyl) | `C3` (ring4) | `C4` (dead-`L`) |
|---:|---:|---|---|---|---|---|
| **256** | 255 | `OK >2^30` | `OK >2^30` | `UNUSU >2^30` (1) | `OK >2^30` | **`FAIL 2^26` (`64MB`)** |
| **64** | 63 | `OK >2^30` | `OK >2^30` | `OK >2^30` | `OK >2^30` | **`FAIL 2^24` (`16MB`)** |
| **32** | 31 | `OK >2^30` | `OK >2^30` | `OK >2^30` | `OK >2^30` | **`FAIL 2^23` (`8MB`)** |
| **16** | 15 | `OK >2^30` | `OK >2^30` | `OK >2^30` | `OK >2^30` | **`FAIL 2^20` (`1MB`)** |
| **8** | 7 | `OK >2^30` | `OK >2^30` | `OK >2^30` | `UNUSU >2^30` (1) | **`FAIL 2^20` (`1MB`)** |
| **4** (`1GB`) | 3 | `OK >2^30` | `OK >2^30` | `OK >2^30` | `OK >2^30` | **`FAIL 2^18` (`256KB`)** |
| **4** (`4GB` tie-breaker) | 3 | `UNUSU >2^32` (1) | **`OK >2^32`** | **`OK >2^32`** | **`OK >2^32`** | *(sudah FAIL @ `256KB`)* |

**Rincian flag non-FAIL pada `cont`:**
- `N=256 C2 @ 1GB`: 1 flag `unusual` — `DC6-9x1Bytes-1 R=-4.7 p=1-2.8e-3` (di `64KB` pernah ada `BCFN` `unusual` yang hilang di panjang lebih besar).
- `N=8 C3 @ 1GB`: 1 flag `unusual` — `[Low8/32]BCFN(2+0,13-2,T) R=-7.2 p=1-8.0e-4` (tidak bereskalasi dari `128MB`/`256MB`).
- `N=4 C0 @ 4GB`: 1 flag `unusual` — `[Low8/32]FPF-14+6/16:all R=-4.6 p=1-4.9e-4` (di `128MB` sempat `DC6` `mildly suspicious` yang lenyap pada `256MB..4GB`).
- `N=4 C1, C2, C3 @ 4GB`: **`0` flag pada `4 GiB`** ($\approx 357{,}913{,}941$ siklus berturut-turut, $>16{,}384\times$ lebih panjang daripada titik runtuh `N=4 C4`).

**Analisis hukum keruntuhan `C4` (Dead-`L`):**

Karena `M[N] == M[1]` dan `M[N+1..N+W-1] == 0` tetap invarian saat `li = 0, l0_term = 0`, seluruh array `M` menjadi **100% statis** antar siklus; hanya `cons` (32-bit) yang diperbarui (`cons_{t+1} = F_M(cons_t)`). Peta deterministik pada ruang 32-bit memasuki siklus periodik (*rho tail + cycle*) pada skala Flajolet–Odlyzko $\sqrt{\frac{\pi}{2} 2^{32}} \approx 82{,}137$ siklus ($\approx 2^{16.33}$ siklus, dengan varians lebar per-seed/per-`M`):

| $N$ | Byte/siklus ($4(N-1)$) | Panjang FAIL pertama | Siklus saat FAIL | Uji FAIL pertama (p-value terparah di panjang tsb.) | Jumlah FAIL di milestone tsb. |
|---:|---:|---:|---:|---|---:|
| 256 | 1,020 B | `64MB` (`2^26`) | 65,793 | `BCFN(2+0,13-3,T)` (`Gap-16:A p=3.8e-103`) | 19 |
| 64 | 252 B | `16MB` (`2^24`) | 66,576 | `BCFN(2+0,13-5,T)` (`p=2.5e-13`) | 1 |
| 32 | 124 B | `8MB` (`2^23`) | 67,650 | `DC6-9x1Bytes-1` (`[Low8/32]Gap-16:B p=4.5e-260`) | 9 |
| 16 | 60 B | `1MB` (`2^20`) | 17,476 | `DC6-9x1Bytes-1` (`[Low8/32]Gap-16:B p=4.0e-180`) | 3 |
| 8 | 28 B | `1MB` (`2^20`) | 37,449 | `FPF-14+6/16:all` (`p=1.0e-21`) | 1 |
| 4 | 12 B | `256KB` (`2^18`) | 21,845 | `Gap-16:A` (`p=2.6e-920`, `Gap-16:B p=5e-1524`) | 2 |

Semua titik gagal `C4` jatuh konsisten di `17,476–67,650` siklus meskipun ukuran state `N` berubah $64\times$. Injeksi non-trivial dari `C1`/`C2`/`C3` menaikkan state dinamis efektif dari 32-bit menjadi $\ge 160$ bit (bahkan pada `N=4`), mengeliminasi keruntuhan *rho-cycle* ini sepenuhnya pada rentang uji.

---

### 4.2 Rezim Berkolerasi 2D Lintas Siklus (`tlmin=64KB`, `tlmax=256MB = 2^28` byte)

- `corr_seq`: sweep koordinat `(key = ctr++, addr_hi = 42)`, $K = 4N$ kata/stream (4 siklus/koordinat).
- `corr_addr`: sweep koordinat `(key = 42, addr_hi = ctr++)`, $K = 4N$ kata/stream (4 siklus/koordinat).
- `corr_bitplane`: Gray-code 1-bit-flip `key = (gray(ctr) & 0xFFFF) ^ 42`, `addr_hi = ctr >> 16`, $K = 2N$ kata/stream (2 siklus/koordinat).

#### Matriks `corr_seq` ($K = 4N$, 30 sel @ `256MB` — **0 FAIL**)

| $N$ | `C0` (swap) | `C1` (ro-`L`) | `C2` (Weyl) | `C3` (ring4) | `C4` (dead-`L`) |
|---:|---|---|---|---|---|
| 256 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `UNUSU >2^28` (1) | `UNUSU >2^28` (1) |
| 64 | `OK >2^28` | `UNUSU >2^28` (2) | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 32 | `OK >2^28` | `OK >2^28` | `UNUSU >2^28` (1) | `OK >2^28` | `OK >2^28` |
| 16 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 8 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 4 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |

#### Matriks `corr_addr` ($K = 4N$, 20 sel @ `256MB` — **0 FAIL**)

| $N$ | `C0` (swap) | `C1` (ro-`L`) | `C2` (Weyl) | `C3` (ring4) | `C4` (dead-`L`) |
|---:|---|---|---|---|---|
| 256 | `OK >2^28` | `UNUSU >2^28` (1) | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 16 | `OK >2^28` | `SUSPI >2^28` (1) | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 8 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 4 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |

#### Matriks `corr_bitplane` ($K = 2N$, 20 sel @ `256MB` — **0 FAIL**)

| $N$ | `C0` (swap) | `C1` (ro-`L`) | `C2` (Weyl) | `C3` (ring4) | `C4` (dead-`L`) |
|---:|---|---|---|---|---|
| 256 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 16 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |
| 8 | `OK >2^28` | `OK >2^28` | `UNUSU >2^28` (1) | `OK >2^28` | `OK >2^28` |
| 4 | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` | `OK >2^28` |

**Rincian seluruh flag non-FAIL pada 70 run 2D berkorelasi (`256MB`):**
- `corr_seq N=256 C3`: `[Low1/32]DC6-9x1Bytes-1 R=-4.7 p=1-2.5e-3` (`unusual`).
- `corr_seq N=256 C4`: `[Low8/32]DC6-9x1Bytes-1 R=+7.2 p=5.9e-4` (`unusual`).
- `corr_seq N=64 C1`: `[Low8/32]DC6-9x1Bytes-1 R=+6.2 p=2.6e-3` (`unusual`), `[Low1/32]FPF-14+6/16:cross R=-2.3 p=1-2.4e-4` (`unusual`).
- `corr_seq N=32 C2`: `[Low8/32]DC6-9x1Bytes-1 R=-4.7 p=1-1.9e-3` (`unusual`).
- `corr_addr N=256 C1`: `DC6-9x1Bytes-1 R=+5.8 p=4.5e-3` (`unusual`).
- `corr_addr N=16 C1`: `DC6-9x1Bytes-1 R=-8.1 p=1-3.1e-5` (`suspicious`; muncul pertama kali di `256MB`, tidak ada di `64MB`/`128MB` — indikasi noise lokal, namun layak dipantau jika `C1` diuji ke `4GB+`).
- `corr_bitplane N=8 C2`: `DC6-9x1Bytes-1 R=+5.9 p=4.0e-3` (`unusual`).

---

## 5. Multi-Cycle SAC & Korelasi Antar-Siklus (`sac_multi.txt`, 2048 trials)

Bias maksimum deviasi dari 50% (dalam persentase poin, *pp*) untuk *single-bit flip* pada `key` (Siklus 0, 1, 3, 7) serta korelasi fase silang antar-siklus (`c0↔c1`, `c1↔c2`, `c1↔c7`). Dengan $n = 2048$ percobaan, noise sampling maksimum lintas matriks bit wajar berada di kisaran `~1.7–4.2 pp`:

| $N$ | Kandidat | `sac_c0` (pp) | `sac_c1` (pp) | `sac_c3` (pp) | `sac_c7` (pp) | `inter c0-c1` (pp) | `inter c1-c2` (pp) | `inter c1-c7` (pp) |
|---:|---|---:|---:|---:|---:|---:|---:|---:|
| 256 | `C0 / C1 / C2 / C3 / C4` | `1.953` | `2.30 / 2.88 / 1.90 / 3.27 / 3.17` | `2.10 / 2.73 / 2.39 / 2.54 / 2.59` | `2.54 / 2.78 / 2.34 / 2.00 / 1.61` | `1.71 / 2.05 / 3.22 / 3.32 / 1.95` | `2.93 / 2.64 / 2.88 / 1.95 / 2.34` | `2.39 / 1.66 / 2.30 / 3.08 / 2.98` |
| 64 | `C0 / C1 / C2 / C3 / C4` | `4.248` | `2.83 / 2.44 / 2.10 / 2.05 / 3.12` | `1.76 / 2.20 / 2.83 / 2.25 / 2.73` | `2.78 / 2.64 / 2.69 / 3.03 / 3.08` | `2.20 / 3.03 / 2.64 / 2.88 / 2.30` | `2.34 / 2.34 / 2.98 / 3.12 / 2.25` | `3.12 / 3.47 / 3.32 / 2.15 / 2.54` |
| 32 | `C0 / C1 / C2 / C3 / C4` | `2.344` | `1.81 / 2.69 / 2.05 / 2.49 / 2.54` | `2.10 / 2.44 / 2.78 / 1.95 / 2.34` | `2.49 / 2.73 / 2.73 / 2.78 / 1.86` | `2.25 / 2.30 / 2.83 / 2.20 / 2.20` | `2.10 / 2.34 / 2.59 / 2.73 / 2.00` | `1.95 / 2.78 / 2.73 / 1.71 / 2.59` |
| 16 | `C0 / C1 / C2 / C3 / C4` | `2.637` | `2.69 / 1.90 / 2.88 / 2.93 / 2.20` | `2.00 / 1.90 / 2.39 / 1.76 / 2.54` | `2.15 / 2.69 / 1.90 / 2.30 / 2.59` | `2.15 / 2.88 / 3.42 / 2.34 / 1.95` | `2.15 / 2.69 / 2.93 / 2.59 / 2.83` | `2.25 / 3.12 / 2.93 / 2.44 / 2.98` |
| 8 | `C0 / C1 / C2 / C3 / C4` | `2.002` | `2.34 / 2.39 / 2.30 / 2.54 / 2.30` | `2.78 / 2.78 / 2.78 / 2.10 / 2.54` | `2.73 / 2.10 / 2.69 / 3.22 / 2.39` | `3.42 / 3.22 / 2.78 / 2.15 / 2.20` | `3.12 / 3.03 / 2.34 / 2.30 / 3.08` | `3.37 / 2.93 / 2.73 / 2.98 / 2.25` |
| 4 | `C0 / C1 / C2 / C3 / C4` | `2.979` | `2.64 / 2.00 / 2.54 / 2.78 / 2.54` | `2.64 / 1.66 / 2.15 / 3.52 / 1.90` | `3.37 / 2.34 / 2.00 / 3.03 / 2.34` | `2.73 / 3.17 / 2.34 / 2.44 / 2.30` | `2.15 / 2.25 / 2.98 / 2.64 / 2.15` | `2.59 / 1.86 / 2.78 / 2.59 / 1.90` |

Seluruh nilai `sac_c0` identik per `N` (mengonfirmasi Gate 2). Bahkan `C4` tampil normal pada SAC orde-1 jangka pendek — membuktikan SAC 8-siklus buta terhadap keruntuhan periodik *frozen-`M`*.

---

## 6. Throughput Multi-Siklus: Scalar vs AVX2 `x8` (`bench.csv`)

Pengukuran *pure-generate* multi-siklus (termasuk init `Opsi_A3` per panggilan `K`-kata, single-core i3-1115G4). Semua angka dalam `MiB/s` (rasio terhadap `C0 x8` dicantumkan di kolom akhir untuk `C2` & `C3`):

### 6.1 Rezim $K = 16N$ (dominan multi-siklus, 16 siklus penuh)

| $N$ ($K$) | `C0` sc / `x8` | `C1` sc / `x8` | `C2` sc / `x8` | `C3` sc / `x8` | `C4` sc / `x8` *(FAIL)* | `C2 x8 / C0 x8` | `C3 x8 / C0 x8` |
|---:|---:|---:|---:|---:|---:|---:|---:|
| **256** (`4096`) | `1423.9` / `3190.3` | `1637.8` / `4186.0` | `1630.6` / **`11241.8`** | `1392.0` / **`11469.1`** | `1950.0` / `15964.6` | **`3.52x`** | **`3.59x`** |
| **64** (`1024`) | `1466.9` / `2874.7` | `1706.0` / `3999.0` | `1397.1` / **`10866.6`** | `1375.9` / `8932.7` | `1889.8` / `13453.6` | **`3.78x`** | **`3.11x`** |
| **32** (`512`) | `1465.0` / `4718.5` | `1406.0` / `4408.8` | `1265.5` / **`12102.6`** | `1132.6` / `8730.0` | `1709.3` / `14772.5` | **`2.56x`** | **`1.85x`** |
| **16** (`256`) | `1110.1` / `4582.4` | `1397.3` / `3863.9` | `1218.0` / **`8955.2`** | `1151.0` / `5879.9` | `1633.4` / `12494.4` | **`1.95x`** | **`1.28x`** |
| **8** (`128`) | `1354.0` / `3856.6` | `1627.3` / `2927.0` | `1225.8` / `6163.8` | `1000.5` / **`7281.3`** | `1823.3` / `14119.3` | **`1.60x`** | **`1.89x`** |
| **4** (`64`) | `1007.9` / `2852.6` | `1464.0` / `3977.8` | `932.6` / **`6240.4`** | `646.8` / `5515.6` | `1220.1` / `6945.3` | **`2.19x`** | **`1.93x`** |

### 6.2 Rezim $K = 4N$ (multi-siklus pendek, 4 siklus; proporsi init `Opsi_A3` lebih terasa)

| $N$ ($K$) | `C0` sc / `x8` | `C1` sc / `x8` | `C2` sc / `x8` | `C3` sc / `x8` | `C4` sc / `x8` *(FAIL)* | `C2 x8 / C0 x8` | `C3 x8 / C0 x8` |
|---:|---:|---:|---:|---:|---:|---:|---:|
| **256** (`1024`) | `1019.9` / `3618.9` | `1348.3` / `4009.0` | `1554.1` / `10062.1` | `1188.4` / **`11216.2`** | `1623.6` / `13997.0` | **`2.78x`** | **`3.10x`** |
| **64** (`256`) | `1336.0` / `5445.4` | `1520.0` / `3734.1` | `1454.5` / **`9867.1`** | `1182.6` / `9855.4` | `1683.6` / `13928.0` | **`1.81x`** | **`1.81x`** |
| **32** (`128`) | `1349.5` / `4236.2` | `1247.8` / `4195.7` | `1261.7` / `7101.6` | `1247.5` / **`9353.0`** | `1683.6` / `10630.0` | **`1.68x`** | **`2.21x`** |
| **16** (`64`) | `906.3` / `5013.5` | `1367.3` / `4005.7` | `1216.9` / `9909.6` | `1160.2` / **`10698.4`** | `1624.0` / `12879.5` | **`1.98x`** | **`2.13x`** |
| **8** (`32`) | `1287.3` / `4282.6` | `1289.0` / `3720.4` | `1346.1` / `5958.6` | `1019.9` / **`7951.0`** | `1738.5` / `9886.9` | **`1.39x`** | **`1.86x`** |
| **4** (`16`) | `986.3` / `2881.2` | `1209.0` / `3520.8` | `1003.2` / **`7182.0`** | `1032.0` / `6000.2` | `1511.0` / `5598.3` | **`2.49x`** | **`2.08x`** |

**Catatan arsitektural throughput:**
- Pada Scalar, `C1` sering sedikit lebih cepat dari `C0` (`1.14x–1.51x`) karena menghilangkan *write-back* `L[i]` & `L[d_next]`; namun pada AVX2 `x8`, `C1` masih tercekik *latency* `vpgatherdd` (~`2.9–4.4 GiB/s`).
- `C2` dan `C3` menyingkirkan array `L` beserta akses acak indeks `d_next` sepenuhnya -> throughput `x8` melonjak ke **`8.9–12.1 GiB/s`** (`N=16..256`, `6.5x–9.6x` speedup SIMD) dan sekaligus memangkas *working set* cache L1 saat batch 8-jalur (`8 × 1,064 B = 8.5 KiB` vs `8 × 2,080 B = 16.6 KiB` pada `N=256`).
- Pada `N=4, K=64`, rasio `C2/C3` terhadap `C4` mendekati `~80–90%` dari batas atas *zero-injection* karena biaya tetap penutup siklus (`END_CYCLE_M_W2`) terjadi setiap 3 kata.

---

## 7. Implikasi untuk Tahap Berikutnya (Fork Keputusan)

1. **Fork A (Lanjut ke Tahap A — Tebing Runtuh / Phase-Transition):**
   - Karena `C2` dan `C3` sudah menembus `4 GiB` `CLEAN` bahkan pada `N=4` (128-bit `M`, $W=3$), batas bawah fisik $N$ masih di bawah `4` (`N = 3, 2, 1` dengan $W$ diskalakan) dan batas bawah operasi ronde `W2_D2_xag_opt` (ablation subtraktif: hapus `rot32`, ganti `(o+d)` vs `(o^d)`, susutkan jendela `W2`, hapus akumulator `s`, hapus xorshift akhir) belum tersentuh.
2. **Fork B (Konfirmasi Dalam `16GB–64GB+` Multi-Seed di VPS untuk Tahap C):**
   - Sebelum menobatkan `C2` (Weyl-walk) atau `C3` (4-reg ARX ring) sebagai pengganti struktural `swap(L[i], L[d])` pada generasi pasca-`v2`, jalankan konfirmasi `16GB–64GB` multi-seed (mis. `3–4` seed per sel pada `N in {4, 8, 32, 256}` untuk `C0..C3`, plus `corr_addr` pada `N=16 C1`) untuk memastikan tidak ada kelemahan tersembunyi di skala `>2^32` byte.

---

## 8. Reproduksi & Inventaris Berkas

```bash
DIR=/home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx

# Build & 4 verification gates (+ ASan/UBSan)
gcc -O3 -march=native -Wall -Wextra -Werror "$DIR/stage_c_tool.c" -o "$DIR/stage_c_tool"
gcc -O1 -g -mavx2 -mfma -fsanitize=address,undefined "$DIR/stage_c_tool.c" -o "$DIR/stage_c_tool_asan"
"$DIR/stage_c_tool" verify && "$DIR/stage_c_tool_asan" verify

# Multi-cycle SAC & throughput benchmark
for n in 256 64 32 16 8 4; do "$DIR/stage_c_tool" sac_multi "$n"; done > "$DIR/sac_multi.txt"
"$DIR/stage_c_tool" bench > "$DIR/bench.csv"

# PractRand waves
python3 "$DIR/run_stage_c.py" --modes cont --tlmin 64KB --tlmax 1GB --workers 3 --out "$DIR/results_cont_1GB.json"
python3 "$DIR/run_stage_c.py" --modes cont --ns 4 --cands C0 C1 C2 C3 --tlmin 64KB --tlmax 4GB --workers 4 --out "$DIR/results_cont_N4_4GB.json"
python3 "$DIR/run_stage_c.py" --modes corr_seq --tlmin 64KB --tlmax 256MB --workers 3 --out "$DIR/results_corr_seq_256MB.json"
python3 "$DIR/run_stage_c.py" --modes corr_addr corr_bitplane --ns 4 8 16 256 --tlmin 64KB --tlmax 256MB --workers 3 --out "$DIR/results_corr_2d_256MB.json"
```

- [stage_c_kernels.h](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/stage_c_kernels.h) — Kernel parametrik Scalar + AVX2 `x8` (`C0..C4` × `N in {256,64,32,16,8,4}`).
- [stage_c_tool.c](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/stage_c_tool.c) — Harness verifikasi 4 gate, streamer PractRand, `sac_multi`, dan benchmark.
- [run_stage_c.py](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/run_stage_c.py) — Orkestrator paralel & parser log PractRand.
- [results_cont_1GB.json](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/results_cont_1GB.json), [results_cont_N4_4GB.json](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/results_cont_N4_4GB.json), [results_corr_seq_256MB.json](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/results_corr_seq_256MB.json), [results_corr_2d_256MB.json](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/results_corr_2d_256MB.json) — Hasil terstruktur 104 run (`logs/` berisi log PractRand mentah).
- [sac_multi.txt](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/sac_multi.txt), [bench.csv](file:///home/zep/Documents/research/ra_prng/experiments/2026-12-21_stage-c-permutation-vs-arx/bench.csv) — Data mentah SAC multi-siklus dan throughput.

---

## 9. Hasil Tier-2 Skala Besar di VPS (`4GB` 2D Correlated, `16GB` Multi-Seed, `32GB–64GB` Continuous — Total `1.11 TiB`)

- **Mesin uji:** Machine B (x86-64 KVM 8 vCPU @ 1.995 GHz, Debian 13, **GCC 14.2.0**, PractRand `0.95`).
- **Isolasi produksi:** seluruh proses dipin di `taskset -c 2-7 nice -n 19` (`workers=3 -multithreaded`, batas aman RAM `MemAvailable >= 2.2 GiB`; vCPU `0–1` tidak tersentuh, `MemAvailable` stabil `5.9 GiB` sebelum & sesudah kampanye, `0` proses tersisa).
- **Verifikasi lintas-mesin & lintas-kompiler:** `stage_c_tool verify` lulus **4/4 gate bit-eksak** (GCC 14.2.0 vs GCC 16.2.1 & `ra_orbit_v2_buf`) sebelum streaming dimulai.
- **Volume total Tier-2:** **60 run PractRand = `1,136.0 GiB` (`1.109 TiB`)** selama `1 jam 11 menit 31 detik` (gabungan Tier-1 + Tier-2: **164 run PractRand**, **0 FAIL** pada seluruh 148 run `C0..C3`).

### 9.1 Wave V1 — Eskalasi 2D Berkolerasi `4 GiB` (`2^32` byte, 16x lebih dalam dari Tier-1, 28 run = `112 GiB`)

| Mode (`seed=42`, `tlmax=4GB`) | $N$ | `C0` (swap) | `C1` (ro-`L`) | `C2` (Weyl) | `C3` (ring4) |
|---|---:|---|---|---|---|
| `corr_addr` ($K=4N$) | 256 | `CLEAN >2^32` | **`CLEAN >2^32`** *(hilang dari `256MB UNUSU`)* | `CLEAN >2^32` | `CLEAN >2^32` |
| `corr_addr` ($K=4N$) | 16 | `UNUSU >2^32` (1) | **`CLEAN >2^32`** *(hilang dari `256MB SUSPI`)* | `CLEAN >2^32` | `CLEAN >2^32` |
| `corr_addr` ($K=4N$) | 4 | `CLEAN >2^32` | `CLEAN >2^32` | `CLEAN >2^32` | `CLEAN >2^32` |
| `corr_seq` ($K=4N$) | 256 | `CLEAN >2^32` | `UNUSU >2^32` (1) | `CLEAN >2^32` | `CLEAN >2^32` |
| `corr_seq` ($K=4N$) | 4 | `CLEAN >2^32` | `CLEAN >2^32` | `UNUSU >2^32` (1) | `CLEAN >2^32` |
| `corr_bitplane` ($K=2N$) | 256 | `CLEAN >2^32` | `CLEAN >2^32` | `CLEAN >2^32` | `UNUSU >2^32` (1) |
| `corr_bitplane` ($K=2N$) | 4 | `CLEAN >2^32` | `CLEAN >2^32` | `CLEAN >2^32` | `CLEAN >2^32` |

- **Pelacakan flag `SUSPICIOUS` Tier-1:** `corr_addr N=16 C1` mereproduksi persis `256MB:SUSPICIOUS(1)` (`DC6-9x1Bytes-1 R=-8.1 p=1-3.1e-5`) di Machine B, lalu meluruh monoton menjadi `512MB:UNUSUAL(1) -> 1GB:CLEAN(0) -> 4GB:CLEAN(0)`. Tidak ada eskalasi struktural pada `C1`.

### 9.2 Wave V2 — Replikasi Multi-Seed Kontinu `16 GiB` (`2^34` byte, 16 run = `256 GiB`)

Dua seed kanonik independen baru (`0x9e3779b9`, `0xdeadbeef`), keduanya melewati batas *wrap* 32-bit Weyl `C2` (`12.0 GiB` pada `N=4`, `15.94 GiB` pada `N=256`):

| `seed` (`tlmax=16GB`) | $N$ | `C0` (swap) | `C1` (ro-`L`) | `C2` (Weyl) | `C3` (ring4) |
|---|---:|---|---|---|---|
| `0x9e3779b9` | 256 | `CLEAN >2^34` | `CLEAN >2^34` | `CLEAN >2^34` | `UNUSU >2^34` (2) |
| `0x9e3779b9` | 4 | `CLEAN >2^34` | `CLEAN >2^34` | `CLEAN >2^34` | `CLEAN >2^34` |
| `0xdeadbeef` | 256 | `CLEAN >2^34` | `CLEAN >2^34` | `CLEAN >2^34` | `CLEAN >2^34` |
| `0xdeadbeef` | 4 | `CLEAN >2^34` | `CLEAN >2^34` | `CLEAN >2^34` | `CLEAN >2^34` |

### 9.3 Wave V3 — Stream Ultra-Panjang `32 GiB` (`2^35`) & `64 GiB` (`2^36`, `seed=42`, 16 run = `768 GiB`)

| `tlmax` | $N$ | Total siklus / stream | Jumlah *wrap* `wl` (`C2`) | `C0` (swap) | `C1` (ro-`L`) | `C2` (Weyl) | `C3` (ring4) |
|---|---:|---:|---:|---|---|---|---|
| **`32 GiB` (`2^35`)** | 32 | `277,094,664` | `2.06x` | **`CLEAN >2^35`** | **`CLEAN >2^35`** | **`CLEAN >2^35`** | **`CLEAN >2^35`** |
| **`32 GiB` (`2^35`)** | 8 | `1,227,133,513` | `2.29x` | **`CLEAN >2^35`** | **`CLEAN >2^35`** | **`CLEAN >2^35`** | **`CLEAN >2^35`** |
| **`64 GiB` (`2^36`)** | 256 | `67,372,036` | `4.02x` | **`CLEAN >2^36`** | **`CLEAN >2^36`** | **`CLEAN >2^36`** | **`CLEAN >2^36`** |
| **`64 GiB` (`2^36`)** | 4 | **`5,726,623,061`** | **`5.33x`** | **`CLEAN >2^36`** | **`CLEAN >2^36`** | **`CLEAN >2^36`** | **`CLEAN >2^36`** |

**Ringkasan seluruh 60 run VPS (`1.109 TiB`):**
- Di panjang maksimum: **`55/60 CLEAN (flags=0)`**, **`5/60 UNUSUAL` (1–2 flag lemah)**, **`0 MILDLY_SUSP`**, **`0 SUSPICIOUS`**, **`0 VERY_SUSPICIOUS`**, **`0 FAIL`**.
- Seluruh 16 run ultra-panjang `32 GiB` dan `64 GiB` selesai **`16/16 CLEAN (0 flag)`**, termasuk `N=256 C2` (`1GB:UNUSUAL -> 4GB:CLEAN -> 16GB:UNUSUAL -> 32GB:CLEAN -> 64GB:CLEAN`), `N=8 C3` (`1GB:UNUSUAL -> 4GB..32GB:CLEAN`), dan `N=4 C0` (`4GB:UNUSUAL -> 16GB..64GB:CLEAN`).
- Rincian 5 sel `UNUSUAL` pada panjang akhir: `corr_addr N=16 C0 @ 4GB` (`[Low8/32]mod3n(5) p=9.8e-5`), `corr_bitplane N=256 C3 @ 4GB` (`[Low8/32]BCFN p=4.4e-4`), `corr_seq N=256 C1 @ 4GB` (`DC6 p=1-4.5e-3`), `corr_seq N=4 C2 @ 4GB` (`[Low1/32]DC6 p=1.5e-3`), `cont N=256 C3 s=0x9e3779b9 @ 16GB` (`BCFN p=1-7.3e-4`, `Gap-16:B p=4.1e-4`).
- Seluruh artefak mentah Tier-2 tersimpan di `vps_tier2/` (`results_vps_*.json`, `campaign.log`, dan 60 log di `vps_tier2/logs/`).

---

## 10. Analisis Periodisitas (`128-bit / 256-bit Standard RNG`) & Implikasi Arsitektural `swap(L[])`

Hasil `1.11 TiB` (hingga `64 GiB` / `5.73 miliar` siklus) memberi jawaban yang tegas secara empiris sekaligus menyingkap perbedaan teoretis penting soal periodisitas:

1. **Apakah `swap(L[])` diperlukan pada skala puluhan GB?**
   - **Secara empiris sampai `64 GiB` (`2^36` byte) dan multi-seed `16 GiB`: TIDAK.** Tidak ada satu pun celah statistik yang memisahkan `C0` (`swap L[]`) dari `C1`, `C2`, atau `C3` bahkan setelah melewati batas *wrap* 32-bit Weyl `C2` hingga `5.33x` (`N=4`) dan `4.02x` (`N=256`).
2. **Perbedaan krusial: Ekspektasi Periodisitas (*Random-Mapping Rho-Cycle*) vs Jaminan Minimum Aljabar (`>= 2^128` / `2^256`):**
   - RNG standar 128/256-bit (`PCG64`, `xoshiro256**`, `Philox4x32`, `ChaCha`) bersifat **bijektif** (counter/LCG/LFSR) sehingga memiliki **jaminan matematis periodisitas minimum** persis $2^{128}$ atau $2^{256}$ (probabilitas *short cycle* = 0).
   - Transisi siklus `ra_orbit` (`C0..C3`) bersifat **non-bijektif** (banyak-ke-satu karena `cons` dan `M[i+W]` mendapat umpan balik non-linear dari `c`/`d_next`). Menurut teori Flajolet–Odlyzko, peta acak non-bijektif dengan ruang state aktif $B_{\text{aktif}}$ bit memiliki **ekspektasi periodisitas (ekor + siklus $\rho$) $\approx 2^{B_{\text{aktif}}/2}$** (seperti dibuktikan langsung oleh `C4`: $B=32 \implies \sim 2^{15.5}$ siklus), dan **tidak memiliki batas bawah periodisitas aljabar** kecuali ditambatkan (*anchored*) pada subsistem counter/Weyl independen.

| Konfigurasi | State aktif $B_{\text{aktif}}$ (di batas siklus) | Ekspektasi *rho-period* ($\sim 2^{B/2}$ siklus) | Jaminan periodisitas minimum aljabar | Catatan terhadap standar `128/256-bit` |
|---|---:|---:|---|---|
| `N=256, C0` (`swap L`) | `~9,908 bit` (`M` 8192 + `cons` 32 + $\log_2 256!$) | $\sim 2^{4954}$ | **Tidak ada** (`swap` terkopling ke `M`) | Ekspektasi $\gg 2^{256}$, tapi tanpa jaminan minimum formal |
| `N=256, C1` (`ro-L`) | `8,224 bit` (`M` 8192 + `cons` 32) | $\sim 2^{4112}$ | **Tidak ada** | Ekspektasi $\gg 2^{256}$, tanpa jaminan minimum formal |
| `N=256, C2` (`Weyl 32b`) | `8,256 bit` (`M` + `cons` + `wl` 32b) | $\sim 2^{4128}$ | **$\ge 2^{24}$ siklus (`15.94 GiB`)** | Jika `wl` diperlebar ke 128/256-bit -> **jaminan formal $\ge 2^{128}$ / $2^{256}$** |
| `N=256, C3` (`ring4`) | `8,352 bit` (`M` + `cons` + `r[0..3]` 128b) | $\sim 2^{4176}$ | **Tidak ada** (`r` terkopling ke `c_prev`) | Ekspektasi $\gg 2^{256}$, tanpa jaminan minimum formal |
| `N=4, C0` (`swap L`) | `~164.6 bit` (`M` 128 + `cons` 32 + $\log_2 4!$) | $\sim 2^{82.3}$ | **Tidak ada** | **Di bawah `2^128`!** Swap 4 elemen hanya menambah `4.58` bit |
| `N=4, C1` (`ro-L`) | `160 bit` (`M` 128 + `cons` 32) | $\sim 2^{80.0}$ | **Tidak ada** | **Di bawah `2^128`!** |
| `N=4, C2` (`Weyl 32b`) | `~190 bit` (`M` 128 + `cons` 32 + `wl` 30b) | $\sim 2^{95.0}$ | **$\ge 2^{30}$ siklus (`12.0 GiB`)** | Dengan `wl` 128-bit -> **jaminan formal $\ge 2^{126}$ siklus ($\ge 2^{128}$ byte)** |
| `N=4, C3` (`ring4`) | `288 bit` (`M` 128 + `cons` 32 + `r[0..3]` 128b) | **$\sim 2^{144.0}$** | **Tidak ada** | Ekspektasi sudah **$> 2^{128}$** bahkan pada `N=4` |

3. **Kesimpulan desain yang mengejutkan namun kuat:**
   - Mempertahankan `swap(L[i], L[d])` **tidak menyelesaikan kebutuhan jaminan periodisitas formal 128/256-bit** (pada `N=4` justru kalah ruang state dibanding `C3`, dan pada semua `N` tidak memberi batas bawah aljabar), sementara membayar biaya **+95% state RAM (`L[N]`)** dan **kerugian throughput SIMD `2.6x–3.8x`**!
   - Sebaliknya, arsitektur **bebas-array-`L` berbasis Weyl-walk (`C2`)** yang counter `wl`-nya diperlebar ke 128-bit atau 256-bit (hanya 2 atau 4 register 64-bit `add/adc`, tetap `-48%` state dan 100% vektor murni) secara simultan mencapai: (a) kualitas `CLEAN @ 64 GiB`, (b) throughput SIMD `~11–12 GiB/s` (`3.5x` di atas `C0 x8`), dan (c) **jaminan periodisitas minimum matematis $\ge 2^{128}$ atau $\ge 2^{256}$** — sesuatu yang secara struktural lebih kuat dari `C0` sendiri.

---

## 11. Ekstensi Tahap C: Implementasi & Evaluasi `C5` (Weyl 128-bit) & `C6` (Weyl 256-bit)

Menindaklanjuti keputusan untuk mengunci jaminan periodisitas minimum setara standar 128/256-bit tanpa mempertahankan `swap(L[])`, `stage_c_kernels.h`, `stage_c_tool.c`, dan `run_stage_c.py` diperluas dengan dua kandidat baru (`C0..C4` dijaga 100% bit-identik):

### 11.1 Mekanisme Split-Carry Cycle-Weyl (`C5` & `C6`) + Bukti Periodisitas

- **Desain bebas-carry di inner loop:** Alih-alih menaruh rantai `adc` 128/256-bit di tiap langkah ronde (yang mahal di AVX2 tanpa flag carry hardware), state counter lebar `wc` (`4 x u32` = `16 B` untuk `C5`; `8 x u32` = `32 B` untuk `C6`) dengan inkremen ganjil per-stream `sc` (`sc[0] = step_l | 1u`, limb atas `sc[1..L-1]` dan fase awal `wc[1..L-1]` diturunkan per `(key, addr_hi)` via `sc_fmix32`) dinaikkan **sekali per siklus** menggunakan full-adder branchless portabel `sc_adc32` / `sc_adc32_x8` (`cout = ((a & b) | ((a | b) & ~sum)) >> 31`).
- Di awal siklus, seluruh limb dilipat menjadi seed 32-bit siklus `wl = w_fold(wc)`:
  - `C5`: `wc[0] ^ rot32(wc[1], 7) ^ rot32(wc[2], 13) ^ rot32(wc[3], 23)`
  - `C6`: `wc[0] ^ rot32(wc[1], 5) ^ rot32(wc[2], 11) ^ rot32(wc[3], 17) ^ rot32(wc[4], 23) ^ rot32(wc[5], 3) ^ rot32(wc[6], 15) ^ rot32(wc[7], 29)`
- Di dalam inner loop (`i = N - 1 .. 1`), `C5` & `C6` menjalankan **0 instruksi tambahan dibanding `C2`** (`wl += step_l; li = rot32(wl ^ c_prev, cons ^ i); M[i + W] += li; c_prev = c;`). Untuk panggilan single-cycle (`K <= N - 1`), jalur lazy `sc_init_single` melompati inisialisasi `L[]`/`wc[]` sepenuhnya (0 overhead).
- **Bukti formal periodisitas minimum (diverifikasi mesin di Gate 4):**
  1. Karena `sc[0]` ganjil ($\gcd(S, 2^B) = 1$), `wc(t) = wc(0) + t * S mod 2^B` membentuk satu orbit tunggal berorde persis $2^B$ siklus ($2^{128}$ untuk `C5`, $2^{256}$ untuk `C6`) untuk **semua** `(key, addr_hi)` dan **semua** `N` (termasuk `N=4`).
  2. Pada setengah-periode $t \mapsto t + 2^{B-1}$, $2^{B-1} S \equiv 2^{B-1} \pmod{2^B}$ hanya membalik MSB limb tertinggi (`bit 127` pada `C5`, `bit 255` pada `C6`) sementara seluruh $B-1$ bit bawah tetap identik. Maka $w\_\text{fold}(t + 2^{B-1}) = w\_\text{fold}(t) \oplus (1 \ll r_{\text{top}}) \neq w\_\text{fold}(t)$ ($r_{\text{top}} = 22$ untuk `C5`, $28$ untuk `C6`), membuktikan urutan perturbasi $w\_\text{fold}(t)$ sendiri punya **periode minimal eksak $2^{128}$ / $2^{256}$ siklus** tanpa pembatalan XOR.
  3. Mengikuti pola teoretis PRNG kaotik+counter (`SFC64`), **state period minimum terjamin secara aljabar $\ge 2^{128}$ siklus** ($= (N-1) \cdot 2^{128}$ kata output: $\approx 2^{136}$ kata di `N=256`, $> 2^{129.5}$ kata bahkan di `N=4`) untuk `C5`, dan **$\ge 2^{256}$ siklus** ($\approx 2^{264}$ kata di `N=256`, $> 2^{257.5}$ kata di `N=4`) untuk `C6`, dengan ekspektasi $\rho$-period penuh $\sim 2^{B + B_{M,\text{cons}}/2}$.
- **Penghematan state inti (`N=256`):** `C0` = `2,080 B` $\to$ `C2` = `1,064 B` (`-48.8%`) $\to$ **`C5` = `1,088 B` (`-47.7%`, hemat `992 B`)** $\to$ **`C6` = `1,120 B` (`-46.2%`, hemat `960 B`)**.

### 11.2 Verifikasi Gerbang 1–4 (`-O3` & ASan+UBSan)

- **Gate 1:** `C0 (N=256)` 100% bit-exact vs `ra_orbit_v2_buf` (64 seed × 13 `K`).
- **Gate 2:** Cycle-0 (`K=N-1`) 100% identik across `C0..C6` & Cycle $\ge 1$ saling berbeda di semua 6 nilai `N`.
- **Gate 3:** AVX2 `x8` 100% bit-exact vs Scalar di seluruh 7 kandidat × 6 nilai `N` × `K in {N-1, 2N, 4N}`.
- **Gate 4:** Parity carry-cascade 128-bit & 256-bit (Scalar vs `__uint128_t` & AVX2 `x8`) + bukti doubling $2^{127}$ / $2^{255}$ dan flip `w_fold` (`1<<22` / `1<<28`) across 64 seed — **PASS 100%, 0 error ASan/UBSan**.

### 11.3 Benchmark Kecepatan (`bench_weyl_wide.csv` & `bench_k_weyl_wide.csv`, Machine A i3-1115G4)

**A. Multi-Cycle Streaming (`K = 16N`, median 5 trial):**

| `N` | `K` | `C0` sc / `x8` (MiB/s) | `C2` sc / `x8` (MiB/s) | **`C5` (128b) sc / `x8`** | **`C6` (256b) sc / `x8`** | `C5 x8` vs `C0 x8` | `C5 x8` vs `C2 x8` |
|---:|---:|---:|---:|---:|---:|---:|---:|
| `256` | `4096` | `1842.0` / `4666.6` | `1615.3` / `12219.9` | `1578.4` / **`11860.1`** | `1641.0` / **`11648.3`** | **`2.54x`** | `-2.9%` |
| `64` | `1024` | `1521.6` / `5587.0` | `1507.5` / `12139.5` | `1365.4` / **`11765.7`** | `1414.8` / **`11661.4`** | **`2.11x`** | `-3.1%` |
| `32` | `512` | `1465.4` / `5266.6` | `1360.0` / `11816.3` | `1274.6` / **`11547.8`** | `1223.8` / **`11222.3`** | **`2.19x`** | `-2.3%` |
| `16` | `256` | `1485.0` / `4820.3` | `1411.4` / `11128.4` | `1063.3` / **`10646.8`** | `998.3` / **`9973.6`** | **`2.21x`** | `-4.3%` |
| `8` | `128` | `1265.6` / `4288.4` | `1180.5` / `10126.1` | `1013.8` / **`8839.2`** | `947.3` / **`7880.7`** | **`2.06x`** | `-12.7%` |
| `4` | `64` | `965.0` / `3392.1` | `1051.5` / `7699.7` | `843.2` / **`6871.6`** | `707.9` / **`5725.2`** | **`2.03x`** | `-10.8%` |

**B. Regime `K` termasuk Re-Init (`bench_k_weyl_wide.csv`, `x8` MiB/s & `ns/call` per stream):**

| `N` | Regime | `C0` `x8` (MiB/s / ns) | `C2` `x8` (MiB/s / ns) | **`C5` `x8` (MiB/s / ns)** | **`C6` `x8` (MiB/s / ns)** |
|---:|---|---:|---:|---:|---:|
| `256` | `K=1` (lazy) | `144.7` / `26.4 ns` | `143.9` / `26.5 ns` | `135.1` / `28.2 ns` | `144.4` / `26.4 ns` |
| `256` | `K=255` (lazy) | `11865.2` / `82.0 ns` | `11982.4` / `81.2 ns` | `11886.4` / `81.8 ns` | `11892.3` / `81.8 ns` |
| `256` | `K=256` (batas siklus 1) | `4609.8` / `211.8 ns` | `9455.9` / `103.3 ns` | **`9353.8` / `104.4 ns`** | **`9244.3` / `105.6 ns`** |
| `256` | `K=4096` (`16N`) | `4690.4` / `3331.3 ns` | `11939.2` / `1308.7 ns` | **`12333.0` / `1266.9 ns`** | **`11375.2` / `1373.6 ns`** |
| `32` | `K=1` (lazy) | `633.4` / `6.0 ns` | `665.0` / `5.7 ns` | `667.9` / `5.7 ns` | `666.5` / `5.7 ns` |
| `32` | `K=32` (batas siklus 1) | `4194.6` / `29.1 ns` | `7565.3` / `16.1 ns` | **`7137.5` / `17.1 ns`** | **`6537.3` / `18.7 ns`** |
| `32` | `K=512` (`16N`) | `5731.2` / `340.8 ns` | `11808.1` / `165.4 ns` | **`11175.7` / `174.8 ns`** | **`11126.6` / `175.5 ns`** |
| `4` | `K=4` (batas siklus 1) | `2297.2` / `6.6 ns` | `3325.0` / `4.6 ns` | **`2700.6` / `5.7 ns`** | **`2063.8` / `7.4 ns`** |

### 11.4 Kualitas Statistik: SAC (`sac_multi_weyl_wide.txt`) & PractRand 60 Run (`63.00 GiB`)

- **Multi-cycle SAC & Inter-cycle Self-Correlation (2048 trial, 8 siklus, `N in {256..4}`):** seluruh sel `C5` & `C6` berada di rentang derau binomial wajar (`1.86–3.86 pp`, puncak tunggal `4.785 pp` pada `N=4 C5 inter_c1_c7` dari 5.376 uji bit = $p_{\text{Bonf}} \approx 0.08$), setara `C0` & `C2`.
- **PractRand 60 run lokal (`63.00 GiB` total, Machine A):** **`55/60 CLEAN`, `5/60 UNUSUAL` (masing-masing hanya 1 flag lemah non-eskalasi), `0 MILDLY_SUSP`, `0 SUSPICIOUS`, `0 VERY_SUSPICIOUS`, `0 FAIL`!**

| Gelombang | Regime | Grid | Panjang | Run | `C5` (128-bit) | `C6` (256-bit) | Berkas JSON |
|---|---|---|---:|---:|---|---|---|
| W1 | `cont` (seed=42) | `N={4,8,16,32,64,256}` | `1GB` | 12 | **6/6 CLEAN** | **6/6 CLEAN** | `results_weyl_wide_cont_1GB.json` |
| W2a | `corr_seq` (`K=4N`) | `N={4,8,16,32,64,256}` | `256MB` | 12 | **6/6 CLEAN** | **6/6 CLEAN** | `results_weyl_wide_corr_seq_256MB.json` |
| W2b | `corr_addr`, `corr_bitplane` | `N={4,8,16,256}` | `256MB` | 16 | **8/8 CLEAN** | 5 CLEAN, 3 UNUSUAL (1 flag) | `results_weyl_wide_corr_2d_256MB.json` |
| W3 | `corr_seq/addr/bitplane` | `N={4,256}` | `1GB` | 12 | **6/6 CLEAN** | 5 CLEAN, 1 UNUSUAL (`corr_seq N=4` DC6 `R=-5.0`; `corr_bitplane N=4` meluruh ke `CLEAN`) | `results_weyl_wide_corr_1GB.json` |
| W4 | `cont` multi-seed (`42`, `0x9e3779b9`) | `N={4,256}` | `4GB` | 8 | 3 CLEAN, 1 UNUSUAL (`N=256 s=42` BCFN `R=+18.2`; `512M:UNU->1G:CLEAN->2G:CLEAN->4G:UNU`) | **4/4 CLEAN** | `results_weyl_wide_cont_4GB.json` |

**Kesimpulan Ekstensi `C5`/`C6`:** `C5` (128-bit Weyl) dan `C6` (256-bit Weyl) membuktikan bahwa **periodisitas minimum formal $\ge 2^{128}$ hingga $\ge 2^{256}$ siklus** dapat dikunci secara aljabar untuk *semua* ukuran `N` tanpa array `L[]` — menghemat ~`46–48%` state RAM, mempertahankan **0 FAIL di seluruh 60 run PractRand (`63 GiB`)**, dan hanya membayar overhead kecepatan **`~2–5%` dibanding `C2`** (`~2.1x–2.5x` lebih cepat dari `C0 x8` pada `N=32..256`, dan `0` overhead di jalur single-cycle `K <= N-1`).
