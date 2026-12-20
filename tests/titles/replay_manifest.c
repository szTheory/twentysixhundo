#define _POSIX_C_SOURCE 200809L

#include "replay_manifest.h"

#include "internal/twx_internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__unix__) || defined(__APPLE__)
#include <sys/stat.h>
#include <unistd.h>
#endif

/* Phase 41 bounded manifest reader and fixture admission.
 *
 * This is a port of the verified replay-metadata rules in
 * scripts/verify-game2048-replay.cmake (8,192-byte bound, trailing newline,
 * NUL/';' refusal, exact ordered field count) plus the Phase 41 additions:
 * a bare image filename, an exact allowlisted extent tied to the mapper, a
 * 64-character lowercase digest, and the adapter chunk. CRLF line endings are
 * admitted so a CMake text-mode write on Windows is not refused; a carriage
 * return is accepted only as the first half of a CRLF line ending, and a lone
 * carriage return or one before any non-LF byte is still refused. The reader
 * never evaluates the text and writes nothing on a refusal. */

#define TWX_TITLE_DIGEST_CHARS 64u
#define TWX_TITLE_TITLE_CHARS 32u
#define TWX_TITLE_IMAGE_CHARS 63u
#define TWX_TITLE_CHUNK_CLOCKS 228u
#define TWX_TITLE_CALL_CAP_MAX 100000u
#define TWX_TITLE_PATH_CHARS 4096u

typedef struct twx_title_mapper_row {
    const char *token;
    twx_cartridge_id id;
    uint64_t extent;
} twx_title_mapper_row;

/* The five public `twx_mapper` tokens and their exact board extents. This is
 * the local copy of hosts/libretro/mapper.c:12-18, the single source of the
 * token strings; the static assertion below keeps the row count honest. */
static const twx_title_mapper_row twx_title_mappers[] = {
    {"unbanked-4k", TWX_CART_UNBANKED_4K, 4096u},
    {"unbanked-2k", TWX_CART_UNBANKED_2K, 2048u},
    {"f8-8k", TWX_CART_BANKED_F8_8K, 8192u},
    {"f6-16k", TWX_CART_BANKED_F6_16K, 16384u},
    {"f4-32k", TWX_CART_BANKED_F4_32K, 32768u}
};

#define TWX_TITLE_MAPPER_COUNT \
    (sizeof twx_title_mappers / sizeof twx_title_mappers[0])

_Static_assert(TWX_TITLE_MAPPER_COUNT == 5u,
               "the title mapper table must mirror the five public tokens");

static bool parse_decimal(const uint8_t *text, size_t length, uint64_t *out)
{
    uint64_t value = 0u;
    size_t i;

    if (text == NULL || out == NULL || length == 0u) {
        return false;
    }
    for (i = 0u; i < length; i++) {
        uint64_t digit;

        if (text[i] < '0' || text[i] > '9') {
            return false;
        }
        digit = (uint64_t)(text[i] - '0');
        if (value > (UINT64_MAX - digit) / 10u) {
            return false;
        }
        value = value * 10u + digit;
    }
    *out = value;
    return true;
}

/* Lowercase hexadecimal only: an uppercase or non-hex character is refused so
 * a digest cannot be admitted with a case-insensitive comparison. */
static int lowercase_hex_value(uint8_t character)
{
    if (character >= '0' && character <= '9') {
        return (int)(character - '0');
    }
    if (character >= 'a' && character <= 'f') {
        return (int)(character - 'a') + 10;
    }
    return -1;
}

static bool parse_digest(const uint8_t *text, size_t length, uint8_t digest[32])
{
    size_t i;

    if (text == NULL || digest == NULL || length != TWX_TITLE_DIGEST_CHARS) {
        return false;
    }
    for (i = 0u; i < 32u; i++) {
        const int high = lowercase_hex_value(text[2u * i]);
        const int low = lowercase_hex_value(text[2u * i + 1u]);

        if (high < 0 || low < 0) {
            return false;
        }
        digest[i] = (uint8_t)((high << 4) | low);
    }
    return true;
}

