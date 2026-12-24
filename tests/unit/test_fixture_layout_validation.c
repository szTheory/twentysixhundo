#include "diagnostic_recipe_internal.h"
#include "audio_probe_expectations.h"
#include "frame_probe_expectations.h"

#include <stdio.h>
#include <string.h>

#define GUARDED_IMAGE_SIZE (TWX_FIXTURE_ROM_SIZE + 2u)

static const uint8_t program_bytes[] = {0xa9u, 0x5au, 0x4cu, 0x48u};
static const uint8_t vector_bytes[] = {0x40u, 0xf0u};

static const char *result_name(twx_fixture_result result)
{
    switch (result) {
    case TWX_FIXTURE_BUILD_OK: return "success";
    case TWX_FIXTURE_BUILD_INVALID: return "invalid";
    case TWX_FIXTURE_BUILD_RANGE: return "range";
    case TWX_FIXTURE_BUILD_OVERLAP: return "overlap";
    }
    return "unknown";
}

static int fail(char *reason, size_t capacity, const char *message)
{
    (void)snprintf(reason, capacity, "%s", message);
    return 0;
}

static int expect_valid(const char *name,
                        const twx_fixture_layout *layout,
                        char *reason,
                        size_t reason_capacity)
{
    uint8_t guarded[GUARDED_IMAGE_SIZE];
    uint8_t expected[GUARDED_IMAGE_SIZE];
    size_t offset;
    twx_fixture_result result;

    (void)memset(guarded, 0x5au, sizeof(guarded));
    (void)memcpy(expected, guarded, sizeof(expected));
    result = twx_fixture_build_image(guarded + 1u,
                                     TWX_FIXTURE_ROM_SIZE, layout);
    if (result != TWX_FIXTURE_BUILD_OK) {
        (void)snprintf(reason, reason_capacity,
                       "%s: expected success, got %s", name,
                       result_name(result));
        return 0;
    }
    for (offset = 0u; offset < TWX_FIXTURE_ROM_SIZE; ++offset) {
        uint8_t byte = 0xeau;
        if (offset >= layout->program.offset &&
            offset < layout->program.offset + layout->program.length) {
            byte = layout->program.bytes[offset - layout->program.offset];
        }
        if (offset >= layout->reset_vector.offset &&
            offset < layout->reset_vector.offset +
                         layout->reset_vector.length) {
            byte = layout->reset_vector.bytes[
                offset - layout->reset_vector.offset];
        }
        expected[offset + 1u] = byte;
    }
    if (memcmp(guarded, expected, sizeof(guarded)) != 0) {
        (void)snprintf(reason, reason_capacity,
                       "%s: bytes or outside-buffer canaries differ", name);
        return 0;
    }
    return 1;
}

static int expect_refusal(const char *name,
                          const twx_fixture_layout *layout,
                          size_t capacity,
                          twx_fixture_result expected_result,
                          char *reason,
                          size_t reason_capacity)
{
    uint8_t guarded[GUARDED_IMAGE_SIZE];
    uint8_t original[GUARDED_IMAGE_SIZE];
    twx_fixture_result actual;

    (void)memset(guarded, 0x5au, sizeof(guarded));
    (void)memcpy(original, guarded, sizeof(original));
    actual = twx_fixture_build_image(guarded + 1u, capacity, layout);
    if (actual != expected_result) {
        (void)snprintf(reason, reason_capacity,
                       "%s: expected %s, got %s", name,
                       result_name(expected_result), result_name(actual));
        return 0;
    }
    if (memcmp(guarded, original, sizeof(guarded)) != 0) {
        (void)snprintf(reason, reason_capacity,
                       "%s: refused build changed destination or canaries",
                       name);
        return 0;
    }
    return 1;
}

static twx_fixture_layout normal_layout(void)
{
    const twx_fixture_layout layout = {
        {program_bytes, 0u, 2u},
        {vector_bytes, 4094u, sizeof(vector_bytes)}
    };
    return layout;
}

