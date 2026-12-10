int g = 7;
char *msg = "ok";

void bump(void) {
    g = g + 1;
    return;
}

int main() {
    int x = 2;

    bump();

    if (g == 8) {
        if (x == 2) {
            if (msg[0] == 'o') return 1;
        }
    }
    return 0;
}