static bool take_line(const uint8_t **cursor, const uint8_t *end,
                      const uint8_t **line, size_t *length)
{
    const uint8_t *newline;

    if (cursor == NULL || *cursor == NULL || end == NULL || *cursor >= end) {
        return false;
    }
    newline = memchr(*cursor, '\n', (size_t)(end - *cursor));
    if (newline == NULL) {
        return false;
    }
    *line = *cursor;
    *length = (size_t)(newline - *cursor);
    /* The control-byte pre-scan admits a carriage return only directly before
     * a line feed, so at most one CR can trail this line. Strip it here so
     * every field value and every input token is CR-free. */
    if (*length > 0u && (*cursor)[*length - 1u] == '\r') {
        (*length)--;
    }
    *cursor = newline + 1;
    return true;
}

static bool split_field(const uint8_t *line, size_t length, const char **key,
                        size_t *key_length, const uint8_t **value,
                        size_t *value_length)
{
    const uint8_t *equals;

    if (line == NULL || key == NULL || key_length == NULL || value == NULL ||
        value_length == NULL) {
        return false;
    }
    equals = memchr(line, '=', length);
    if (equals == NULL) {
        return false;
    }
    *key = (const char *)line;
    *key_length = (size_t)(equals - line);
    *value = equals + 1;
    *value_length = length - *key_length - 1u;
    return true;
}

static bool key_is(const char *key, size_t length, const char *expected)
{
    const size_t expected_length = strlen(expected);

    return length == expected_length && memcmp(key, expected, length) == 0;
}

static const twx_title_mapper_row *find_mapper(const uint8_t *value,
                                               size_t length)
{
    size_t i;

    if (value == NULL) {
        return NULL;
    }
    for (i = 0u; i < TWX_TITLE_MAPPER_COUNT; i++) {
        const size_t token_length = strlen(twx_title_mappers[i].token);

        if (token_length == length &&
            memcmp(twx_title_mappers[i].token, value, length) == 0) {
            return &twx_title_mappers[i];
        }
    }
    return NULL;
}

static bool title_character(uint8_t character)
{
    return (character >= 'A' && character <= 'Z') ||
           (character >= 'a' && character <= 'z') ||
           (character >= '0' && character <= '9') || character == '.' ||
           character == '\'' || character == '-';
}

static bool title_is_valid(const uint8_t *text, size_t length)
{
    size_t i;

    if (text == NULL || length == 0u || length > TWX_TITLE_TITLE_CHARS) {
        return false;
    }
    for (i = 0u; i < length; i++) {
        if (!title_character(text[i])) {
            return false;
        }
    }
    return true;
}

/* A bare image name: no separator, no parent component, no leading dot. */
static bool image_is_valid(const uint8_t *text, size_t length)
{
    size_t i;

    if (text == NULL || length == 0u || length > TWX_TITLE_IMAGE_CHARS) {
        return false;
    }
    if (text[0] == '.') {
        return false;
    }
    for (i = 0u; i < length; i++) {
        if (text[i] == '/' || text[i] == '\\') {
            return false;
        }
        if (text[i] == '.' && i + 1u < length && text[i + 1u] == '.') {
            return false;
        }
    }
    return true;
}

static bool extent_is_allowlisted(uint64_t extent)
{
    size_t i;

    for (i = 0u; i < TWX_TITLE_MAPPER_COUNT; i++) {
        if (twx_title_mappers[i].extent == extent) {
            return true;
        }
    }
    return false;
}

/* Parse the comma-separated button subset into an all-false snapshot. "none"
 * must appear alone; every other token sets exactly one flag. */
