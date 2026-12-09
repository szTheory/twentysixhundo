#include "host.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    twx_host a, b;
    if (argc != 2 || !twx_host_open(&a, argv[1], TWX_CART_UNBANKED_2K)) return 1;
    if (!twx_host_open(&b, argv[1], TWX_CART_UNBANKED_2K)) { twx_host_close(&a); return 1; }
    bool good = a.machine != b.machine;
    for (unsigned i = 0; good && i < 32; ++i) {
        good = twx_host_advance(&a, 4096) && twx_host_advance(&b, 1024) && twx_host_advance(&b, 3072);
        uint8_t ra[128], rb[128];
        good = good && twx_machine_read_riot_ram(a.machine, 0, ra, 128) == TWX_OK &&
            twx_machine_read_riot_ram(b.machine, 0, rb, 128) == TWX_OK && !memcmp(ra, rb, 128) &&
            a.guest_cc == b.guest_cc && a.presentation.frames == b.presentation.frames &&
            !memcmp(a.presentation.pixels, b.presentation.pixels, sizeof(a.presentation.pixels));
    }
    uint64_t b_clock = b.guest_cc;
    twx_host_close(&a);
    good = good && twx_host_advance(&b, 4096) && b.guest_cc == b_clock + 4096 && b.presentation.frames;
    twx_host_close(&b);
    if (good) puts("HOST_CONTEXTS_PASS: interleaved independent sessions and surviving peer");
    return good ? 0 : 1;
}
