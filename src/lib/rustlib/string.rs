#![no_std]

use core::ffi::{c_char, c_void};

#[unsafe(no_mangle)]
pub unsafe extern "C" fn strlen(s: *const c_char) -> usize {
    let mut n: usize = 0;
    loop {
        if unsafe { *s.add(n) } == 0 {
            return n;
        }
        n += 1;
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn strcmp(a: *const c_char, b: *const c_char) -> i32 {
    let mut i: usize = 0;
    loop {
        let x = unsafe { *a.add(i) } as u8;
        let y = unsafe { *b.add(i) } as u8;
        if x != y || x == 0 {
            return x as i32 - y as i32;
        }
        i += 1;
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn strncmp(a: *const c_char, b: *const c_char, n: usize) -> i32 {
    let mut i: usize = 0;
    while i < n {
        let x = unsafe { *a.add(i) } as u8;
        let y = unsafe { *b.add(i) } as u8;
        if x != y || x == 0 {
            return x as i32 - y as i32;
        }
        i += 1;
    }
    0
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn memcmp(a: *const c_void, b: *const c_void, n: usize) -> i32 {
    let a = a as *const u8;
    let b = b as *const u8;
    let mut i: usize = 0;
    while i < n {
        let x = unsafe { *a.add(i) };
        let y = unsafe { *b.add(i) };
        if x != y {
            return x as i32 - y as i32;
        }
        i += 1;
    }
    0
}