static bool parse_buttons(const uint8_t *text, size_t length, twx_input *input)
{
    size_t start = 0u;
    size_t i;
    size_t tokens = 0u;
    bool saw_none = false;

    if (text == NULL || input == NULL || length == 0u) {
        return false;
    }
    memset(input, 0, sizeof(*input));
    for (i = 0u; i <= length; i++) {
        if (i == length || text[i] == ',') {
            const size_t token_length = i - start;
            const uint8_t *token = text + start;

            if (token_length == 0u) {
                return false;
            }
            if (token_length == 4u && memcmp(token, "none", 4u) == 0) {
                saw_none = true;
            } else if (token_length == 2u && memcmp(token, "up", 2u) == 0) {
                input->joystick_up = true;
            } else if (token_length == 4u && memcmp(token, "down", 4u) == 0) {
                input->joystick_down = true;
            } else if (token_length == 4u && memcmp(token, "left", 4u) == 0) {
                input->joystick_left = true;
            } else if (token_length == 5u && memcmp(token, "right", 5u) == 0) {
                input->joystick_right = true;
            } else if (token_length == 4u && memcmp(token, "fire", 4u) == 0) {
                input->joystick_fire = true;
            } else if (token_length == 5u && memcmp(token, "reset", 5u) == 0) {
                input->console_reset = true;
            } else if (token_length == 6u && memcmp(token, "select", 6u) == 0) {
                input->console_select = true;
            } else {
                return false;
            }
            tokens++;
            start = i + 1u;
        }
    }
    if (saw_none && tokens != 1u) {
        return false;
    }
    return true;
}

