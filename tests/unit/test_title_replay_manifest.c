#if defined(__APPLE__)
/* macOS exposes mkdtemp only at the full Darwin C level. Defining this
 * alongside _POSIX_C_SOURCE keeps the POSIX declarations on other platforms
 * and matches the repository's host-test convention. */
#define _DARWIN_C_SOURCE 1
#endif
#define _POSIX_C_SOURCE 200809L

#include "twentysixhundo/twentysixhundo.h"
#include "internal/twx_internal.h"
#include "replay_manifest.h"
#include "../portable_stat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__unix__) || defined(__APPLE__)
#include <errno.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

/* Phase 41 TITLE-01 bounded manifest lane. The valid manifest is authored in
 * memory and admitted to its four contract fields: the input schedule, the
 * image SHA-256, the byte extent and the adapter shape. The refusal matrix
 * mutates that manifest and requires every malformed, path-bearing or
 * oversized form to fail closed with an untouched output struct. The
 * directory and image admission refusals are exercised against a temporary
 * directory with real symlinks; no private content is read. */

#define VALID_DIGEST \
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

#define REFUSAL_CASES 27u
#define IMAGE_BYTES 4096u

static const char *valid_manifest =
    "title=missile-command\n"
    "mapper=unbanked-4k\n"
    "image=missile.a26\n"
    "extent=4096\n"
    "sha256=" VALID_DIGEST "\n"
    "chunk=228\n"
    "call_cap=400\n"
    "input=1 reset\n"
    "input=120 up,fire\n";

/* The same manifest with every line ending CRLF, matching the bytes a CMake
 * text-mode write produces on Windows. It must be admitted with exactly the
 * fields of its LF twin. */
static const char *valid_manifest_crlf =
    "title=missile-command\r\n"
    "mapper=unbanked-4k\r\n"
    "image=missile.a26\r\n"
    "extent=4096\r\n"
    "sha256=" VALID_DIGEST "\r\n"
    "chunk=228\r\n"
    "call_cap=400\r\n"
    "input=1 reset\r\n"
    "input=120 up,fire\r\n";

static int fail(const char *message)
{
    (void)printf("TITLE_REPLAY_MANIFEST_FAIL: %s\n", message);
    return 1;
}

/* The admitted fields shared by the LF and CRLF manifests. */
static int verify_admitted_fields(const twx_title_manifest *manifest)
{
    const twx_input *first;
    const twx_input *second;

    if (strcmp(manifest->title, "missile-command") != 0 ||
        manifest->mapper != TWX_CART_UNBANKED_4K ||
        strcmp(manifest->image, "missile.a26") != 0 ||
        manifest->extent != 4096u || manifest->chunk != 228u ||
        manifest->call_cap != 400u || manifest->input_count != 2u) {
        return fail("an admitted field differs from the authored value");
    }
    /* The first eight digest bytes prove the hex pairs were decoded in order. */
    if (manifest->sha256[0] != 0x01u || manifest->sha256[1] != 0x23u ||
        manifest->sha256[2] != 0x45u || manifest->sha256[3] != 0x67u ||
        manifest->sha256[4] != 0x89u || manifest->sha256[5] != 0xabu ||
        manifest->sha256[6] != 0xcdu || manifest->sha256[7] != 0xefu) {
        return fail("the digest was not decoded from the authored hex");
    }
    if (manifest->inputs[0].call != 1u || manifest->inputs[1].call != 120u) {
        return fail("the input schedule call indices differ");
    }
    first = &manifest->inputs[0].input;
    if (!first->console_reset || first->joystick_up || first->joystick_down ||
        first->joystick_left || first->joystick_right || first->joystick_fire ||
        first->console_select) {
        return fail("the reset entry did not set exactly console_reset");
    }
    second = &manifest->inputs[1].input;
    if (!second->joystick_up || !second->joystick_fire ||
        second->joystick_down || second->joystick_left ||
        second->joystick_right || second->console_reset ||
        second->console_select) {
        return fail("the up,fire entry did not set exactly up and fire");
    }
    return 0;
}

