//! Rust side of the Rust-vs-C benchmark on the STM32H750B-DK.
//!
//! Flow: enable the DWT cycle counter -> prepare deterministic input data ->
//! for each kernel, run it RUNS times and record the cycles of every run ->
//! print min / median / max over RTT.

#![no_std]
#![no_main]

mod kernels;

use core::hint::black_box;
use cortex_m::peripheral::{DWT, SCB};
use cortex_m_rt::entry;
use panic_halt as _;
use rtt_target::{rprintln, rtt_init_print};

const RUNS: usize = 50;
const CRC_LEN: usize = 1024;
const SORT_LEN: usize = 256;
const MM: usize = kernels::N * kernels::N;

/// Tiny deterministic pseudo-random generator (same constants as the C side),
/// so both languages process exactly the same input data.
fn lcg(state: &mut u32) -> u32 {
    *state = state.wrapping_mul(1_664_525).wrapping_add(1_013_904_223);
    *state
}

/// Sort the samples (not timed) and print min / median / max plus a checksum
/// of the kernel's output. The checksum proves both languages computed the same thing.
fn summarize(name: &str, samples: &mut [u32; RUNS], check: u32) {
    for i in 1..RUNS {
        let key = samples[i];
        let mut j = i;
        while j > 0 && samples[j - 1] > key {
            samples[j] = samples[j - 1];
            j -= 1;
        }
        samples[j] = key;
    }
    rprintln!(
        "RESULT,{},{},{},{},{}",
        name,
        samples[0],
        samples[RUNS / 2],
        samples[RUNS - 1],
        check
    );
}

#[entry]
fn main() -> ! {
    rtt_init_print!();
    let mut cp = cortex_m::Peripherals::take().unwrap();

    // --- 1. Turn on the cycle counter (DWT->CYCCNT) -------------------------
    cp.DCB.enable_trace(); // DEMCR.TRCENA = 1: powers up the DWT block
    DWT::unlock(); // Cortex-M7 only: write the DWT lock-access key
    cp.DWT.enable_cycle_counter(); // DWT_CTRL.CYCCNTENA = 1

    // Optional: turn the instruction cache on (build with `--features icache`).
    // enable_icache() invalidates the cache first, then enables it. The data cache stays off:
    // our data lives in DTCM RAM, which is never cached, so it would change nothing.
    #[cfg(feature = "icache")]
    cp.SCB.enable_icache();

    // --- 2. Record the setup, so a wrong baseline is visible in the log -----
    // Caches are off after reset; we check instead of assuming.
    rprintln!(
        "CONFIG,lang=rust,icache={},dcache={}",
        SCB::icache_enabled() as u8,
        SCB::dcache_enabled() as u8
    );

    // --- 3. Deterministic input data (lives on the stack = DTCM RAM) --------
    // black_box(seed): the compiler must treat the seed as unknown, so it cannot
    // precompute all the data (and then the kernels) at compile time.
    let mut seed = black_box(0x1234_5678u32);

    let mut crc_buf = [0u8; CRC_LEN];
    for b in crc_buf.iter_mut() {
        *b = (lcg(&mut seed) >> 24) as u8;
    }

    let mut ma = [0f32; MM];
    let mut mb = [0f32; MM];
    let mut mc = [0f32; MM];
    for x in ma.iter_mut() {
        *x = (lcg(&mut seed) >> 16) as f32 / 65536.0; // exact in f32, in [0, 1)
    }
    for x in mb.iter_mut() {
        *x = (lcg(&mut seed) >> 16) as f32 / 65536.0;
    }

    let mut sort_src = [0u32; SORT_LEN];
    let mut sort_work = [0u32; SORT_LEN];
    for x in sort_src.iter_mut() {
        *x = lcg(&mut seed);
    }

    let mut samples = [0u32; RUNS];

    // --- 4. Overhead: two counter reads back to back -------------------------
    for s in samples.iter_mut() {
        let t0 = DWT::cycle_count();
        let t1 = DWT::cycle_count();
        *s = t1.wrapping_sub(t0);
    }
    summarize("overhead", &mut samples, 0);

    // --- 5. Kernel 1: CRC-32 over 1 KiB ---------------------------------------
    // One untimed warm-up run first, then RUNS timed runs.
    // black_box(...) before t0 makes the input opaque *outside* the timed window.
    black_box(kernels::crc32(black_box(&crc_buf)));
    let mut crc = 0u32;
    for s in samples.iter_mut() {
        let data = black_box(&crc_buf[..]);
        let t0 = DWT::cycle_count();
        let r = kernels::crc32(data);
        let t1 = DWT::cycle_count();
        crc = black_box(r); // using the result keeps the call alive
        *s = t1.wrapping_sub(t0);
    }
    summarize("crc32_1k", &mut samples, crc);

    // --- 6. Kernel 2: 16x16 f32 matrix multiply ------------------------------
    kernels::matmul(black_box(&ma), black_box(&mb), black_box(&mut mc));
    for s in samples.iter_mut() {
        let a = black_box(&ma);
        let b = black_box(&mb);
        let c = black_box(&mut mc);
        let t0 = DWT::cycle_count();
        kernels::matmul(a, b, c);
        let t1 = DWT::cycle_count();
        *s = t1.wrapping_sub(t0);
    }
    let mut mm_check = 0u32;
    for x in mc.iter() {
        mm_check = mm_check.wrapping_add(x.to_bits());
    }
    summarize("matmul_16x16_f32", &mut samples, mm_check);

    // --- 7. Kernel 3: insertion sort of 256 u32 -------------------------------
    // The array is re-copied from the unsorted source before every run (untimed),
    // otherwise runs 2..50 would sort an already-sorted array.
    sort_work.copy_from_slice(&sort_src);
    kernels::sort(black_box(&mut sort_work[..]));
    for s in samples.iter_mut() {
        sort_work.copy_from_slice(&sort_src);
        let w = black_box(&mut sort_work[..]);
        let t0 = DWT::cycle_count();
        kernels::sort(w);
        let t1 = DWT::cycle_count();
        *s = t1.wrapping_sub(t0);
    }
    let mut sort_check = 0u32;
    for (i, &v) in sort_work.iter().enumerate() {
        sort_check = sort_check.wrapping_add(v.wrapping_mul(i as u32 + 1));
    }
    summarize("sort_256_u32", &mut samples, sort_check);

    // --- 8. Done ---------------------------------------------------------------
    rprintln!("DONE");
    loop {
        cortex_m::asm::bkpt(); // halts the core; probe-rs notices and stops
    }
}
