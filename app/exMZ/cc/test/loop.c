struct point {
    int x;
    char tag;
};

int g;

int add(int a, int b) {
    return a + b;
}

int main() {
    int i;
    struct point p;

    i = 0;
    g = 0;
    for (i = 0; i < 3; i = i + 1) {
        g = g + add(i, 2);
        p.x = g;
        p.tag = 'A';
    }

    if (g > 3) return g;
    else return 0;
}
