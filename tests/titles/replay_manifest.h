#ifndef TWX_TITLE_REPLAY_MANIFEST_H
#define TWX_TITLE_REPLAY_MANIFEST_H

#include "twentysixhundo/twentysixhundo.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Phase 41 TITLE-01/TITLE-03 private replay contract. A manifest is bounded
 * untrusted input: it names a mapper, a bare image file, an exact byte extent,
 * an exact image digest, the adapter shape and an ordered input schedule. The
 * reader never evaluates text and never writes a partial record. */

/* The finite manifest extent. A larger file is refused before any field is
 * read, so a runaway or appended manifest cannot exhaust the reader. */
#define TWX_TITLE_MANIFEST_MAX 8192u

/* The finite input-schedule extent. A 65th entry is refused. */
#define TWX_TITLE_MAX_INPUTS 64u

/* One scheduled input snapshot. `call` is the 1-based adapter call index the
 * snapshot is held for; every call without an entry uses an all-false input. */
typedef struct twx_title_input_entry {
    uint32_t call;
    twx_input input;
} twx_title_input_entry;

/* The admitted replay contract: the four TITLE-01 fields (input schedule,
 * image SHA-256, byte extent, adapter shape) plus the title and mapper that
 * select the run. */
typedef struct twx_title_manifest {
    char title[33];
    twx_cartridge_id mapper;
    char image[64];
    uint64_t extent;
    uint8_t sha256[32];
    uint32_t chunk;
    uint32_t call_cap;
    twx_title_input_entry inputs[TWX_TITLE_MAX_INPUTS];
    size_t input_count;
} twx_title_manifest;

/* Parse a bounded manifest. The schema is seven ordered scalar lines
 * (title, mapper, image, extent, sha256, chunk, call_cap) followed by zero or
 * more strictly ascending input lines. A null output, a null buffer, a zero
 * size or any violation is refused with TWX_INVALID_ARGUMENT or
 * TWX_INVALID_IMAGE_SIZE and writes nothing to `manifest`. */
twx_status twx_title_manifest_parse(const uint8_t *bytes, size_t size,
                                    twx_title_manifest *manifest);

/* The fixed, path-free diagnostic for a manifest or admission refusal. The
 * returned string never interpolates a directory, image name, digest or
 * cartridge byte. */
const char *twx_title_manifest_error(twx_status status);

/* The canonical mapper token for an admitted board, or a fixed "unknown"
 * literal. The token is the public `twx_mapper` value. */
const char *twx_title_mapper_token(twx_cartridge_id mapper);

/* Admit the manifest's image from the owner-supplied fixture directory.
 * Refuses a null or empty directory, a directory that is not a directory (and,
 * on POSIX, is a symlink), an image that is not a regular file (and, on POSIX,
 * is a symlink), a read shorter or longer than the manifest extent, and an
 * image whose SHA-256 differs from the manifest. The Windows path rejects a
 * non-regular file or a non-directory through the stat predicate. Every
 * refusal is a fixed path-free status and leaves the outputs unchanged. On
 * success the caller owns `*bytes_out` and must release it with
 * twx_title_release_image. */
twx_status twx_title_admit_image(const char *fixture_dir,
                                 const twx_title_manifest *manifest,
                                 uint8_t **bytes_out, size_t *size_out);

/* Infer the mapper from an exact supported extent. Returns true and sets
 * `*mapper` for exactly 2048, 4096, 8192, 16384 and 32768 bytes, and false for
 * every other extent. This reuses the same five-row table as the manifest
 * parser, so no inferred board can exceed the supported set. */
bool twx_title_infer_mapper(uint64_t extent, twx_cartridge_id *mapper);

/* Admit a manifest-less image of a known exact extent without a digest. It
 * applies the same bare-name, stat, symlink (POSIX), regular-file,
 * exact-extent, EOF and bounded-read checks as twx_title_admit_image, but
 * verifies no digest and leaves the outputs unchanged on refusal. The caller
 * supplies the extent it already read from the file's stat. On success the
 * caller owns `*bytes_out`. */
twx_status twx_title_admit_image_unpinned(const char *fixture_dir,
                                          const char *image_name,
                                          uint64_t extent,
                                          uint8_t **bytes_out,
                                          size_t *size_out);

/* Release an image returned by twx_title_admit_image. A null pointer is a
 * no-op. */
void twx_title_release_image(uint8_t *bytes);

#endif
