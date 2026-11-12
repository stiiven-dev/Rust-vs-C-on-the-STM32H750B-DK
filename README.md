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

> Will fill this in after first run (see [Run it](#run-it)). Paste the output of `report.py`
> into `results/` and copy the numbers here. Cycles are DWT cycle counts at 64 MHz, caches off.

| Kernel | Rust min / median | C min / median | Ratio (Rust / C) |
| --- | --- | --- | --- |
| CRC-32, 1 KiB | _tbd_ | _tbd_ | _tbd_ |
| matmul 16×16 f32 | _tbd_ | _tbd_ | _tbd_ |
| sort 256 u32 | _tbd_ | _tbd_ | _tbd_ |

A ratio of 1.00 means identical speed, above 1 means Rust is slower.
Differences under about 5% are usually code-alignment noise rather than a language effect.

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

- [ ] Size build (`-Os` vs `opt-level="s"`)
- [ ] Caches on in both (`SCB::enable_icache()` / `SCB_EnableICache()`), then re-run
- [ ] Idiomatic Rust vs the C-style loops used here
- [ ] Unchecked indexing in Rust (`get_unchecked`) to isolate the exact cost of bounds checks
- [ ] Code in ITCM RAM, or running from QSPI flash

## License

MIT, see [LICENSE](LICENSE). The vendored SEGGER RTT sources in `c/third_party/segger_rtt/` keep their own license.
