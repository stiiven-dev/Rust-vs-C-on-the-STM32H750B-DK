# Rust vs C on the STM32H750B-DK

A controlled, reproducible benchmark of **Rust** against **C** (`arm-none-eabi-gcc`) on a Cortex-M7,
the STM32H750B-DK. Three small kernels are written identically in both languages and timed with the
core's hardware cycle counter. The goal is a fair comparison, so every setting that could favour one
side is pinned and documented below.

| Kernel | What it stresses |
| --- | --- |
| **CRC-32** over 1 KiB (bitwise, no lookup table) | integer, shift and xor throughput |
| **16×16 `f32` matrix multiply** | the hardware FPU and nested loops |
| **Insertion sort** of 256 `u32` | branchy code with heavy indexing, where Rust's bounds checks can show up |

## Results

Cycles are DWT cycle counts. Each cell shows **Rust vs C** (min = median in every run, because the runs
are deterministic) and the ratio Rust / C: below 1.00 means Rust is faster. All checksums match, so both
languages computed identical results.

| Kernel | Speed (-O3), caches off | Size (-Os), caches off | Speed (-O3), I-cache on |
| --- | --- | --- | --- |
| CRC-32, 1 KiB | 49,263 vs 68,633 (0.72×) | 73,774 vs 248,886 (0.30×) | 24,622 vs 35,853 (0.69×) |
| matmul 16×16 f32 | 19,101 vs 32,674 (0.58×) | 108,452 vs 38,952 (2.78×) | 16,560 vs 13,967 (1.19×) |
| sort 256 u32 | 174,953 vs 75,267 (2.32×) | 88,676 vs 405,962 (0.22×) | 55,178 vs 66,931 (0.82×) |

Kernel code size in bytes (Rust vs C):

| Kernel | Speed (-O3), caches off | Size (-Os), caches off | Speed (-O3), I-cache on | Size (-Os), I-cache on |
| --- | --- | --- | --- | --- |
| CRC-32, 1 KiB | 49,263 vs 68,633 (0.72×) | 73,774 vs 248,886 (0.30×) | 24,622 vs 35,853 (0.69×) | 50,191 vs 75,792 (0.66×) |
| matmul 16×16 f32 | 19,101 vs 32,674 (0.58×) | 108,452 vs 38,952 (2.78×) | 16,560 vs 13,967 (1.19×) | 23,203 vs 31,668 (0.73×) |
| sort 256 u32 | 174,953 vs 75,267 (2.32×) | 88,676 vs 405,962 (0.22×) | 55,178 vs 66,931 (0.82×) | 83,396 vs 50,974 (1.64×) |

Toolchain: rustc _1.98.1 (48a229cea 2026-09-01)_, arm-none-eabi-gcc _arm-none-eabi-gcc (Fedora 15.2.0-4.fc44) 15.2.0_.

### Findings

- **No consistent winner overall.** With caches off, the faster language flips by kernel and by optimisation
  level, by up to 4.6× in either direction. With the instruction cache on, the ratios shrink to 0.66×–1.64×,
  and Rust is faster in four of the six cases.
- **CRC-32:** Rust is faster in all four configurations (0.30×–0.72×).
- **Caches off mostly measures flash fetch.** In the `-Os` matmul the Rust and C inner loops are nearly
  identical (8 vs 7 instructions), yet cost 3.3 vs 1.4 cycles per instruction with caches off. The Rust loop
  straddles a 32-byte flash boundary and the C loop does not. Enabling the I-cache confirmed it: Rust's matmul
  became 4.7× faster (108,452 → 23,203 cycles) while C's improved only 1.2×.
- **Matmul** has no bounds checks in either language; both use `vmla.f32`.
- **Sort, speed build:** Rust's apparent 2.3× slowdown with caches off disappears with the I-cache on (Rust
  becomes 1.2× faster), so there it was a flash-fetch effect.
- **Sort, size build:** with the I-cache on Rust is still 1.64× slower. The cause is code generation, not
  bounds checks: Rust's `k_sort` contains one bounds check, outside the inner loop (about 0.4% of the
  instructions). Its inner loop takes 8 instructions per shift against 6 for C, because LLVM keeps index
  arithmetic where GCC uses a pointer with post-decrement addressing (5.2 vs 3.2 cycles per shift,
  15,959 shifts).
- **Code size:** Rust's kernel code is 1.2×–3× larger than C's.
- Only the instruction cache was enabled. The data cache stays off because the data lives in DTCM RAM, which
  is never cached.

## Repository layout

```text
.
├── rust/         cargo project (cortex-m-rt, rtt-target, panic-halt)
├── c/            Makefile project: own startup code and linker script, SEGGER RTT vendored in third_party/
├── report.py     compares the two result logs and the two ELF files
└── results/      your run logs and the generated report
```

## What is held identical, and why

