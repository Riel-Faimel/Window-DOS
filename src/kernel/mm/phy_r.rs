#![no_std]

use core::ptr::null_mut;

#[repr(C)]
#[derive(Clone, Copy, PartialEq, Eq)]
pub struct U64 {
    pub high: u32,
    pub low: u32,
}

impl U64 {
    const fn add(self, other: U64) -> U64 {
        let low = self.low.wrapping_add(other.low);
        let carry = if low < self.low { 1u32 } else { 0u32 };
        U64 {
            high: self.high.wrapping_add(other.high).wrapping_add(carry),
            low,
        }
    }

    const fn lt(self, other: U64) -> bool {
        self.high < other.high || (self.high == other.high && self.low < other.low)
    }

    const fn le(self, other: U64) -> bool {
        self.high < other.high || (self.high == other.high && self.low <= other.low)
    }

    const fn gt(self, other: U64) -> bool {
        self.high > other.high || (self.high == other.high && self.low > other.low)
    }
}

#[repr(C)]
pub struct AddressPackage {
    pub address: U64,
    pub len: U64,
}

#[repr(C)]
pub struct MemList {
    pub mem: AddressPackage,
    pub next: *mut MemList,
    pub exist: u8,
    pub r1: u8,
    pub r2: u8,
    pub r3: u8,
}

const _: () = {
    assert!(core::mem::offset_of!(MemList, next) == 16);
    assert!(core::mem::offset_of!(MemList, exist) == 16 + core::mem::size_of::<usize>());
    assert!(core::mem::offset_of!(MemList, r3) == 19 + core::mem::size_of::<usize>());
};

const NET_2: [(usize, usize); 1] = [(0, 1)];
const NET_3: [(usize, usize); 3] = [(0, 1), (1, 2), (0, 1)];
const NET_4: [(usize, usize); 5] = [(0, 1), (2, 3), (0, 2), (1, 3), (1, 2)];

#[inline(always)]
unsafe fn at(slots: *mut *mut MemList, index: usize) -> *mut MemList {
    unsafe { *slots.add(index) }
}

#[inline(always)]
unsafe fn address(node: *mut MemList) -> U64 {
    unsafe { (*node).mem.address }
}

#[inline(always)]
unsafe fn length(node: *mut MemList) -> U64 {
    unsafe { (*node).mem.len }
}

#[inline(always)]
unsafe fn end(node: *mut MemList) -> U64 {
    unsafe { address(node).add(length(node)) }
}

#[inline(always)]
unsafe fn next_of(node: *mut MemList) -> *mut MemList {
    unsafe { (*node).next }
}

#[inline(always)]
unsafe fn set_address(node: *mut MemList, value: U64) {
    unsafe { (*node).mem.address = value };
}

#[inline(always)]
unsafe fn set_length(node: *mut MemList, value: U64) {
    unsafe { (*node).mem.len = value };
}

#[inline(always)]
unsafe fn set_next(node: *mut MemList, value: *mut MemList) {
    unsafe { (*node).next = value };
}

#[inline(always)]
unsafe fn gather(
    slots: *mut *mut MemList,
    cursor: *mut *mut MemList,
    len_max: usize,
    capacity: usize,
) -> usize {
    unsafe {
        let mut last = *cursor;
        let mut n = 0usize;
        while !last.is_null() && n < len_max && n < capacity {
            *slots.add(n) = last;
            n += 1;
            last = next_of(last);
        }
        *cursor = last;
        n
    }
}

unsafe fn cmp_swap(slot_a: *mut *mut MemList, slot_b: *mut *mut MemList) {
    unsafe {
        let a = *slot_a;
        let b = *slot_b;
        if address(a).gt(address(b)) {
            *slot_a = b;
            *slot_b = a;
        }
    }
}

unsafe fn append_or_merge(tail: &mut *mut MemList, chosen: *mut MemList, new_len: &mut usize) {
    unsafe {
        let t = *tail;
        if end(t) == address(chosen) {
            set_length(t, length(t).add(length(chosen)));
            set_next(t, next_of(chosen));
            *new_len -= 1;
        } else {
            set_next(t, chosen);
            *tail = chosen;
        }
    }
}

unsafe fn shift_left(sorted: *mut *mut MemList, pos: usize, sorted_len: usize) {
    unsafe {
        let mut t = pos;
        while t + 1 < sorted_len {
            *sorted.add(t) = at(sorted, t + 1);
            t += 1;
        }
    }
}

unsafe fn merge(
    mut llist: *mut MemList,
    mut llen: usize,
    mut rlist: *mut MemList,
    mut rlen: usize,
    out_len: *mut usize,
) -> *mut MemList {
    unsafe {
        if llist.is_null() {
            llen = 0;
        }
        if rlist.is_null() {
            rlen = 0;
        }

        let mut i = 0usize;
        let mut j = 0usize;
        let mut new_len = llen + rlen;
        let result: *mut MemList;

        if llen == 0 {
            result = rlist;
            if !rlist.is_null() {
                rlist = next_of(rlist);
                j = 1;
            }
        } else if rlen == 0 {
            result = llist;
            llist = next_of(llist);
            i = 1;
        } else if address(llist).le(address(rlist)) {
            result = llist;
            llist = next_of(llist);
            i = 1;
        } else {
            result = rlist;
            rlist = next_of(rlist);
            j = 1;
        }

        let mut tail = result;
        if !tail.is_null() {
            while i < llen && j < rlen {
                let chosen = if address(llist).le(address(rlist)) {
                    let picked = llist;
                    llist = next_of(llist);
                    i += 1;
                    picked
                } else {
                    let picked = rlist;
                    rlist = next_of(rlist);
                    j += 1;
                    picked
                };
                append_or_merge(&mut tail, chosen, &mut new_len);
            }
            while i < llen {
                let picked = llist;
                llist = next_of(llist);
                i += 1;
                append_or_merge(&mut tail, picked, &mut new_len);
            }
            while j < rlen {
                let picked = rlist;
                rlist = next_of(rlist);
                j += 1;
                append_or_merge(&mut tail, picked, &mut new_len);
            }
        }

        *out_len = new_len;
        result
    }
}