static int run_valid(void)
{
    twx_title_manifest manifest;
    twx_status status;

    memset(&manifest, 0xa5, sizeof(manifest));
    status = twx_title_manifest_parse((const uint8_t *)valid_manifest,
                                      strlen(valid_manifest), &manifest);
    if (status != TWX_OK) {
        return fail("a valid manifest was refused");
    }
    if (verify_admitted_fields(&manifest) != 0) {
        return 1;
    }

    memset(&manifest, 0xa5, sizeof(manifest));
    status = twx_title_manifest_parse((const uint8_t *)valid_manifest_crlf,
                                      strlen(valid_manifest_crlf), &manifest);
    if (status != TWX_OK) {
        return fail("a CRLF manifest was refused");
    }
    if (verify_admitted_fields(&manifest) != 0) {
        return 1;
    }

    (void)puts("TITLE_REPLAY_MANIFEST_PASS: fields=7 inputs=2");
    (void)puts("TITLE_REPLAY_MANIFEST_CRLF_PASS");
    return 0;
}

static size_t build_manifest(char *out, size_t capacity, const char *title,
                             const char *mapper, const char *image,
                             const char *extent, const char *digest,
                             const char *chunk, const char *call_cap,
                             const char *inputs)
{
    int written = snprintf(out, capacity,
                           "title=%s\nmapper=%s\nimage=%s\nextent=%s\n"
                           "sha256=%s\nchunk=%s\ncall_cap=%s\n%s",
                           title, mapper, image, extent, digest, chunk,
                           call_cap, inputs);

    if (written < 0 || (size_t)written >= capacity) {
        return 0u;
    }
    return (size_t)written;
}

/* Require a refusal with an untouched output struct. */
static int expect_refusal(const char *name, const uint8_t *bytes, size_t size)
{
    twx_title_manifest before;
    twx_title_manifest after;
    twx_status status;

    memset(&before, 0x5a, sizeof(before));
    memset(&after, 0x5a, sizeof(after));
    status = twx_title_manifest_parse(bytes, size, &after);
    if (status == TWX_OK) {
        (void)printf("TITLE_REPLAY_MANIFEST_FAIL: case %s was admitted\n",
                     name);
        return 1;
    }
    if (memcmp(&before, &after, sizeof(before)) != 0) {
        (void)printf("TITLE_REPLAY_MANIFEST_FAIL: case %s wrote to its "
                     "output\n",
                     name);
        return 1;
    }
    return 0;
}

