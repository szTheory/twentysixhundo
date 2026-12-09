#include "diagnostic_recipe_internal.h"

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
    if (!check_non_overlap_cases(reason, sizeof(reason))) {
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
