#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

enum {
    SHA256_DIGEST_BYTES = 32,
    SHA256_HEX_CHARS = SHA256_DIGEST_BYTES * 2
};

static const char hex_digits[] = "0123456789abcdef";

static void digest_to_hex(const uint8_t digest[SHA256_DIGEST_BYTES],
                          char output[SHA256_HEX_CHARS + 1])
{
    size_t i;

    for (i = 0u; i < SHA256_DIGEST_BYTES; ++i) {
        output[i * 2u] = hex_digits[digest[i] >> 4u];
        output[(i * 2u) + 1u] = hex_digits[digest[i] & 0x0fu];
    }
    output[SHA256_HEX_CHARS] = '\0';
}

static bool expect_digest(const char *case_name,
                          const uint8_t actual[SHA256_DIGEST_BYTES],
                          const char *expected_hex)
{
    char actual_hex[SHA256_HEX_CHARS + 1];

    digest_to_hex(actual, actual_hex);
    if (strcmp(actual_hex, expected_hex) != 0) {
        (void)printf("# ORACLE_MISMATCH: %s expected=%s actual=%s\n",
                     case_name, expected_hex, actual_hex);
        return false;
    }
    return true;
}

static void fill_pattern(uint8_t *bytes, size_t size)
{
    size_t i;

    for (i = 0u; i < size; ++i) {
        bytes[i] = (uint8_t)(i % 251u);
    }
}

static bool case_identity(void)
{
    /* These are synthetic project-authored byte patterns, not game content.
     * The expected values were generated independently with Python hashlib:
     * byte[i] = i % 251 for each extent, then byte[2047] = 0xa5 for the
     * changed 2 KiB case. */
    static const char digest_4096[] =
        "d67c656e01756650d77717b0839985a056ec28ffe174601d690fc407a2ceffca";
    static const char digest_2048[] =
        "b2a8170614e23194ae2951423d601987f518ce2f11205d7b0b708080103b9f76";
    static const char digest_changed_2048[] =
        "22892b8e8578098e5d281a672f226103d555cae11eab3af2b9fa2f7c081c5d5d";
    uint8_t image_4096[4096];
    uint8_t image_2048[2048];
    uint8_t changed_image_2048[2048];
    twx_machine *machine = NULL;
    bool ok = true;

    fill_pattern(image_4096, sizeof(image_4096));
    fill_pattern(image_2048, sizeof(image_2048));
    memcpy(changed_image_2048, image_2048, sizeof(changed_image_2048));
    changed_image_2048[2047] = 0xa5u;

    if (twx_machine_create(TWX_PROFILE_NTSC_DIAGNOSTIC, &machine) != TWX_OK ||
        machine == NULL) {
        (void)printf("# ORACLE_MISMATCH: identity-create\n");
        return false;
    }

    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image_4096,
                                   sizeof(image_4096)) != TWX_OK ||
        !expect_digest("identity-load-4096", machine->cartridge_digest,
                       digest_4096)) {
        ok = false;
        goto done;
    }

    image_4096[0] ^= 0xffu;
    if (!expect_digest("identity-caller-buffer-change",
                       machine->cartridge_digest, digest_4096)) {
        ok = false;
        goto done;
    }
    image_4096[0] ^= 0xffu;

    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image_4096,
                                   sizeof(image_4096) - 1u) !=
            TWX_INVALID_IMAGE_SIZE ||
        !expect_digest("identity-refused-wrong-extent",
                       machine->cartridge_digest, digest_4096)) {
        ok = false;
        goto done;
    }
    if (twx_machine_load_cartridge(machine, (twx_cartridge_id)99, image_4096,
                                   sizeof(image_4096)) !=
            TWX_UNSUPPORTED_CARTRIDGE ||
        !expect_digest("identity-refused-unknown-board",
                       machine->cartridge_digest, digest_4096)) {
        ok = false;
        goto done;
    }
    if (twx_machine_reset(machine) != TWX_OK ||
        !expect_digest("identity-reset", machine->cartridge_digest,
                       digest_4096)) {
        ok = false;
        goto done;
    }

    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_2K, image_2048,
                                   sizeof(image_2048)) != TWX_OK ||
        !expect_digest("identity-load-2048", machine->cartridge_digest,
                       digest_2048)) {
        ok = false;
        goto done;
    }
    if (twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_2K,
                                   changed_image_2048,
                                   sizeof(changed_image_2048)) != TWX_OK ||
        !expect_digest("identity-same-board-replacement",
                       machine->cartridge_digest, digest_changed_2048)) {
        ok = false;
        goto done;
    }
    if (strcmp(digest_2048, digest_changed_2048) == 0) {
        (void)printf("# ORACLE_MISMATCH: replacement digests must differ\n");
        ok = false;
    }

done:
    twx_machine_destroy(machine);
    return ok;
}

static bool case_sha256(void)
{
    static const uint8_t abc[] = {'a', 'b', 'c'};
    static const char empty_digest[] =
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    static const char abc_digest[] =
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    static const char digest_55[] =
        "463eb28e72f82e0a96c0a4cc53690c571281131f672aa229e0d45ae59b598b59";
    static const char digest_56[] =
        "da2ae4d6b36748f2a318f23e7ab1dfdf45acdc9d049bd80e59de82a60895f562";
    static const char digest_64[] =
        "fdeab9acf3710362bd2658cdc9a29e8f9c757fcf9811603a8c447cd1d9151108";
    static const char digest_129[] =
        "5099c6a56203f9687f7d33f4bfdf576d31dc91f6b695ecea38b2770c87631135";
    struct sha256_vector {
        const char *name;
        const uint8_t *bytes;
        size_t size;
        const char *expected;
    };
    uint8_t sequence[129];
    uint8_t digest[SHA256_DIGEST_BYTES];
    struct sha256_vector vectors[6];
    size_t i;

    for (i = 0u; i < sizeof(sequence); ++i) {
        sequence[i] = (uint8_t)i;
    }
    vectors[0] = (struct sha256_vector){"empty", NULL, 0u, empty_digest};
    vectors[1] = (struct sha256_vector){"abc", abc, sizeof(abc), abc_digest};
    vectors[2] = (struct sha256_vector){"55-bytes", sequence, 55u, digest_55};
    vectors[3] = (struct sha256_vector){"56-bytes", sequence, 56u, digest_56};
    vectors[4] = (struct sha256_vector){"64-bytes", sequence, 64u, digest_64};
    vectors[5] = (struct sha256_vector){"129-bytes", sequence, 129u,
                                       digest_129};

    /* The expected values are standard SHA-256 answers / Python hashlib
     * outputs for the documented byte sequences, independent of twx_sha256. */
    for (i = 0u; i < sizeof(vectors) / sizeof(vectors[0]); ++i) {
        twx_sha256(vectors[i].bytes, vectors[i].size, digest);
        if (!expect_digest(vectors[i].name, digest, vectors[i].expected)) {
            return false;
        }
    }
    return true;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        (void)fprintf(stderr,
                      "usage: %s --case=identity|--case=sha256\n", argv[0]);
        return 2;
    }
    if (strcmp(argv[1], "--case=identity") == 0) {
        if (!case_identity()) {
            return 1;
        }
        (void)puts("SNAPSHOT_IDENTITY_PASS");
        return 0;
    }
    if (strcmp(argv[1], "--case=sha256") == 0) {
        if (!case_sha256()) {
            return 1;
        }
        (void)puts("SHA256_KNOWN_ANSWER_PASS");
        return 0;
    }
    (void)fprintf(stderr, "unknown case: %s\n", argv[1]);
    return 2;
}
