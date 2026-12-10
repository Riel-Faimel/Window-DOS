struct point {
    int x;
    char c;
};

int main() {
    struct point p;
    struct point *q;

    q = &p;
    q->x = 3;
    q->c = 'A';

    if (q->x == 3) {
        if (p.c == 'A') return 1;
    }
    return 0;
}
