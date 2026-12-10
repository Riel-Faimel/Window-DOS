int main() {
    int x;
    int *p;

    x = 1;
    p = &x;
    *p = 5;

    if (x == 5) return 1;
    return 0;
}