static int check_ranges_for_program(char *reason, size_t capacity)
{
    twx_fixture_layout layout = normal_layout();
    layout.program.offset = 4097u;
    if (!expect_refusal("program offset 4097", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.program.offset = TWX_FIXTURE_ROM_SIZE;
    if (!expect_refusal("program nonempty span at offset 4096", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.program.offset = TWX_FIXTURE_ROM_SIZE - 1u;
    layout.program.length = 2u;
    if (!expect_refusal("program length exceeds remaining image", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.program.offset = SIZE_MAX;
    if (!expect_refusal("program SIZE_MAX offset", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.program.length = SIZE_MAX;
    if (!expect_refusal("program SIZE_MAX length", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.program.offset = SIZE_MAX - 1u;
    layout.program.length = 4u;
    return expect_refusal("program offset plus length wraps", &layout,
                          TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                          reason, capacity);
}

static int check_ranges_for_vector(char *reason, size_t capacity)
{
    twx_fixture_layout layout = normal_layout();
    layout.reset_vector.offset = 4097u;
    if (!expect_refusal("vector offset 4097", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.offset = TWX_FIXTURE_ROM_SIZE;
    if (!expect_refusal("vector nonempty span at offset 4096", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.offset = TWX_FIXTURE_ROM_SIZE - 1u;
    if (!expect_refusal("vector length exceeds remaining image", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.offset = SIZE_MAX;
    if (!expect_refusal("vector SIZE_MAX offset", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.length = SIZE_MAX;
    if (!expect_refusal("vector SIZE_MAX length", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.offset = SIZE_MAX - 1u;
    return expect_refusal("vector offset plus length wraps", &layout,
                          TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_RANGE,
                          reason, capacity);
}

static int check_invalid_inputs(char *reason, size_t capacity)
{
    twx_fixture_layout layout = normal_layout();

    if (twx_fixture_build_image(NULL, TWX_FIXTURE_ROM_SIZE, &layout) !=
        TWX_FIXTURE_BUILD_INVALID) {
        return fail(reason, capacity, "null destination was not invalid");
    }
    if (!expect_refusal("zero capacity", &layout, 0u,
                        TWX_FIXTURE_BUILD_INVALID, reason, capacity) ||
        !expect_refusal("short capacity", &layout,
                        TWX_FIXTURE_ROM_SIZE - 1u,
                        TWX_FIXTURE_BUILD_INVALID, reason, capacity) ||
        !expect_refusal("long capacity", &layout,
                        TWX_FIXTURE_ROM_SIZE + 1u,
                        TWX_FIXTURE_BUILD_INVALID, reason, capacity)) return 0;
    if (!expect_refusal("null layout", NULL, TWX_FIXTURE_ROM_SIZE,
                        TWX_FIXTURE_BUILD_INVALID, reason, capacity)) return 0;

    layout.program.bytes = NULL;
    if (!expect_refusal("null program source", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_INVALID,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.program.length = 0u;
    if (!expect_refusal("empty program", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_INVALID,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.bytes = NULL;
    if (!expect_refusal("null reset-vector source", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_INVALID,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.length = 1u;
    if (!expect_refusal("one-byte reset vector", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_INVALID,
                        reason, capacity)) return 0;
    layout = normal_layout();
    layout.reset_vector.length = 3u;
    layout.reset_vector.offset = 0u;
    if (!expect_refusal("three-byte reset vector", &layout,
                        TWX_FIXTURE_ROM_SIZE, TWX_FIXTURE_BUILD_INVALID,
                        reason, capacity)) return 0;
    return 1;
}

static int check_overlap(const char *name,
                         const twx_fixture_layout *layout,
                         char *reason,
                         size_t capacity)
{
    return expect_refusal(name, layout, TWX_FIXTURE_ROM_SIZE,
                          TWX_FIXTURE_BUILD_OVERLAP, reason, capacity);
}

static int check_non_overlap_cases(char *reason, size_t reason_capacity)
{
    twx_fixture_layout layout = normal_layout();

    if (!expect_valid("program begins at offset zero and vector ends at 4096",
                      &layout, reason, reason_capacity)) return 0;
    layout = (twx_fixture_layout){
        {program_bytes, 0u, 2u}, {vector_bytes, 2u, sizeof(vector_bytes)}
    };
    if (!expect_valid("program and vector adjacent in address order",
                      &layout, reason, reason_capacity)) return 0;
    layout = (twx_fixture_layout){
        {program_bytes, 2u, 2u}, {vector_bytes, 0u, sizeof(vector_bytes)}
    };
    if (!expect_valid("program and vector adjacent in reverse order",
                      &layout, reason, reason_capacity)) return 0;
    layout = (twx_fixture_layout){
        {program_bytes, 4094u, 2u}, {vector_bytes, 0u, sizeof(vector_bytes)}
    };
    if (!expect_valid("program ends exactly at offset 4096",
                      &layout, reason, reason_capacity)) return 0;

    if (!check_invalid_inputs(reason, reason_capacity) ||
        !check_ranges_for_program(reason, reason_capacity) ||
        !check_ranges_for_vector(reason, reason_capacity)) return 0;

    layout = (twx_fixture_layout){
        {program_bytes, 0u, 3u}, {vector_bytes, 2u, 2u}
    };
    if (!check_overlap("one-byte program/vector intersection", &layout,
                       reason, reason_capacity)) return 0;

    layout = (twx_fixture_layout){
        {program_bytes, 0u, 4u}, {vector_bytes, 1u, 2u}
    };
    if (!check_overlap("vector contained by program", &layout,
                       reason, reason_capacity)) return 0;
    layout = (twx_fixture_layout){
        {program_bytes, 0u, 2u}, {vector_bytes, 0u, 2u}
    };
    return check_overlap("identical program/vector spans", &layout,
                         reason, reason_capacity);
}

static const uint8_t frame_probe_first_bytes[] = {0xa9u, 0x3eu, 0x85u, 0x08u};
static const uint8_t audio_probe_first_bytes[] = {0xa9u, 0x04u, 0x85u, 0x15u};
static const uint8_t frame_stall_first_bytes[] = {0xa9u, 0x3eu, 0x85u, 0x09u};
static const uint8_t input_probe_first_bytes[] = {0xa9u, 0x00u, 0x85u, 0x01u};
static const uint8_t latency_probe_first_bytes[] = {0xa9u, 0x00u, 0x85u, 0x01u};
static const uint8_t openbus_frame_first_bytes[] = {0xa9u, 0x3eu, 0x85u, 0x08u};
static const uint8_t openbus_input_first_bytes[] = {0xa9u, 0x00u, 0x85u, 0x01u};
static const uint8_t openbus_rmw_frame_first_bytes[] = {0xa9u, 0x3eu, 0x85u, 0x08u};
static const uint8_t openbus_audio_first_bytes[] = {0xa9u, 0x04u, 0x85u, 0x15u};
static const uint8_t openbus_decode_first_bytes[] = {0xa9u, 0x3eu, 0x85u, 0x08u};
static const uint8_t object_probe_first_bytes[] = {0xa9u, 0x1eu, 0x85u, 0x06u};
static const uint8_t frame_reset_vector[] = {0x00u, 0xf0u};

static int check_frame_builder(const char *name,
                               size_t (*build)(uint8_t *, size_t),
                               const uint8_t *first_bytes,
                               size_t first_length,
                               size_t fill_offset,
                               char *reason,
                               size_t reason_capacity)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    uint8_t guarded[GUARDED_IMAGE_SIZE];
    size_t size;

    (void)memset(image, 0x5au, sizeof(image));
    size = build(image, sizeof(image));
    if (size != TWX_FIXTURE_ROM_SIZE) {
        (void)snprintf(reason, reason_capacity,
                       "%s: builder returned %lu bytes", name,
                       (unsigned long)size);
        return 0;
    }
    if (memcmp(image, first_bytes, first_length) != 0) {
        (void)snprintf(reason, reason_capacity,
                       "%s: authored first instruction bytes differ", name);
        return 0;
    }
    if (memcmp(image + 0xffcu, frame_reset_vector,
               sizeof(frame_reset_vector)) != 0) {
        (void)snprintf(reason, reason_capacity,
                       "%s: reset vector bytes differ", name);
        return 0;
    }
    if (image[fill_offset] != 0xeau) {
        (void)snprintf(reason, reason_capacity,
                       "%s: unused bytes are not the $EA fill", name);
        return 0;
    }
    if (build(NULL, TWX_FIXTURE_ROM_SIZE) != 0u) {
        (void)snprintf(reason, reason_capacity,
                       "%s: null destination was not refused", name);
        return 0;
    }
    (void)memset(guarded, 0x5au, sizeof(guarded));
    if (build(guarded + 1u, TWX_FIXTURE_ROM_SIZE - 1u) != 0u) {
        (void)snprintf(reason, reason_capacity,
                       "%s: short capacity was not refused", name);
        return 0;
    }
    if (guarded[0] != 0x5au || guarded[TWX_FIXTURE_ROM_SIZE] != 0x5au) {
        (void)snprintf(reason, reason_capacity,
                       "%s: short-capacity refusal wrote the destination",
                       name);
        return 0;
    }
    return 1;
}

static int check_frame_probe_row(char *reason, size_t reason_capacity)
{
    const size_t count = sizeof(twx_frame_probe_video_row) /
                         sizeof(twx_frame_probe_video_row[0]);
    size_t index;
    uint16_t expected_first = 0u;

    if (count != 4u) {
        (void)snprintf(reason, reason_capacity,
                       "frame-probe row has %lu runs", (unsigned long)count);
        return 0;
    }
    for (index = 0u; index < count; index++) {
        if (twx_frame_probe_video_row[index].first_x != expected_first) {
            (void)snprintf(reason, reason_capacity,
                           "frame-probe run %lu is not contiguous",
                           (unsigned long)index);
            return 0;
        }
        if (twx_frame_probe_video_row[index].last_x <
            twx_frame_probe_video_row[index].first_x) {
            (void)snprintf(reason, reason_capacity,
                           "frame-probe run %lu is empty",
                           (unsigned long)index);
            return 0;
        }
        expected_first =
            (uint16_t)(twx_frame_probe_video_row[index].last_x + 1u);
    }
    if (expected_first != TWX_FRAME_PROBE_CROP_WIDTH) {
        (void)snprintf(reason, reason_capacity,
                       "frame-probe row ends at column %u, expected %u",
                       (unsigned)expected_first,
                       (unsigned)TWX_FRAME_PROBE_CROP_WIDTH);
        return 0;
    }
    if (twx_frame_probe_video_row[0].color_code !=
            TWX_FRAME_PROBE_COLUPF_RAW ||
        twx_frame_probe_video_row[1].color_code !=
            TWX_FRAME_PROBE_COLUBK_RAW ||
        twx_frame_probe_video_row[2].color_code !=
            TWX_FRAME_PROBE_COLUPF_RAW ||
        twx_frame_probe_video_row[3].color_code !=
            TWX_FRAME_PROBE_COLUBK_RAW) {
        (void)snprintf(reason, reason_capacity,
                       "frame-probe run colors do not match the registers");
        return 0;
    }
    return 1;
}

static int check_input_probe_reentry(char *reason, size_t reason_capacity)
{
    /* First authored sample block: LDA $0280; STA $80 (SWCHA read + store). */
    static const uint8_t sample_head[] = {0xadu, 0x80u, 0x02u, 0x85u, 0x80u};
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    size_t sample_offset = 0u;
    size_t jump_offset = 0u;
    size_t index;
    int found_sample = 0;
    int found_jump = 0;
    uint16_t target;

    if (twx_fixture_build_input_probe(image, sizeof(image)) !=
        TWX_FIXTURE_ROM_SIZE) {
        return fail(reason, reason_capacity,
                    "input-probe: re-entry build returned the wrong size");
    }
    for (index = 0u; index + sizeof(sample_head) <= sizeof(image); index++) {
        if (memcmp(image + index, sample_head, sizeof(sample_head)) == 0) {
            sample_offset = index;
            found_sample = 1;
            break;
        }
    }
    if (!found_sample) {
        return fail(reason, reason_capacity,
                    "input-probe: authored sample block is absent");
    }
    /* No other 0x4C opcode is authored before the frame re-entry jump. */
    for (index = sample_offset + sizeof(sample_head);
         index + 3u <= sizeof(image); index++) {
        if (image[index] == 0x4cu) {
            jump_offset = index;
            found_jump = 1;
            break;
        }
    }
    if (!found_jump) {
        return fail(reason, reason_capacity,
                    "input-probe: sample-block re-entry JMP is absent");
    }
    target = (uint16_t)((uint16_t)image[jump_offset + 1u] |
                        ((uint16_t)image[jump_offset + 2u] << 8u));
    /* A uint16_t target cannot exceed the image end ($FFFF); it must not be
     * below the $F000 cartridge base. */
    if (target < 0xf000u) {
        return fail(reason, reason_capacity,
                    "input-probe: re-entry target is outside the image");
    }
    if ((size_t)(target - 0xf000u) != sample_offset) {
        return fail(reason, reason_capacity,
                    "input-probe: re-entry target is not the sample block");
    }
    return 1;
}

static int check_latency_probe_reentry(char *reason, size_t reason_capacity)
{
    /* The authored frame-loop head: LDA #$02; STA VSYNC (the re-entry target),
     * then the VSYNC-off write and the line-separating STA WSYNC. */
    static const uint8_t vsync_on[] = {0xa9u, 0x02u, 0x85u, 0x00u};
    static const uint8_t vsync_off[] = {0xa9u, 0x00u, 0x85u, 0x00u};
    static const uint8_t sta_wsync[] = {0x85u, 0x02u};
    /* First authored sample-block instruction: LDA $0280; STA $80. */
    static const uint8_t sample_head[] = {0xadu, 0x80u, 0x02u, 0x85u, 0x80u};
    static const uint8_t vblank_on[] = {0xa9u, 0x02u, 0x85u, 0x01u};
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    size_t vsync_on_offset = 0u;
    size_t vsync_off_offset = 0u;
    size_t sample_offset = 0u;
    size_t jump_offset = 0u;
    size_t index;
    int found_vsync_on = 0;
    int found_vsync_off = 0;
    int found_sample = 0;
    int found_jump = 0;
    uint16_t target;

    if (twx_fixture_build_latency_probe(image, sizeof(image)) !=
        TWX_FIXTURE_ROM_SIZE) {
        return fail(reason, reason_capacity,
                    "latency-probe: re-entry build returned the wrong size");
    }
    for (index = 0u; index + sizeof(vsync_on) <= sizeof(image); index++) {
        if (memcmp(image + index, vsync_on, sizeof(vsync_on)) == 0) {
            vsync_on_offset = index;
            found_vsync_on = 1;
            break;
        }
    }
    if (!found_vsync_on) {
        return fail(reason, reason_capacity,
                    "latency-probe: authored frame-loop head is absent");
    }
    for (index = vsync_on_offset + sizeof(vsync_on);
         index + sizeof(vsync_off) <= sizeof(image); index++) {
        if (memcmp(image + index, vsync_off, sizeof(vsync_off)) == 0) {
            vsync_off_offset = index;
            found_vsync_off = 1;
            break;
        }
    }
    if (!found_vsync_off) {
        return fail(reason, reason_capacity,
                    "latency-probe: authored VSYNC-off write is absent");
    }
    /* The VSYNC-off write must be followed immediately by STA WSYNC and then
     * the sample block, so the sample executes on the next raster line. */
    if (vsync_off_offset + sizeof(vsync_off) + sizeof(sta_wsync) >
        sizeof(image)) {
        return fail(reason, reason_capacity,
                    "latency-probe: VSYNC-off write is at the image end");
    }
    if (memcmp(image + vsync_off_offset + sizeof(vsync_off), sta_wsync,
               sizeof(sta_wsync)) != 0) {
        return fail(reason, reason_capacity,
                    "latency-probe: the VSYNC-off write is not followed by STA WSYNC");
    }
    sample_offset = vsync_off_offset + sizeof(vsync_off) + sizeof(sta_wsync);
    if (sample_offset + sizeof(sample_head) > sizeof(image) ||
        memcmp(image + sample_offset, sample_head, sizeof(sample_head)) != 0) {
        return fail(reason, reason_capacity,
                    "latency-probe: the sample block does not follow the WSYNC");
    }
    /* The sample block must end before the VBLANK-on write, so it cannot spill
     * into the VBLANK lines. */
    for (index = sample_offset + sizeof(sample_head);
         index + sizeof(vblank_on) <= sizeof(image); index++) {
        if (memcmp(image + index, vblank_on, sizeof(vblank_on)) == 0) {
            break;
        }
    }
    if (index + sizeof(vblank_on) > sizeof(image)) {
        return fail(reason, reason_capacity,
                    "latency-probe: the VBLANK-on write is absent");
    }
    if (index == sample_offset) {
        return fail(reason, reason_capacity,
                    "latency-probe: the sample block is empty");
    }
    /* No other 0x4C opcode is authored after the sample block; the first one is
     * the frame-loop re-entry JMP. */
    for (index = sample_offset + sizeof(sample_head);
         index + 3u <= sizeof(image); index++) {
        if (image[index] == 0x4cu) {
            jump_offset = index;
            found_jump = 1;
            break;
        }
    }
    if (!found_jump) {
        return fail(reason, reason_capacity,
                    "latency-probe: frame-loop re-entry JMP is absent");
    }
    target = (uint16_t)((uint16_t)image[jump_offset + 1u] |
                        ((uint16_t)image[jump_offset + 2u] << 8u));
    if (target < 0xf000u) {
        return fail(reason, reason_capacity,
                    "latency-probe: re-entry target is outside the image");
    }
    if ((size_t)(target - 0xf000u) != vsync_on_offset) {
        return fail(reason, reason_capacity,
                    "latency-probe: re-entry target is not the frame-loop head");
    }
    return 1;
}

static int check_frame_guests(char *reason, size_t reason_capacity)
{
    if (!check_frame_probe_row(reason, reason_capacity)) return 0;
    if (!check_frame_builder("frame-probe", twx_fixture_build_frame_probe,
                             frame_probe_first_bytes,
                             sizeof(frame_probe_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("audio-probe", twx_fixture_build_audio_probe,
                             audio_probe_first_bytes,
                             sizeof(audio_probe_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("frame-stall", twx_fixture_build_frame_stall,
                             frame_stall_first_bytes,
                             sizeof(frame_stall_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("input-probe", twx_fixture_build_input_probe,
                             input_probe_first_bytes,
                             sizeof(input_probe_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("latency-probe", twx_fixture_build_latency_probe,
                             latency_probe_first_bytes,
                             sizeof(latency_probe_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-frame", twx_fixture_build_openbus_frame,
                             openbus_frame_first_bytes,
                             sizeof(openbus_frame_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-input", twx_fixture_build_openbus_input,
                             openbus_input_first_bytes,
                             sizeof(openbus_input_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-rmw-frame",
                             twx_fixture_build_openbus_rmw_frame,
                             openbus_rmw_frame_first_bytes,
                             sizeof(openbus_rmw_frame_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-audio", twx_fixture_build_openbus_audio,
                             openbus_audio_first_bytes,
                             sizeof(openbus_audio_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-read-mask",
                             twx_fixture_build_openbus_read_mask,
                             openbus_decode_first_bytes,
                             sizeof(openbus_decode_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-alias", twx_fixture_build_openbus_alias,
                             openbus_decode_first_bytes,
                             sizeof(openbus_decode_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-riot-decode",
                             twx_fixture_build_openbus_riot_decode,
                             openbus_decode_first_bytes,
                             sizeof(openbus_decode_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("openbus-cart-chain",
                             twx_fixture_build_openbus_cart_chain,
                             openbus_decode_first_bytes,
                             sizeof(openbus_decode_first_bytes),
                             0x100u, reason, reason_capacity)) return 0;
    if (!check_frame_builder("object-probe", twx_fixture_build_object_probe,
                             object_probe_first_bytes,
                             sizeof(object_probe_first_bytes),
                             0x3c2u, reason, reason_capacity)) return 0;
    if (!check_input_probe_reentry(reason, reason_capacity)) return 0;
    return check_latency_probe_reentry(reason, reason_capacity);
}

int main(int argc, char **argv)
{
    char reason[256];
    int wrong_expectation = 0;

    if (argc == 2 && strcmp(argv[1], "--wrong-expectation") == 0) {
        wrong_expectation = 1;
    } else if (argc != 1) {
        (void)fprintf(stderr,
                      "usage: fixture_layout_validation [--wrong-expectation]\n");
        return 2;
    }

    (void)printf("1..1\n");
    if (!check_non_overlap_cases(reason, sizeof(reason)) ||
        !check_frame_guests(reason, sizeof(reason))) {
        (void)printf("not ok 1 - fixture_layout_validation\n");
        (void)printf("# %s\n", reason);
        return 1;
    }
    if (wrong_expectation) {
        const twx_fixture_layout overlap = {
            {program_bytes, 0u, 3u}, {vector_bytes, 2u, 2u}
        };
        uint8_t guarded[GUARDED_IMAGE_SIZE];
        twx_fixture_result actual;

        (void)memset(guarded, 0x5au, sizeof(guarded));
        actual = twx_fixture_build_image(guarded + 1u,
                                         TWX_FIXTURE_ROM_SIZE, &overlap);
        if (actual == TWX_FIXTURE_BUILD_OVERLAP) {
            (void)printf("not ok 1 - fixture_layout_validation\n");
            (void)printf("# deliberate wrong expectation: expected success, got overlap\n");
            (void)printf("# ORACLE_MISMATCH: deliberate overlap expectation failed\n");
            return 3;
        }
        if (actual != TWX_FIXTURE_BUILD_OK) {
            (void)printf("not ok 1 - fixture_layout_validation\n");
            (void)printf("# wrong-expectation control returned %s\n",
                         result_name(actual));
            return 1;
        }
        (void)printf("ok 1 - fixture_layout_validation\n");
        return 0;
    }
    (void)printf("ok 1 - fixture_layout_validation\n");
    return 0;
}