| Thing | Setting | Why |
| --- | --- | --- |
| CPU / FPU | Cortex-M7, hard-float (`thumbv7em-none-eabihf` / `-mcpu=cortex-m7 -mfpu=fpv5-d16 -mfloat-abi=hard`) | float code must use the same hardware |
| Clock | untouched, 64 MHz internal oscillator in both | no PLL, so no flash wait-state differences |
| Caches | off (reset state). Both programs print `icache=0,dcache=0` to prove it | cache behaviour would swamp everything else |
| Code | internal flash at `0x0800_0000` | same memory timing |
| Data | DTCM RAM at `0x2000_0000` | fast and never cached |
| Optimisation | `-O3` ↔ `opt-level=3`, `-Os` ↔ `opt-level="s"` | like for like |
| LTO | `-flto` ↔ `lto="fat"`, `codegen-units=1` | like for like |
| Floats | `-ffp-contract=off` | Rust never fuses multiply and add on its own |
| Panics | `panic="abort"`, Rust bounds checks left **on** | bounds checks are a real cost of Rust |
| Input data | same LCG random generator, same seed | both sides process identical bytes |
| Kernel inlining | `#[inline(never)]` ↔ `noipa` | stops the compiler specialising a kernel for the constant length it sees in `main` |

## Method

1. Enable the DWT cycle counter (`DEMCR.TRCENA`, DWT unlock, `CYCCNTENA`).
2. Print a `CONFIG` line recording the language and the cache state, so a wrong baseline is visible in the log.
3. Generate deterministic input data. The seed is hidden from the optimiser (`black_box` in Rust, an empty `asm volatile` barrier in C) so nothing is precomputed at compile time.
4. Measure the **counter overhead** (two back-to-back reads) so small kernels can be corrected for it.
5. For each kernel: one untimed warm-up, then **50 timed runs**. Print min, median and max cycles.
6. Print a **checksum of each kernel's output**. If the checksums differ between Rust and C the kernels are not doing the same work, and `report.py` flags the timings as untrustworthy.

Output travels over SEGGER RTT, so no UART setup or extra clock configuration is needed.

## Prerequisites

```bash
rustup target add thumbv7em-none-eabihf
cargo install probe-rs-tools
sudo apt install gcc-arm-none-eabi binutils-arm-none-eabi libnewlib-arm-none-eabi
```

Connect the board through its ST-LINK USB port.

## Run it

```bash
# 1. Rust (speed build): flashes, runs, streams RTT output, stops at the final breakpoint
cd rust
cargo run --release | tee ../results/rust.log

# 2. C (speed build)
cd ../c
make flash | tee ../results/c.log

# 3. Compare
cd ..
python3 report.py --rust-log results/rust.log --c-log results/c.log \
  --rust-elf rust/target/thumbv7em-none-eabihf/release/bench-rust \
  --c-elf c/build/speed/bench.elf | tee results/report.txt
```

For the size comparison use `cargo run --profile size` for Rust and `make OPT=size flash` for C.
The ELFs then live in `rust/target/thumbv7em-none-eabihf/size/bench-rust` and `c/build/size/bench.elf`.

### Instruction cache ON

With caches off, runtime is dominated by fetching instructions from flash, so where a loop happens to sit
in flash can change timings a lot. To test that, switch the instruction cache on in both builds:

```bash
cd rust
cargo run --release --features icache | tee ../results/rust_icache.log
cd ../c
make CACHE=1 flash | tee ../results/c_icache.log
cd ..
python3 report.py --rust-log results/rust_icache.log --c-log results/c_icache.log \
  --rust-elf rust/target/thumbv7em-none-eabihf/release/bench-rust \
  --c-elf c/build/speed-icache/bench.elf | tee results/report_icache.txt
```

The `CONFIG` line must now show `icache=1,dcache=0`, otherwise the run does not count. Only the instruction
cache is switched on: the data lives in DTCM RAM, which is never cached. For the size build add
`--profile size` (Rust) and `OPT=size` (C); the ELFs are then `rust/target/thumbv7em-none-eabihf/size/bench-rust`
and `c/build/size-icache/bench.elf`.

If `probe-rs` complains about the chip name, `STM32H750ZB` is the one that works. It is set in
`rust/.cargo/config.toml` and `c/Makefile`.

## Reading the results

- Use **min** for the best case and **median** for typical behaviour.
- For a big gap, read the machine code instead of guessing:
  `cargo objdump --release -- -d --no-show-raw-insn` (needs cargo-binutils) and
  `arm-none-eabi-objdump -d c/build/speed/bench.elf`.
  Look for `bounds` and `panic` branches in Rust, loop unrolling differences, and who uses `vfma`.
- Whole-ELF size includes start-up and RTT code that differ slightly, so trust the **kernel code size** table more.

## Limitations

- Three small kernels on one board say little about whole applications.
- Caches are off on purpose. Real firmware usually runs with them on, which can change the picture.
- The kernels are written in a C-like style so the work matches exactly. Idiomatic Rust (iterators, `zip`, `chunks`) may perform differently.
- Results depend on compiler versions. Record yours next to the numbers (`rustc -V`, `arm-none-eabi-gcc --version`).

## Roadmap

- [x] Size build (`-Os` vs `opt-level="s"`)
- [x] Caches on in both (`SCB::enable_icache()` / `SCB_EnableICache()`), then re-run
- [x] Size build with I-cache on, to verify the flash-boundary explanation
- [ ] Idiomatic Rust vs the C-style loops used here
- [ ] Unchecked indexing in Rust (`get_unchecked`) to isolate the exact cost of bounds checks
- [ ] Code in ITCM RAM, or running from QSPI flash

## License

MIT, see [LICENSE](LICENSE). The vendored SEGGER RTT sources in `c/third_party/segger_rtt/` keep their own license.
