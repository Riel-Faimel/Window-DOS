// basic.h - thin exMZ syscall wrappers for cc.exe.
//
// Header-only: every included program gets these functions.  Include-once is
// automatic in cc, so no guards are needed.  Copy to B:\INCLUDE\BASIC.H.
//
// All pointer/size arguments are plain int; cc has no pointer types.
// Raw kernel return value is left in eax and returned; errors (CF) are not
// decoded here.

int sys_print(char *s) {
    asm("mov eax, 1");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_open(char *name) {
    asm("mov eax, 3");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_read_block(int h, char *buf, int n) {
    asm("mov eax, 4");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("mov edx, [ebp+16]");
    asm("int 0x2f");
    return;
}

int sys_read_plain(int h, char *buf, int n) {
    asm("mov eax, 16");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("mov edx, [ebp+16]");
    asm("int 0x2f");
    return;
}

int sys_close(int h) {
    asm("mov eax, 7");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_cluster_open(char *path) {
    asm("mov eax, 5");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_cluster_close(int h) {
    asm("mov eax, 8");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_cluster_read(int h, char *buf, int off, int count) {
    asm("mov eax, 6");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("mov edx, [ebp+16]");
    asm("mov esi, [ebp+20]");
    asm("int 0x2f");
    return;
}

int sys_cluster_write(int h, char *buf, int off, int count) {
    asm("mov eax, 9");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("mov edx, [ebp+16]");
    asm("mov esi, [ebp+20]");
    asm("int 0x2f");
    return;
}

int sys_cluster_list(int h, char *out, int bytes) {
    asm("mov eax, 10");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("mov edx, [ebp+16]");
    asm("int 0x2f");
    return;
}

int sys_create(char *path, int attr) {
    asm("mov eax, 11");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("int 0x2f");
    return;
}

int sys_delete(char *path) {
    asm("mov eax, 12");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_exec(char *path, int argc, char *argv) {
    asm("mov eax, 13");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("mov edx, [ebp+16]");
    asm("int 0x2f");
    return;
}

int sys_wait() {
    asm("mov eax, 14");
    asm("int 0x2f");
    return;
}

int sys_alloc(int bytes) {
    asm("mov eax, 17");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_free(char *ptr) {
    asm("mov eax, 18");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_screen_open(char *name) {
    asm("mov eax, 19");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_screen_info(int h) {
    asm("mov eax, 20");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_screen_flush(int h, char *pixels, int xy, int wh) {
    asm("mov eax, 21");
    asm("mov ebx, [ebp+8]");
    asm("mov ecx, [ebp+12]");
    asm("mov edx, [ebp+16]");
    asm("mov esi, [ebp+20]");
    asm("int 0x2f");
    return;
}

int sys_screen_close(int h) {
    asm("mov eax, 22");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

int sys_screen_wait(int h) {
    asm("mov eax, 23");
    asm("mov ebx, [ebp+8]");
    asm("int 0x2f");
    return;
}

void sys_exit() {
    asm("int 0x20");
    return;
}

// Generic escape hatch: syscall3(number, a0, a1).
int syscall3(int number, int a0, int a1) {
    asm("mov eax, [ebp+8]");
    asm("mov ebx, [ebp+12]");
    asm("mov ecx, [ebp+16]");
    asm("int 0x2f");
    return;
}
