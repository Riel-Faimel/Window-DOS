struct inner {
    int v;
};

struct outer {
    struct inner in;
    char c;
};

int total;

int fact(int n) {
    if (n <= 1) return 1;
    return n * fact(n - 1);
}

int main() {
    struct outer o;
    int i;

    total = 0;
    for (i = 1; i < 4; i = i + 1) total = total + fact(i);

    o.in.v = total;
    o.c = 'Z';

    if (o.in.v == 9) return 1;
    return 0;
}