unsafe fn branch_sort(
    cursor: *mut *mut MemList,
    len_max: usize,
    out_len: *mut usize,
) -> *mut MemList {
    unsafe {
        if (*cursor).is_null() {
            *out_len = 0;
            return null_mut();
        }

        let mut storage: [*mut MemList; 4] = [null_mut(); 4];
        let nodes = storage.as_mut_ptr();
        let n = gather(nodes, cursor, len_max, 4);

        if n == 0 {
            *out_len = 0;
            return null_mut();
        }

        let net: &[(usize, usize)] = match n {
            2 => &NET_2,
            3 => &NET_3,
            4 => &NET_4,
            _ => &[],
        };
        for &(left, right) in net {
            cmp_swap(nodes.add(left), nodes.add(right));
        }

        let mut result_len = n;
        let mut tail_idx = 0usize;
        for k in 1..n {
            let tail = at(nodes, tail_idx);
            let cur = at(nodes, k);
            if end(tail) == address(cur) {
                set_length(tail, length(tail).add(length(cur)));
                set_next(tail, next_of(cur));
                result_len -= 1;
            } else {
                set_next(tail, cur);
                tail_idx = k;
            }
        }

        *out_len = result_len;
        at(nodes, 0)
    }
}

unsafe fn insert_sort(
    cursor: *mut *mut MemList,
    len_max: usize,
    out_len: *mut usize,
) -> *mut MemList {
    unsafe {
        if (*cursor).is_null() {
            *out_len = 0;
            return null_mut();
        }

        let mut node_storage: [*mut MemList; 16] = [null_mut(); 16];
        let nodes = node_storage.as_mut_ptr();
        let n = gather(nodes, cursor, len_max, 16);

        if n == 0 {
            *out_len = 0;
            return null_mut();
        }

        let mut sorted_storage: [*mut MemList; 16] = [null_mut(); 16];
        let sorted = sorted_storage.as_mut_ptr();
        let mut sorted_len = 0usize;

        for k in 0..n {
            let node = at(nodes, k);
            let mut pos = 0usize;
            while pos < sorted_len && address(at(sorted, pos)).lt(address(node)) {
                pos += 1;
            }

            if pos > 0 {
                let prev = at(sorted, pos - 1);
                if end(prev) == address(node) {
                    set_length(prev, length(prev).add(length(node)));
                    if pos < sorted_len {
                        let cur = at(sorted, pos);
                        if end(prev) == address(cur) {
                            set_length(prev, length(prev).add(length(cur)));
                            shift_left(sorted, pos, sorted_len);
                            sorted_len -= 1;
                        }
                    }
                    continue;
                }
            }

            if pos < sorted_len {
                let cur = at(sorted, pos);
                if end(node) == address(cur) {
                    set_address(cur, address(node));
                    set_length(cur, length(cur).add(length(node)));
                    if pos > 0 {
                        let prev = at(sorted, pos - 1);
                        if end(prev) == address(cur) {
                            set_length(prev, length(prev).add(length(cur)));
                            shift_left(sorted, pos, sorted_len);
                            sorted_len -= 1;
                        }
                    }
                    continue;
                }
            }

            let mut t = sorted_len;
            while t > pos {
                *sorted.add(t) = at(sorted, t - 1);
                t -= 1;
            }
            *sorted.add(pos) = node;
            sorted_len += 1;
        }

        for t in 0..sorted_len.saturating_sub(1) {
            set_next(at(sorted, t), at(sorted, t + 1));
        }

        *out_len = sorted_len;
        at(sorted, 0)
    }
}

unsafe fn merge_sort(
    cursor: *mut *mut MemList,
    len_max: usize,
    out_len: *mut usize,
) -> *mut MemList {
    unsafe {
        let left_len = len_max / 2;
        let right_len = len_max - left_len;

        let mut llen = 0usize;
        let mut rlen = 0usize;
        let llist = right_sort(cursor, left_len, &mut llen);
        let rlist = right_sort(cursor, right_len, &mut rlen);

        merge(llist, llen, rlist, rlen, out_len)
    }
}

unsafe fn right_sort(
    cursor: *mut *mut MemList,
    len_max: usize,
    out_len: *mut usize,
) -> *mut MemList {
    unsafe {
        if (*cursor).is_null() {
            *out_len = 0;
            return null_mut();
        }

        if len_max <= 4 {
            branch_sort(cursor, len_max, out_len)
        } else if len_max <= 16 {
            insert_sort(cursor, len_max, out_len)
        } else {
            merge_sort(cursor, len_max, out_len)
        }
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn phy_neaten(start: *mut *mut MemList) {
    unsafe {
        let mut cursor = *start;
        let mut left_len = 0usize;
        let mut left_root = branch_sort(&mut cursor, 4, &mut left_len);

        while !cursor.is_null() {
            let mut right_len = 0usize;
            let right_root = right_sort(&mut cursor, left_len, &mut right_len);
            left_root = merge(left_root, left_len, right_root, right_len, &mut left_len);
        }

        *start = left_root;
    }
}
