#include "scarica.h"
#include <stdio.h>
static int prog(uint64_t f, uint64_t t, void *u) { (void)u; printf("\r%.0f / %.0f MB   ", f / 1e6, t / 1e6); fflush(stdout); return 0; }
int main(int argc, char **argv) {
    char err[256];
    int r = scarica_file(argv[1], argv[2], prog, NULL, err, sizeof err);
    printf("\nesito %d %s\n", r, r < 0 ? err : "");
    return r;
}
