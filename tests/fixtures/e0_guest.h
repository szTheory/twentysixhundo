#ifndef TWX_E0_GUEST_H
#define TWX_E0_GUEST_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Project-authored E0 diagnostic. All bytes are generated locally; the
 * startup and hotspot behavior exercised here are project policy. */
enum { E0_IMAGE_SIZE = 8192, E0_BANK_SIZE = 1024 };

static inline int e0_build_guest(uint8_t *image, size_t extent)
{
    static const uint8_t program[] = {
        0xad,0x00,0xf0,0x85,0x80, 0xad,0x00,0xf4,0x85,0x81,
        0xad,0x00,0xf8,0x85,0x82, 0xad,0x00,0xfc,0x85,0x83,
        0xad,0xe7,0xff,0x85,0x84, 0xad,0x00,0xf0,0x85,0x85,
        0x8d,0xe9,0xff,
        0xad,0x00,0xf4,0x85,0x86, 0xad,0xf2,0xff,0x85,0x87,
        0xad,0x00,0xf8,0x85,0x88, 0xad,0xf8,0xff,0x85,0x89,
        0xad,0x00,0xf8,0x85,0x8a, 0xad,0x00,0xfc,0x85,0x8b,
        0xa9,0x5a,0x85,0x90
    };
    size_t bank;
    if (!image || extent != E0_IMAGE_SIZE) return 0;
    memset(image, 0xea, extent);
    for (bank = 0; bank < 8; ++bank) {
        size_t base = bank * E0_BANK_SIZE;
        image[base] = (uint8_t)(0xa0u + bank);
        image[base + 0x3e7] = (uint8_t)(0x40u + bank);
        image[base + 0x3f2] = (uint8_t)(0x50u + bank);
        image[base + 0x3f8] = (uint8_t)(0x60u + bank);
    }
    image[7 * E0_BANK_SIZE + 0x3e7] = 0xd7;
    image[7 * E0_BANK_SIZE + 0x3f2] = 0xd2;
    image[7 * E0_BANK_SIZE + 0x3f8] = 0xe8;
    memcpy(image + 7 * E0_BANK_SIZE + 0x20, program, sizeof program);
    image[7 * E0_BANK_SIZE + 0x3fc] = 0x20;
    image[7 * E0_BANK_SIZE + 0x3fd] = 0xfc;
    return 1;
}

#ifdef E0_RECIPE_SELF_CHECK
#include <stdio.h>

int main(int argc, char **argv)
{
    /* Literal independent inspection of the entire image, including filler. */
    static const uint8_t instructions[67] = {
        0xad,0x00,0xf0,0x85,0x80,0xad,0x00,0xf4,0x85,0x81,
        0xad,0x00,0xf8,0x85,0x82,0xad,0x00,0xfc,0x85,0x83,
        0xad,0xe7,0xff,0x85,0x84,0xad,0x00,0xf0,0x85,0x85,
        0x8d,0xe9,0xff,0xad,0x00,0xf4,0x85,0x86,0xad,0xf2,
        0xff,0x85,0x87,0xad,0x00,0xf8,0x85,0x88,0xad,0xf8,
        0xff,0x85,0x89,0xad,0x00,0xf8,0x85,0x8a,0xad,0x00,
        0xfc,0x85,0x8b,0xa9,0x5a,0x85,0x90
    };
    uint8_t a[E0_IMAGE_SIZE + 2], b[E0_IMAGE_SIZE + 2];
    size_t i;
    FILE *out;
    if (argc != 2) return 1;
    memset(a, 0x35, sizeof a);
    memset(b, 0xc7, sizeof b);
    if (e0_build_guest(NULL, E0_IMAGE_SIZE) ||
        e0_build_guest(a + 1, E0_IMAGE_SIZE - 1) ||
        e0_build_guest(a + 1, E0_IMAGE_SIZE + 1)) return 1;
    for (i = 0; i < sizeof a; ++i) if (a[i] != 0x35) return 1;
    if (!e0_build_guest(a + 1, E0_IMAGE_SIZE) ||
        !e0_build_guest(b + 1, E0_IMAGE_SIZE) ||
        a[0] != 0x35 || a[sizeof a - 1] != 0x35 ||
        b[0] != 0xc7 || b[sizeof b - 1] != 0xc7 ||
        memcmp(a + 1, b + 1, E0_IMAGE_SIZE)) return 1;
    for (i = 0; i < E0_IMAGE_SIZE; ++i) {
        size_t bank = i / E0_BANK_SIZE, offset = i % E0_BANK_SIZE;
        uint8_t expected = 0xea;
        if (offset == 0) expected = (uint8_t)(0xa0u + bank);
        if (offset == 0x3e7) expected = bank == 7 ? 0xd7 : (uint8_t)(0x40u + bank);
        if (offset == 0x3f2) expected = bank == 7 ? 0xd2 : (uint8_t)(0x50u + bank);
        if (offset == 0x3f8) expected = bank == 7 ? 0xe8 : (uint8_t)(0x60u + bank);
        if (bank == 7 && offset >= 0x20 && offset <= 0x62)
            expected = instructions[offset - 0x20];
        if (bank == 7 && offset == 0x3fc) expected = 0x20;
        if (bank == 7 && offset == 0x3fd) expected = 0xfc;
        if (a[i + 1] != expected) return 1;
    }
    out = fopen(argv[1], "wb");
    if (!out) return 1;
    if (fwrite(a + 1, 1, E0_IMAGE_SIZE, out) != E0_IMAGE_SIZE) {
        fclose(out);
        return 1;
    }
    if (fclose(out)) return 1;
    puts("E0_IMAGE_PASS bytes=8192 bank=7 vector=FC20");
    return 0;
}
#endif
#endif