static int run_refusal_matrix(void)
{
    char text[8192];
    char digest[65];
    char many[4096];
    uint8_t oversized[8193];
    size_t length;
    size_t cases = 0u;
    size_t used;
    unsigned entry;

    /* 1: empty input */
    if (expect_refusal("empty", (const uint8_t *)"", 0u)) {
        return 1;
    }
    cases++;

    /* 2: a manifest over the 8,192-byte extent */
    memset(oversized, 'a', sizeof(oversized));
    oversized[sizeof(oversized) - 1u] = '\n';
    if (expect_refusal("oversized", oversized, sizeof(oversized))) {
        return 1;
    }
    cases++;

    /* 3: no final newline */
    length = strlen(valid_manifest);
    if (expect_refusal("no-final-newline", (const uint8_t *)valid_manifest,
                       length - 1u)) {
        return 1;
    }
    cases++;

    /* 4: an embedded NUL byte */
    memcpy(text, valid_manifest, length);
    text[length / 2u] = '\0';
    if (expect_refusal("embedded-nul", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 5: ';' in a value */
    length = build_manifest(text, sizeof(text), "bad;name", "unbanked-4k",
                            "missile.a26", "4096", VALID_DIGEST, "228", "400",
                            "");
    if (length == 0u ||
        expect_refusal("delimiter", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 6: a missing scalar field */
    {
        static const char *missing =
            "title=missile-command\n"
            "image=missile.a26\n"
            "extent=4096\n"
            "sha256=" VALID_DIGEST "\n"
            "chunk=228\n"
            "call_cap=400\n";

        if (expect_refusal("missing-scalar", (const uint8_t *)missing,
                           strlen(missing))) {
            return 1;
        }
        cases++;
    }

    /* 7: a duplicate scalar field */
    {
        static const char *duplicate =
            "title=missile-command\n"
            "title=missile-command\n"
            "mapper=unbanked-4k\n"
            "image=missile.a26\n"
            "extent=4096\n"
            "sha256=" VALID_DIGEST "\n"
            "chunk=228\n"
            "call_cap=400\n";

        if (expect_refusal("duplicate-scalar", (const uint8_t *)duplicate,
                           strlen(duplicate))) {
            return 1;
        }
        cases++;
    }

    /* 8: two scalar fields in the wrong order */
    {
        static const char *reordered =
            "title=missile-command\n"
            "image=missile.a26\n"
            "mapper=unbanked-4k\n"
            "extent=4096\n"
            "sha256=" VALID_DIGEST "\n"
            "chunk=228\n"
            "call_cap=400\n";

        if (expect_refusal("wrong-order", (const uint8_t *)reordered,
                           strlen(reordered))) {
            return 1;
        }
        cases++;
    }

    /* 9-11: path-bearing image names */
    {
        static const char *names[] = {"../x.a26", "/abs.a26", "a/b.a26"};
        static const char *labels[] = {"image-parent", "image-absolute",
                                       "image-separator"};
        size_t index;

        for (index = 0u; index < 3u; index++) {
            length = build_manifest(text, sizeof(text), "missile-command",
                                    "unbanked-4k", names[index], "4096",
                                    VALID_DIGEST, "228", "400", "");
            if (length == 0u ||
                expect_refusal(labels[index], (const uint8_t *)text, length)) {
                return 1;
            }
            cases++;
        }
    }

    /* 12: a 63-character digest */
    memcpy(digest, VALID_DIGEST, 63u);
    digest[63] = '\0';
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096", digest, "228",
                            "400", "");
    if (length == 0u ||
        expect_refusal("digest-short", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 13: an uppercase digest */
    {
        static const char *upper =
            "0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF";

        length = build_manifest(text, sizeof(text), "missile-command",
                                "unbanked-4k", "missile.a26", "4096", upper,
                                "228", "400", "");
        if (length == 0u ||
            expect_refusal("digest-uppercase", (const uint8_t *)text,
                           length)) {
            return 1;
        }
        cases++;
    }

    /* 14: a non-hex digest */
    memcpy(digest, VALID_DIGEST, 64u);
    digest[0] = 'g';
    digest[64] = '\0';
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096", digest, "228",
                            "400", "");
    if (length == 0u ||
        expect_refusal("digest-nonhex", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 15: an extent outside the allowlist */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4095",
                            VALID_DIGEST, "228", "400", "");
    if (length == 0u ||
        expect_refusal("extent-unlisted", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 16: an extent that disagrees with the mapper */
    length = build_manifest(text, sizeof(text), "missile-command", "f8-8k",
                            "missile.a26", "4096", VALID_DIGEST, "228", "400",
                            "");
    if (length == 0u ||
        expect_refusal("extent-mapper", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 17: a non-adapter chunk */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "4096", "400", "");
    if (length == 0u || expect_refusal("chunk", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 18: a zero call cap */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "0", "");
    if (length == 0u ||
        expect_refusal("call-cap-zero", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 19: a call cap past the finite maximum */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "100001", "");
    if (length == 0u ||
        expect_refusal("call-cap-large", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 20: an input call at the call cap */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "400", "input=400 up\n");
    if (length == 0u ||
        expect_refusal("input-at-cap", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 21: two input lines out of order */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "400",
                            "input=120 up\ninput=60 down\n");
    if (length == 0u ||
        expect_refusal("input-order", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 22: a duplicate input call */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "400",
                            "input=120 up\ninput=120 down\n");
    if (length == 0u ||
        expect_refusal("input-duplicate", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 23: an unknown button token */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "400", "input=10 hyper\n");
    if (length == 0u ||
        expect_refusal("input-button", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 24: a 65th input entry */
    used = (size_t)snprintf(many, sizeof(many),
                            "title=many\nmapper=unbanked-4k\n"
                            "image=missile.a26\nextent=4096\nsha256=%s\n"
                            "chunk=228\ncall_cap=400\n",
                            VALID_DIGEST);
    for (entry = 1u; entry <= 65u && used < sizeof(many); entry++) {
        const int written = snprintf(many + used, sizeof(many) - used,
                                     "input=%u up\n", entry);

        if (written < 0) {
            used = sizeof(many);
            break;
        }
        used += (size_t)written;
    }
    if (used >= sizeof(many) ||
        expect_refusal("input-overflow", (const uint8_t *)many, used)) {
        return 1;
    }
    cases++;

    /* 25: an input call at index 0 (call indices are 1-based) */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "400", "input=0 up\n");
    if (length == 0u ||
        expect_refusal("input-zero", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 26: a lone carriage return at end of buffer (the final LF replaced by a
     * bare CR) is refused, not treated as a line ending. */
    length = strlen(valid_manifest);
    memcpy(text, valid_manifest, length);
    text[length - 1u] = '\r';
    if (expect_refusal("lone-cr-eof", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    /* 27: a carriage return inside a value immediately followed by a normal
     * byte is refused; only a CR directly before LF is admitted. */
    length = build_manifest(text, sizeof(text), "missile-command",
                            "unbanked\r-4k", "missile.a26", "4096",
                            VALID_DIGEST, "228", "400", "");
    if (length == 0u ||
        expect_refusal("cr-before-non-lf", (const uint8_t *)text, length)) {
        return 1;
    }
    cases++;

    if (cases != REFUSAL_CASES) {
        (void)printf("TITLE_REPLAY_MANIFEST_FAIL: matrix ran %zu cases, "
                     "expected %u\n",
                     cases, REFUSAL_CASES);
        return 1;
    }
    return 0;
}

/* The admission refusals exercise POSIX filesystem semantics (mkdtemp,
 * symlink, mkdir, unlink); the pure parse/refusal matrix above stays
 * platform-independent. On a non-POSIX host this section is skipped so the
 * lane still compiles and runs its 27-case matrix. */
#if defined(__unix__) || defined(__APPLE__)
static bool write_file(const char *path, const uint8_t *bytes, size_t size)
{
    FILE *file = fopen(path, "wb");
    size_t written;

    if (file == NULL) {
        return false;
    }
    written = fwrite(bytes, 1u, size, file);
    if (fclose(file) != 0) {
        return false;
    }
    return written == size;
}

static bool join_path(char *out, size_t capacity, const char *directory,
                      const char *name)
{
    const int written = snprintf(out, capacity, "%s/%s", directory, name);

    return written >= 0 && (size_t)written < capacity;
}

static size_t admission_manifest(char *out, size_t capacity,
                                 const char *image_name, uint64_t extent,
                                 const char *digest_hex)
{
    const int written = snprintf(
        out, capacity,
        "title=admission\nmapper=unbanked-4k\nimage=%s\nextent=%llu\n"
        "sha256=%s\nchunk=228\ncall_cap=400\n",
        image_name, (unsigned long long)extent, digest_hex);

    if (written < 0 || (size_t)written >= capacity) {
        return 0u;
    }
    return (size_t)written;
}

/* Parse an admission manifest and admit the named image. */
static twx_status admit_named(const char *directory, const char *image_name,
                              uint64_t extent, const char *digest_hex,
                              uint8_t **bytes, size_t *size)
{
    char text[512];
    twx_title_manifest manifest;
    const size_t length =
        admission_manifest(text, sizeof(text), image_name, extent, digest_hex);

    if (length == 0u ||
        twx_title_manifest_parse((const uint8_t *)text, length, &manifest) !=
            TWX_OK) {
        return TWX_INVALID_ARGUMENT;
    }
    return twx_title_admit_image(directory, &manifest, bytes, size);
}

static int expect_admission_refusal(const char *name, twx_status status,
                                    const uint8_t *bytes, size_t size)
{
    if (status == TWX_OK) {
        (void)printf("TITLE_REPLAY_MANIFEST_FAIL: admission case %s was "
                     "admitted\n",
                     name);
        return 1;
    }
    if (bytes != NULL || size != 0u) {
        (void)printf("TITLE_REPLAY_MANIFEST_FAIL: admission case %s wrote to "
                     "its outputs\n",
                     name);
        return 1;
    }
    return 0;
}

static void remove_quietly(const char *path)
{
    (void)unlink(path);
}

static int run_admission_refusals(void)
{
    char directory[] = "/tmp/twx-title-manifest-XXXXXX";
    char digest_hex[65];
    char path[512];
    char link_path[512];
    char link_dir[512];
    uint8_t image[IMAGE_BYTES];
    uint8_t other[IMAGE_BYTES];
    uint8_t longer[IMAGE_BYTES + 1u];
    uint8_t digest[32];
    twx_title_manifest manifest;
    struct stat info;
    twx_status status;
    uint8_t *bytes;
    size_t size;
    char *dir;
    bool symlinks_skipped = false;
    size_t i;
    int result = 1;
    static const char hex[] = "0123456789abcdef";

    dir = mkdtemp(directory);
    if (dir == NULL) {
        return fail("mkdtemp failed");
    }
    for (i = 0u; i < IMAGE_BYTES; i++) {
        image[i] = (uint8_t)(i * 31u + 7u);
        other[i] = (uint8_t)(i * 17u + 3u);
    }
    (void)memcpy(longer, image, IMAGE_BYTES);
    longer[IMAGE_BYTES] = 0x5au;
    twx_sha256(image, IMAGE_BYTES, digest);
    for (i = 0u; i < 32u; i++) {
        digest_hex[2u * i] = hex[digest[i] >> 4];
        digest_hex[2u * i + 1u] = hex[digest[i] & 0x0fu];
    }
    digest_hex[64] = '\0';

    /* The positive control: the exact image, extent and digest are admitted. */
    if (!join_path(path, sizeof(path), dir, "good.a26") ||
        !write_file(path, image, IMAGE_BYTES)) {
        (void)fail("could not author the admitted image");
        goto cleanup;
    }
    {
        char text[512];
        const size_t length = admission_manifest(text, sizeof(text),
                                                 "good.a26", IMAGE_BYTES,
                                                 digest_hex);

        bytes = NULL;
        size = 0u;
        if (length == 0u ||
            twx_title_manifest_parse((const uint8_t *)text, length,
                                     &manifest) != TWX_OK) {
            (void)fail("the admission manifest did not parse");
            goto cleanup;
        }
        if (twx_title_admit_image(dir, &manifest, &bytes, &size) != TWX_OK ||
            size != IMAGE_BYTES || bytes == NULL ||
            memcmp(bytes, image, IMAGE_BYTES) != 0) {
            (void)fail("the positive admission control was refused");
            twx_title_release_image(bytes);
            goto cleanup;
        }
        twx_title_release_image(bytes);
    }

    /* The helper's POSIX branch reports the real regular file and the real
     * directory with the same predicates admission uses. */
    if (!join_path(path, sizeof(path), dir, "good.a26") ||
        twx_stat_nofollow(path, &info) != 0 ||
        !twx_stat_is_regular_file(&info) || twx_stat_is_directory(&info)) {
        (void)fail("the helper refused the admitted image");
        goto cleanup;
    }
    if (twx_stat_nofollow(dir, &info) != 0 || !twx_stat_is_directory(&info) ||
        twx_stat_is_regular_file(&info)) {
        (void)fail("the helper refused the fixture directory");
        goto cleanup;
    }

    /* A null and an empty directory are refused. The call is sequenced before
     * the output check: passing `bytes`/`size` as arguments to the same call
     * would leave their evaluation order unspecified and the "untouched
     * outputs" assertion compiler-dependent. */
    bytes = NULL;
    size = 0u;
    status = twx_title_admit_image(NULL, &manifest, &bytes, &size);
    if (expect_admission_refusal("null-directory", status, bytes, size)) {
        goto cleanup;
    }
    bytes = NULL;
    size = 0u;
    status = twx_title_admit_image("", &manifest, &bytes, &size);
    if (expect_admission_refusal("empty-directory", status, bytes, size)) {
        goto cleanup;
    }

    /* A missing directory is refused. */
    bytes = NULL;
    size = 0u;
    status = twx_title_admit_image("/tmp/twx-title-missing-41-04", &manifest,
                                   &bytes, &size);
    if (expect_admission_refusal("missing-directory", status, bytes, size)) {
        goto cleanup;
    }

    /* A symlinked fixture directory is refused. */
    if (!join_path(link_dir, sizeof(link_dir), dir, "link-dir")) {
        (void)fail("could not build the symlink path");
        goto cleanup;
    }
    remove_quietly(link_dir);
    if (symlink(dir, link_dir) != 0) {
        if (errno == ENOSYS) {
            symlinks_skipped = true;
        } else {
            (void)fail("could not create the directory symlink");
            goto cleanup;
        }
    } else {
        bytes = NULL;
        size = 0u;
        status = admit_named(link_dir, "good.a26", IMAGE_BYTES, digest_hex,
                             &bytes, &size);
        if (expect_admission_refusal("symlink-directory", status, bytes,
                                     size)) {
            goto cleanup;
        }
    }

    /* A symlinked image is refused. */
    if (!join_path(path, sizeof(path), dir, "good.a26") ||
        !join_path(link_path, sizeof(link_path), dir, "link.a26")) {
        (void)fail("could not build the image symlink path");
        goto cleanup;
    }
    remove_quietly(link_path);
    if (symlink(path, link_path) != 0) {
        if (errno == ENOSYS) {
            symlinks_skipped = true;
        } else {
            (void)fail("could not create the image symlink");
            goto cleanup;
        }
    } else {
        bytes = NULL;
        size = 0u;
        status = admit_named(dir, "link.a26", IMAGE_BYTES, digest_hex, &bytes,
                             &size);
        if (expect_admission_refusal("symlink-image", status, bytes, size)) {
            goto cleanup;
        }
        /* The POSIX helper branch still sees the link and refuses it as a
         * regular file, which is the rule admission relies on. */
        if (twx_stat_nofollow(link_path, &info) != 0 ||
            twx_stat_is_regular_file(&info)) {
            (void)fail("the helper admitted a symlinked image");
            goto cleanup;
        }
    }
    (void)puts("TITLE_REPLAY_MANIFEST_STAT_POSIX_PASS");

    /* A non-regular image is refused. */
    if (!join_path(path, sizeof(path), dir, "notfile.a26")) {
        (void)fail("could not build the non-regular path");
        goto cleanup;
    }
    remove_quietly(path);
    if (mkdir(path, 0700u) != 0) {
        (void)fail("could not create the non-regular entry");
        goto cleanup;
    }
    bytes = NULL;
    size = 0u;
    status = admit_named(dir, "notfile.a26", IMAGE_BYTES, digest_hex, &bytes,
                         &size);
    if (expect_admission_refusal("non-regular", status, bytes, size)) {
        goto cleanup;
    }

    /* A short file is refused. */
    if (!join_path(path, sizeof(path), dir, "short.a26") ||
        !write_file(path, image, IMAGE_BYTES - 1u)) {
        (void)fail("could not author the short image");
        goto cleanup;
    }
    bytes = NULL;
    size = 0u;
    status = admit_named(dir, "short.a26", IMAGE_BYTES, digest_hex, &bytes,
                         &size);
    if (expect_admission_refusal("short-image", status, bytes, size)) {
        goto cleanup;
    }

    /* A long file is refused. */
    if (!join_path(path, sizeof(path), dir, "long.a26") ||
        !write_file(path, longer, sizeof(longer))) {
        (void)fail("could not author the long image");
        goto cleanup;
    }
    bytes = NULL;
    size = 0u;
    status = admit_named(dir, "long.a26", IMAGE_BYTES, digest_hex, &bytes,
                         &size);
    if (expect_admission_refusal("long-image", status, bytes, size)) {
        goto cleanup;
    }

    /* A digest mismatch is refused. */
    if (!join_path(path, sizeof(path), dir, "other.a26") ||
        !write_file(path, other, IMAGE_BYTES)) {
        (void)fail("could not author the mismatched image");
        goto cleanup;
    }
    bytes = NULL;
    size = 0u;
    status = admit_named(dir, "other.a26", IMAGE_BYTES, digest_hex, &bytes,
                         &size);
    if (expect_admission_refusal("digest-mismatch", status, bytes, size)) {
        goto cleanup;
    }

    if (symlinks_skipped) {
        (void)puts("TITLE_REPLAY_MANIFEST_SYMLINK_SKIPPED");
    }
    result = 0;

cleanup:
    {
        static const char *names[] = {"good.a26", "link.a26", "short.a26",
                                      "long.a26", "other.a26"};

        for (i = 0u; i < sizeof(names) / sizeof(names[0]); i++) {
            if (join_path(path, sizeof(path), dir, names[i])) {
                remove_quietly(path);
            }
        }
        if (join_path(path, sizeof(path), dir, "notfile.a26")) {
            (void)rmdir(path);
        }
        if (join_path(link_dir, sizeof(link_dir), dir, "link-dir")) {
            remove_quietly(link_dir);
        }
        (void)rmdir(dir);
    }
    return result;
}
#endif /* POSIX filesystem admission refusals */

static int run_refusals(void)
{
    if (run_refusal_matrix() != 0) {
        return 1;
    }
#if defined(__unix__) || defined(__APPLE__)
    if (run_admission_refusals() != 0) {
        return 1;
    }
#endif
    (void)printf("TITLE_REPLAY_MANIFEST_REFUSALS_PASS: cases=%u\n",
                 REFUSAL_CASES);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--control") == 0) {
        if (strcmp(argv[2], "refusals") == 0) {
            return run_refusals();
        }
        (void)puts("CONTROL_INVALID: unknown title-replay-manifest control");
        return 64;
    }
    if (argc != 1) {
        (void)puts("CONTROL_INVALID: expected no arguments or --control "
                   "refusals");
        return 64;
    }
    if (run_valid() != 0) {
        return 1;
    }
    return run_refusals();
}