twx_status twx_title_manifest_parse(const uint8_t *bytes, size_t size,
                                    twx_title_manifest *manifest)
{
    twx_title_manifest local;
    const uint8_t *cursor;
    const uint8_t *end;
    const uint8_t *line;
    const uint8_t *value;
    size_t line_length;
    size_t value_length;
    const char *key;
    size_t key_length;
    const twx_title_mapper_row *mapper;
    uint64_t number;
    bool have_previous_call = false;
    uint32_t previous_call = 0u;
    size_t i;

    if (bytes == NULL || manifest == NULL || size == 0u ||
        size > TWX_TITLE_MANIFEST_MAX) {
        return TWX_INVALID_ARGUMENT;
    }
    if (bytes[size - 1u] != '\n') {
        return TWX_INVALID_ARGUMENT;
    }
    for (i = 0u; i < size; i++) {
        if (bytes[i] == 0u || bytes[i] == ';') {
            return TWX_INVALID_ARGUMENT;
        }
        /* A CR is admitted only as the first half of a CRLF line ending: the
         * next byte must exist and be LF. A lone CR (including one at the end
         * of the buffer) and a CR before any other byte stay refused. */
        if (bytes[i] == '\r' &&
            (i + 1u >= size || bytes[i + 1u] != '\n')) {
            return TWX_INVALID_ARGUMENT;
        }
    }

    memset(&local, 0, sizeof(local));
    cursor = bytes;
    end = bytes + size;

    /* title */
    if (!take_line(&cursor, end, &line, &line_length) ||
        !split_field(line, line_length, &key, &key_length, &value,
                     &value_length) ||
        !key_is(key, key_length, "title") ||
        !title_is_valid(value, value_length)) {
        return TWX_INVALID_ARGUMENT;
    }
    memcpy(local.title, value, value_length);
    local.title[value_length] = '\0';

    /* mapper */
    if (!take_line(&cursor, end, &line, &line_length) ||
        !split_field(line, line_length, &key, &key_length, &value,
                     &value_length) ||
        !key_is(key, key_length, "mapper")) {
        return TWX_INVALID_ARGUMENT;
    }
    mapper = find_mapper(value, value_length);
    if (mapper == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    local.mapper = mapper->id;

    /* image */
    if (!take_line(&cursor, end, &line, &line_length) ||
        !split_field(line, line_length, &key, &key_length, &value,
                     &value_length) ||
        !key_is(key, key_length, "image") ||
        !image_is_valid(value, value_length)) {
        return TWX_INVALID_ARGUMENT;
    }
    memcpy(local.image, value, value_length);
    local.image[value_length] = '\0';

    /* extent: allowlisted and exactly the mapper's documented size */
    if (!take_line(&cursor, end, &line, &line_length) ||
        !split_field(line, line_length, &key, &key_length, &value,
                     &value_length) ||
        !key_is(key, key_length, "extent") ||
        !parse_decimal(value, value_length, &number)) {
        return TWX_INVALID_ARGUMENT;
    }
    if (!extent_is_allowlisted(number) || number != mapper->extent) {
        return TWX_INVALID_IMAGE_SIZE;
    }
    local.extent = number;

    /* sha256 */
    if (!take_line(&cursor, end, &line, &line_length) ||
        !split_field(line, line_length, &key, &key_length, &value,
                     &value_length) ||
        !key_is(key, key_length, "sha256") ||
        !parse_digest(value, value_length, local.sha256)) {
        return TWX_INVALID_ARGUMENT;
    }

    /* chunk: the adapter's bounded advance step */
    if (!take_line(&cursor, end, &line, &line_length) ||
        !split_field(line, line_length, &key, &key_length, &value,
                     &value_length) ||
        !key_is(key, key_length, "chunk") ||
        !parse_decimal(value, value_length, &number) ||
        number != (uint64_t)TWX_TITLE_CHUNK_CLOCKS) {
        return TWX_INVALID_ARGUMENT;
    }
    local.chunk = (uint32_t)number;

    /* call_cap */
    if (!take_line(&cursor, end, &line, &line_length) ||
        !split_field(line, line_length, &key, &key_length, &value,
                     &value_length) ||
        !key_is(key, key_length, "call_cap") ||
        !parse_decimal(value, value_length, &number) || number < 1u ||
        number > (uint64_t)TWX_TITLE_CALL_CAP_MAX) {
        return TWX_INVALID_ARGUMENT;
    }
    local.call_cap = (uint32_t)number;

    /* input schedule: strictly ascending calls, each below the call cap */
    while (cursor < end) {
        const uint8_t *space;
        size_t call_length;
        size_t buttons_length;
        twx_title_input_entry entry;

        if (!take_line(&cursor, end, &line, &line_length) ||
            !split_field(line, line_length, &key, &key_length, &value,
                         &value_length) ||
            !key_is(key, key_length, "input")) {
            return TWX_INVALID_ARGUMENT;
        }
        space = memchr(value, ' ', value_length);
        if (space == NULL) {
            return TWX_INVALID_ARGUMENT;
        }
        call_length = (size_t)(space - value);
        buttons_length = value_length - call_length - 1u;
        /* Call indices are 1-based; a call-0 entry would parse and then be
         * silently ignored at run time, so the lower bound fails closed too. */
        if (!parse_decimal(value, call_length, &number) || number < 1u ||
            number >= (uint64_t)local.call_cap) {
            return TWX_INVALID_ARGUMENT;
        }
        if (local.input_count >= TWX_TITLE_MAX_INPUTS) {
            return TWX_INVALID_ARGUMENT;
        }
        if (have_previous_call && number <= (uint64_t)previous_call) {
            return TWX_INVALID_ARGUMENT;
        }
        memset(&entry, 0, sizeof(entry));
        if (!parse_buttons(space + 1, buttons_length, &entry.input)) {
            return TWX_INVALID_ARGUMENT;
        }
        entry.call = (uint32_t)number;
        local.inputs[local.input_count] = entry;
        local.input_count++;
        previous_call = entry.call;
        have_previous_call = true;
    }

    *manifest = local;
    return TWX_OK;
}

const char *twx_title_manifest_error(twx_status status)
{
    switch (status) {
    case TWX_OK:
        return "ok";
    case TWX_INVALID_IMAGE_SIZE:
        return "TITLE_MANIFEST_INVALID: image extent or identity refused";
    case TWX_INVALID_ARGUMENT:
        return "TITLE_MANIFEST_INVALID: manifest or fixture input refused";
    default:
        return "TITLE_MANIFEST_INVALID: manifest refused";
    }
}

const char *twx_title_mapper_token(twx_cartridge_id mapper)
{
    size_t i;

    for (i = 0u; i < TWX_TITLE_MAPPER_COUNT; i++) {
        if (twx_title_mappers[i].id == mapper) {
            return twx_title_mappers[i].token;
        }
    }
    return "unknown";
}

bool twx_title_infer_mapper(uint64_t extent, twx_cartridge_id *mapper)
{
    size_t i;

    if (mapper == NULL) {
        return false;
    }
    for (i = 0u; i < TWX_TITLE_MAPPER_COUNT; i++) {
        if (twx_title_mappers[i].extent == extent) {
            *mapper = twx_title_mappers[i].id;
            return true;
        }
    }
    return false;
}

/* Image admission uses POSIX filesystem semantics (lstat, S_ISREG), so it is
 * compiled only on POSIX hosts. The manifest parser above stays portable; a
 * non-POSIX caller receives the same fail-closed refusal instead of a link or
 * compile error. A null digest admits without an identity check. */
#if defined(__unix__) || defined(__APPLE__)
static twx_status admit_image_common(const char *fixture_dir,
                                     const char *image_name, uint64_t extent,
                                     const uint8_t *expected_digest,
                                     uint8_t **bytes_out, size_t *size_out)
{
    struct stat info;
    char path[TWX_TITLE_PATH_CHARS];
    int path_length;
    FILE *file;
    uint8_t *buffer;
    size_t extent_size;
    size_t read_count;

    if (fixture_dir == NULL || fixture_dir[0] == '\0' || image_name == NULL ||
        image_name[0] == '\0' || bytes_out == NULL || size_out == NULL ||
        extent == 0u || extent > (uint64_t)SIZE_MAX ||
        !image_is_valid((const uint8_t *)image_name, strlen(image_name))) {
        return TWX_INVALID_ARGUMENT;
    }
    /* The fixture directory must be a real directory, never a symlink. */
    if (lstat(fixture_dir, &info) != 0 || S_ISLNK(info.st_mode) ||
        !S_ISDIR(info.st_mode)) {
        return TWX_INVALID_ARGUMENT;
    }
    path_length = snprintf(path, sizeof(path), "%s/%s", fixture_dir,
                           image_name);
    if (path_length < 0 || (size_t)path_length >= sizeof(path)) {
        return TWX_INVALID_ARGUMENT;
    }
    /* The image must be a real regular file under that directory. */
    if (lstat(path, &info) != 0 || S_ISLNK(info.st_mode) ||
        !S_ISREG(info.st_mode)) {
        return TWX_INVALID_ARGUMENT;
    }

    extent_size = (size_t)extent;
    file = fopen(path, "rb");
    if (file == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    buffer = malloc(extent_size);
    if (buffer == NULL) {
        (void)fclose(file);
        return TWX_OUT_OF_MEMORY;
    }
    /* Read exactly the admitted extent, then require EOF: a shorter or longer
     * file is refused, so the digest covers exactly the loaded bytes. */
    read_count = fread(buffer, 1u, extent_size, file);
    if (read_count != extent_size) {
        (void)fclose(file);
        free(buffer);
        return TWX_INVALID_IMAGE_SIZE;
    }
    if (fgetc(file) != EOF) {
        (void)fclose(file);
        free(buffer);
        return TWX_INVALID_IMAGE_SIZE;
    }
    if (fclose(file) != 0) {
        free(buffer);
        return TWX_INVALID_IMAGE_SIZE;
    }

    if (expected_digest != NULL) {
        uint8_t digest[32];

        twx_sha256(buffer, extent_size, digest);
        if (memcmp(digest, expected_digest, sizeof(digest)) != 0) {
            free(buffer);
            return TWX_INVALID_IMAGE_SIZE;
        }
    }

    *bytes_out = buffer;
    *size_out = extent_size;
    return TWX_OK;
}
#endif

twx_status twx_title_admit_image(const char *fixture_dir,
                                 const twx_title_manifest *manifest,
                                 uint8_t **bytes_out, size_t *size_out)
{
#if !defined(__unix__) && !defined(__APPLE__)
    (void)fixture_dir;
    (void)manifest;
    (void)bytes_out;
    (void)size_out;
    return TWX_INVALID_ARGUMENT;
#else
    if (manifest == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    return admit_image_common(fixture_dir, manifest->image, manifest->extent,
                              manifest->sha256, bytes_out, size_out);
#endif
}

twx_status twx_title_admit_image_unpinned(const char *fixture_dir,
                                          const char *image_name,
                                          uint64_t extent,
                                          uint8_t **bytes_out,
                                          size_t *size_out)
{
#if !defined(__unix__) && !defined(__APPLE__)
    (void)fixture_dir;
    (void)image_name;
    (void)extent;
    (void)bytes_out;
    (void)size_out;
    return TWX_INVALID_ARGUMENT;
#else
    return admit_image_common(fixture_dir, image_name, extent, NULL, bytes_out,
                              size_out);
#endif
}

void twx_title_release_image(uint8_t *bytes)
{
    free(bytes);
}
