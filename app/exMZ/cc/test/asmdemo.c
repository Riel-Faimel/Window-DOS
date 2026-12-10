int main() {
    asm("mov eax, 3\n add eax, 4 ; comment\n int 0x20");
    return 0;
}
