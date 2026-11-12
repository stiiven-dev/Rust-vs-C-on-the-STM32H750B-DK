//! The three benchmark kernels.
//!
//! They are written in a deliberately C-like style so the Rust and C versions
//! (c/src/kernels.c) do exactly the same work, in the same order.
//!
//! * `#[inline(never)]`   keeps each kernel a separate function, so the
//!                        compiler cannot melt it into the timing loop.
//! * `#[export_name]`     gives each one a fixed symbol name (k_crc32, ...),
//!                        so we can measure its size in the ELF with `nm`.

/// Matrix dimension for the float kernel (N x N).
pub const N: usize = 16;

/// Bitwise CRC-32 (no lookup table): pure integer / shift / xor work.
#[inline(never)]
#[export_name = "k_crc32"]
pub fn crc32(data: &[u8]) -> u32 {
    let mut crc: u32 = 0xFFFF_FFFF;
    for &byte in data {
        crc ^= byte as u32;
        for _ in 0..8 {
            let mask = (crc & 1).wrapping_neg();
            crc = (crc >> 1) ^ (0xEDB8_8320 & mask);
        }
    }
    !crc
}

/// c = a * b for N x N f32 matrices (row-major). Exercises the FPU and loops.
///
/// Note: Rust never fuses `a*b + c` into one FMA instruction on its own, so the
/// C build uses `-ffp-contract=off` to behave the same way.
#[inline(never)]
#[export_name = "k_matmul"]
pub fn matmul(a: &[f32; N * N], b: &[f32; N * N], c: &mut [f32; N * N]) {
    for i in 0..N {
        for j in 0..N {
            let mut acc = 0.0f32;
            for k in 0..N {
                acc += a[i * N + k] * b[k * N + j];
            }
            c[i * N + j] = acc;
        }
    }
}

/// In-place insertion sort: branchy code with lots of array indexing, which is
/// where Rust's bounds checks have a chance to show up.
#[inline(never)]
#[export_name = "k_sort"]
pub fn sort(a: &mut [u32]) {
    for i in 1..a.len() {
        let key = a[i];
        let mut j = i;
        while j > 0 && a[j - 1] > key {
            a[j] = a[j - 1];
            j -= 1;
        }
        a[j] = key;
    }
}
