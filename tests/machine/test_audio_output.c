/* Unit lanes for the core band-limited audio output stage. Each lane is a
 * subcommand over this one executable and prints its own PASS marker. */

#include "internal/twx_internal.h"

#include <stdio.h>
#include <string.h>

#define TWX_AUDIO_TEST_IMAGE_SIZE 4096u
#define TWX_AUDIO_TEST_CLOCKS 20000u

static int fail(const char *lane, const char *message)
{
    (void)fprintf(stderr, "AUDIO_OUTPUT_FAIL: %s: %s\n", lane, message);
    return 1;
}

static void build_image(uint8_t image[TWX_AUDIO_TEST_IMAGE_SIZE])
{
    /* A minimal authored 4 KiB image: NOPs with a reset vector at $F000. */
    memset(image, 0xEA, TWX_AUDIO_TEST_IMAGE_SIZE);
    /* $FFFC/$FFFD map to file offsets $FFC/$FFD in a 4 KiB image. */
    image[0xFFCu] = 0x00u;
    image[0xFFDu] = 0xF0u;
}

static twx_status make_machine(twx_machine **machine)
{
    uint8_t image[TWX_AUDIO_TEST_IMAGE_SIZE];
    twx_status status;

    status = twx_machine_create(TWX_PROFILE_NTSC_COLOR, machine);
    if (status != TWX_OK) {
        return status;
    }
    build_image(image);
    status = twx_machine_load_cartridge(*machine, TWX_CART_UNBANKED_4K,
                                        image, sizeof(image));
    if (status != TWX_OK) {
        twx_machine_destroy(*machine);
        *machine = NULL;
    }
    return status;
}

static twx_status advance_quiet(twx_machine *machine, uint64_t clocks)
{
    twx_input input = {0};
    twx_output_buffers output = {0};
    twx_advance_result result;

    output.samples = NULL;
    output.capacity_color_clocks = 0u;
    output.requested_channels = 0u;
    return twx_machine_advance(machine, &input, clocks, &output, &result);
}

/* Emitted (floor) sample count for one quiet advance at the given profile. The
 * floor is what push() actually emits (phase += step; emit when phase >=
 * denominator); the per-frame ceiling bounds live in src/audio_output.c and are
 * a different quantity. SIZE_MAX signals a setup failure.
 *
 * The image jumps to itself so a full-frame advance never runs off the 4 KiB
 * ROM into unmapped space and faults; a NOP sled would wrap after 4,096
 * instructions (24,576 color clocks), short of a 59,736-clock frame. */
static size_t emit_count(twx_profile_id profile, uint64_t clocks)
{
    uint8_t image[TWX_AUDIO_TEST_IMAGE_SIZE];
    twx_machine *machine = NULL;
    size_t count;

    memset(image, 0xEA, TWX_AUDIO_TEST_IMAGE_SIZE);
    /* JMP $F000 at the reset vector target; a self-loop keeps the guest alive. */
    image[0x000u] = 0x4Cu;
    image[0x001u] = 0x00u;
    image[0x002u] = 0xF0u;
    image[0xFFCu] = 0x00u;
    image[0xFFDu] = 0xF0u;
    if (twx_machine_create(profile, &machine) != TWX_OK ||
        twx_machine_load_cartridge(machine, TWX_CART_UNBANKED_4K, image,
                                   sizeof(image)) != TWX_OK ||
        advance_quiet(machine, clocks) != TWX_OK) {
        twx_machine_destroy(machine);
        return SIZE_MAX;
    }
    count = machine->audio_pcm_count;
    twx_machine_destroy(machine);
    return count;
}

static int accessor_before_advance(twx_machine *machine)
{
    int16_t buffer[TWX_AUDIO_PCM_CAPACITY];
    int16_t canary[TWX_AUDIO_PCM_CAPACITY];
    size_t written = 123u;
    twx_audio_output_info info;
    twx_status status;

    memset(buffer, 0x5A, sizeof(buffer));
    memcpy(canary, buffer, sizeof(buffer));
    if (twx_machine_audio_read(NULL, buffer, TWX_AUDIO_PCM_CAPACITY, &written,
                               NULL) != TWX_INVALID_ARGUMENT) {
        return fail("resampler", "null machine was accepted");
    }
    if (twx_machine_audio_read(machine, NULL, TWX_AUDIO_PCM_CAPACITY, &written,
                               NULL) != TWX_INVALID_ARGUMENT) {
        return fail("resampler", "null out was accepted");
    }
    if (twx_machine_audio_read(machine, buffer, TWX_AUDIO_PCM_CAPACITY, NULL,
                               NULL) != TWX_INVALID_ARGUMENT) {
        return fail("resampler", "null written was accepted");
    }
    written = 123u;
    status = twx_machine_audio_read(machine, buffer, TWX_AUDIO_PCM_CAPACITY,
                                    &written, &info);
    if (status != TWX_OK || written != 0u) {
        return fail("resampler", "pre-advance read was not empty TWX_OK");
    }
    if (memcmp(buffer, canary, sizeof(buffer)) != 0) {
        return fail("resampler", "pre-advance read touched the buffer");
    }
    return 0;
}

static int accessor_after_advance(twx_machine *machine)
{
    int16_t buffer[TWX_AUDIO_PCM_CAPACITY];
    int16_t canary[TWX_AUDIO_PCM_CAPACITY];
    size_t written = 0u;
    twx_audio_output_info info;
    twx_status status;
    const size_t count = machine->audio_pcm_count;

    if (count == 0u) {
        return fail("resampler", "the advance produced no samples");
    }
    memset(buffer, 0x5A, sizeof(buffer));
    memcpy(canary, buffer, sizeof(buffer));
    status = twx_machine_audio_read(machine, buffer, count - 1u, &written,
                                    &info);
    if (status != TWX_OUTPUT_TOO_SMALL || written != 0u) {
        return fail("resampler", "a short capacity was not refused cleanly");
    }
    if (memcmp(buffer, canary, sizeof(buffer)) != 0) {
        return fail("resampler", "a refused read touched the buffer");
    }

    status = twx_machine_audio_read(machine, buffer, TWX_AUDIO_PCM_CAPACITY,
                                    &written, NULL);
    if (status != TWX_OK || written != count) {
        return fail("resampler", "the accessor count disagreed");
    }
    if (memcmp(buffer, machine->audio_pcm,
               count * sizeof(int16_t)) != 0) {
        return fail("resampler", "the accessor copied the wrong prefix");
    }

    written = 0u;
    status = twx_machine_audio_read(machine, buffer, TWX_AUDIO_PCM_CAPACITY,
                                    &written, &info);
    if (status != TWX_OK || written != count) {
        return fail("resampler", "the second accessor read disagreed");
    }
    if (info.preclamp_peak != machine->audio_output.preclamp_peak ||
        info.preclamp_clip_count !=
            machine->audio_output.preclamp_clip_count) {
        return fail("resampler", "the accessor counters disagreed");
    }
    if (machine->audio_pcm_count != count) {
        return fail("resampler", "the accessor advanced the stage");
    }
    return 0;
}

static int run_resampler(void)
{
    twx_machine *machine = NULL;
    twx_status status;
    const size_t expected =
        (size_t)((TWX_AUDIO_TEST_CLOCKS * (uint64_t)TWX_AUDIO_RESAMPLE_STEP) /
                 TWX_AUDIO_RESAMPLE_DENOMINATOR);
    size_t i;
    int nonzero = 0;

    status = make_machine(&machine);
    if (status != TWX_OK) {
        return fail("resampler", "machine setup failed");
    }
    /* AUDC0=4, AUDF0=31, AUDV0=15 through the documented TIA path. */
    twx_tia_write(machine, 0x15u, 4u);
    twx_tia_write(machine, 0x17u, 31u);
    twx_tia_write(machine, 0x19u, 15u);

    if (accessor_before_advance(machine) != 0) {
        twx_machine_destroy(machine);
        return 1;
    }
    status = advance_quiet(machine, TWX_AUDIO_TEST_CLOCKS);
    if (status != TWX_OK) {
        twx_machine_destroy(machine);
        return fail("resampler", "zero-channel advance refused");
    }
    if (machine->audio_pcm_count != expected) {
        (void)printf("# expected=%zu actual=%zu\n", expected,
                     machine->audio_pcm_count);
        twx_machine_destroy(machine);
        return fail("resampler", "sample count disagreed with the rational rate");
    }
    for (i = 0u; i < machine->audio_pcm_count; ++i) {
        if (machine->audio_pcm[i] != 0) {
            nonzero = 1;
            break;
        }
    }
    if (!nonzero) {
        twx_machine_destroy(machine);
        return fail("resampler", "the int16 stream was all zero");
    }
    if (machine->audio_output.resample_phase == 0u) {
        twx_machine_destroy(machine);
        return fail("resampler", "the persistent phase did not move");
    }
    if (accessor_after_advance(machine) != 0) {
        twx_machine_destroy(machine);
        return 1;
    }
    {
        const size_t final_samples = machine->audio_pcm_count;
        const unsigned final_phase =
            (unsigned)machine->audio_output.resample_phase;

        twx_machine_destroy(machine);

        /* The documented must-have: a 4096-color-clock advance reports exactly
         * 54 samples through the accessor (floor(4096*528000/39375000)). */
        {
            twx_machine *short_machine = NULL;
            int16_t pcm[TWX_AUDIO_PCM_CAPACITY];
            size_t written = 0u;

            if (make_machine(&short_machine) != TWX_OK) {
                return fail("resampler", "4096-clock machine setup failed");
            }
            twx_tia_write(short_machine, 0x15u, 4u);
            twx_tia_write(short_machine, 0x17u, 31u);
            twx_tia_write(short_machine, 0x19u, 15u);
            if (advance_quiet(short_machine, 4096u) != TWX_OK ||
                twx_machine_audio_read(short_machine, pcm,
                                       TWX_AUDIO_PCM_CAPACITY, &written,
                                       NULL) != TWX_OK ||
                written != 54u) {
                (void)printf("# written=%zu\n", written);
                twx_machine_destroy(short_machine);
                return fail("resampler", "the 4096-clock count was not 54");
            }
            twx_machine_destroy(short_machine);
        }

        /* Per-profile proof at one 262-line frame (262 x 228 = 59,736 clocks):
         * the emitted floor is PAL 808 and NTSC 801. The PAL pair is exactly
         * 48 kHz, while NTSC's denominator is not eleven times its clock. The
         * NTSC count matches the frozen audio-probe floor. */
        {
            const size_t pal_count =
                emit_count(TWX_PROFILE_PAL_COLOR, 59736u);
            const size_t ntsc_count =
                emit_count(TWX_PROFILE_NTSC_COLOR, 59736u);

            if (pal_count != 808u || ntsc_count != 801u) {
                (void)printf("# pal=%zu ntsc=%zu\n", pal_count, ntsc_count);
                return fail("resampler",
                            "the 262-line floor counts were not PAL 808 / "
                            "NTSC 801");
            }
        }

        (void)printf("AUDIO_OUTPUT_RESAMPLER_PASS: samples=%zu phase=%u\n",
                     final_samples, final_phase);
    }
    return 0;
}

static void digest_hex(const uint8_t digest[32], char out[65])
{
    static const char digits[] = "0123456789abcdef";
    size_t i;

    for (i = 0u; i < 32u; ++i) {
        out[2u * i] = digits[digest[i] >> 4u];
        out[2u * i + 1u] = digits[digest[i] & 0x0fu];
    }
    out[64] = '\0';
}

static int run_coefficients(void)
{
    static const uint32_t phases[] = { 0u, 1u, 12345u, 19687500u, 39374999u };
    static const char fingerprint[] =
        "8fdfc75effc7565eff4996b71ad966f4c0d327909ede230d052dc58bc239d66e";
    const int32_t *kernel = twx_audio_output_kernel_data();
    uint8_t bytes[TWX_AUDIO_RESAMPLE_PHASES * TWX_AUDIO_RESAMPLE_TAPS * 4u];
    uint8_t digest[32];
    char hex[65];
    size_t position = 0u;
    unsigned p;
    unsigned j;
    unsigned k;

    for (p = 0u; p < TWX_AUDIO_RESAMPLE_PHASES; ++p) {
        int64_t sum = 0;

        for (j = 0u; j < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
            sum += kernel[p * TWX_AUDIO_RESAMPLE_TAPS + j];
        }
        if (sum != INT64_C(8388608)) {
            (void)printf("# kernel row=%u sum=%lld\n", p, (long long)sum);
            return fail("coefficients", "a kernel row did not sum to Q23");
        }
    }
    for (k = 0u; k < (unsigned)(sizeof(phases) / sizeof(phases[0])); ++k) {
        int32_t row[TWX_AUDIO_RESAMPLE_TAPS];
        int64_t sum = 0;

        twx_audio_output_row(phases[k], TWX_AUDIO_RESAMPLE_DENOMINATOR, row);
        for (j = 0u; j < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
            sum += row[j];
        }
        if (sum != INT64_C(8388608)) {
            (void)printf("# runtime phase=%u sum=%lld\n",
                         (unsigned)phases[k], (long long)sum);
            return fail("coefficients", "a runtime row did not sum to Q23");
        }
    }
    for (p = 0u; p < TWX_AUDIO_RESAMPLE_PHASES; ++p) {
        for (j = 0u; j < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
            const uint32_t value =
                (uint32_t)kernel[p * TWX_AUDIO_RESAMPLE_TAPS + j];
            bytes[position++] = (uint8_t)(value & 0xffu);
            bytes[position++] = (uint8_t)((value >> 8u) & 0xffu);
            bytes[position++] = (uint8_t)((value >> 16u) & 0xffu);
            bytes[position++] = (uint8_t)((value >> 24u) & 0xffu);
        }
    }
    twx_sha256(bytes, sizeof(bytes), digest);
    digest_hex(digest, hex);
    if (strcmp(hex, fingerprint) != 0) {
        (void)printf("# digest=%s\n", hex);
        return fail("coefficients", "the frozen table fingerprint changed");
    }
    (void)printf("AUDIO_OUTPUT_COEFFICIENTS_PASS: rows=%u digest=%s\n",
                 (unsigned)TWX_AUDIO_RESAMPLE_PHASES, hex);
    return 0;
}

static uint32_t authored_level(unsigned clock)
{
    return (uint32_t)((clock * 13u) % 31u);
}

static int same_stage_state(const twx_machine *a, const twx_machine *b)
{
    unsigned j;

    if (a->audio_output.resample_phase != b->audio_output.resample_phase ||
        a->audio_output.dc_previous_input !=
            b->audio_output.dc_previous_input ||
        a->audio_output.dc_previous_output !=
            b->audio_output.dc_previous_output ||
        a->audio_output.preclamp_peak != b->audio_output.preclamp_peak ||
        a->audio_output.preclamp_clip_count !=
            b->audio_output.preclamp_clip_count) {
        return 0;
    }
    for (j = 0u; j < TWX_AUDIO_RESAMPLE_TAPS; ++j) {
        if (a->audio_output.filter_history[j] !=
            b->audio_output.filter_history[j]) {
            return 0;
        }
    }
    return 1;
}

static int run_continuity(void)
{
    twx_machine *whole = NULL;
    twx_machine *split = NULL;
    int16_t pcm_whole[TWX_AUDIO_PCM_CAPACITY];
    int16_t pcm_split[TWX_AUDIO_PCM_CAPACITY];
    size_t whole_count = 0u;
    size_t split_first = 0u;
    size_t split_second = 0u;
    twx_status status;
    unsigned clock;

    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &whole) != TWX_OK ||
        twx_machine_create(TWX_PROFILE_NTSC_COLOR, &split) != TWX_OK) {
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        return fail("continuity", "machine setup failed");
    }

    for (clock = 0u; clock < 4096u; ++clock) {
        twx_audio_output_push(whole, authored_level(clock));
    }
    status = twx_machine_audio_read(whole, pcm_whole, TWX_AUDIO_PCM_CAPACITY,
                                    &whole_count, NULL);
    if (status != TWX_OK || whole_count == 0u) {
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        return fail("continuity", "the whole run produced no PCM");
    }

    for (clock = 0u; clock < 2048u; ++clock) {
        twx_audio_output_push(split, authored_level(clock));
    }
    status = twx_machine_audio_read(split, pcm_split, TWX_AUDIO_PCM_CAPACITY,
                                    &split_first, NULL);
    if (status != TWX_OK) {
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        return fail("continuity", "the split first read refused");
    }
    /* Only the per-call scratch is reset between chunks. */
    split->audio_pcm_count = 0u;
    for (clock = 2048u; clock < 4096u; ++clock) {
        twx_audio_output_push(split, authored_level(clock));
    }
    status = twx_machine_audio_read(
        split, pcm_split + split_first,
        TWX_AUDIO_PCM_CAPACITY - split_first, &split_second, NULL);
    if (status != TWX_OK) {
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        return fail("continuity", "the split second read refused");
    }

    if (split_first + split_second != whole_count) {
        (void)printf("# whole=%zu split=%zu\n", whole_count,
                     split_first + split_second);
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        return fail("continuity", "the split sample count disagreed");
    }
    if (memcmp(pcm_whole, pcm_split,
               whole_count * sizeof(int16_t)) != 0) {
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        return fail("continuity", "split PCM was not byte-identical");
    }
    if (!same_stage_state(whole, split)) {
        twx_machine_destroy(whole);
        twx_machine_destroy(split);
        return fail("continuity", "the persistent stage state diverged");
    }

    (void)printf("AUDIO_OUTPUT_CONTINUITY_PASS: samples=%zu\n", whole_count);
    twx_machine_destroy(whole);
    twx_machine_destroy(split);
    return 0;
}

static int run_blocker(void)
{
    twx_machine *machine = NULL;
    int16_t pcm[TWX_AUDIO_PCM_CAPACITY];
    size_t count = 0u;
    size_t i;
    unsigned clock;
    unsigned previous_magnitude;
    unsigned first_magnitude;

    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        return fail("blocker", "machine setup failed");
    }
    for (clock = 0u; clock < 8192u; ++clock) {
        twx_audio_output_push(machine, 15u);
    }
    /* Collect only the post-input window; persistent state is untouched. */
    machine->audio_pcm_count = 0u;
    for (clock = 0u; clock < 4096u; ++clock) {
        twx_audio_output_push(machine, 0u);
    }
    if (twx_machine_audio_read(machine, pcm, TWX_AUDIO_PCM_CAPACITY, &count,
                               NULL) != TWX_OK ||
        count < 32u) {
        twx_machine_destroy(machine);
        return fail("blocker", "the post-input window was too short");
    }

    /* The 16-tap transition completes within 16 emitted samples; from there
     * the DC blocker's absolute output must not increase. */
    first_magnitude = (unsigned)(pcm[20] < 0 ? -(int)pcm[20] : pcm[20]);
    if (first_magnitude == 0u) {
        twx_machine_destroy(machine);
        return fail("blocker", "the post-input output was already zero");
    }
    previous_magnitude = first_magnitude;
    for (i = 21u; i < count; ++i) {
        const unsigned magnitude =
            (unsigned)(pcm[i] < 0 ? -(int)pcm[i] : pcm[i]);
        if (magnitude > previous_magnitude) {
            (void)printf("# index=%zu magnitude=%u previous=%u\n", i,
                         magnitude, previous_magnitude);
            twx_machine_destroy(machine);
            return fail("blocker", "the post-input output did not decay");
        }
        previous_magnitude = magnitude;
    }
    if (previous_magnitude >= first_magnitude) {
        twx_machine_destroy(machine);
        return fail("blocker", "the post-input output never decreased");
    }

    (void)printf("AUDIO_OUTPUT_BLOCKER_PASS: first=%u last=%u\n",
                 first_magnitude, previous_magnitude);
    twx_machine_destroy(machine);
    return 0;
}

static int run_clip_control(void)
{
    twx_machine *machine = NULL;
    int16_t pcm[TWX_AUDIO_PCM_CAPACITY];
    size_t count = 0u;
    twx_audio_output_info info;
    unsigned clock;

    if (twx_machine_create(TWX_PROFILE_NTSC_COLOR, &machine) != TWX_OK) {
        return fail("clip-control", "machine setup failed");
    }
    for (clock = 0u; clock < 4096u; ++clock) {
        twx_audio_output_push(machine, 60u);
    }
    if (twx_machine_audio_read(machine, pcm, TWX_AUDIO_PCM_CAPACITY, &count,
                               &info) != TWX_OK ||
        count == 0u) {
        twx_machine_destroy(machine);
        return fail("clip-control", "the synthetic level emitted no PCM");
    }
    if (info.preclamp_peak <= 32767u) {
        twx_machine_destroy(machine);
        return fail("clip-control", "the pre-clamp peak did not exceed int16");
    }
    if (info.preclamp_clip_count == 0u) {
        twx_machine_destroy(machine);
        return fail("clip-control", "the clip counter did not move");
    }

    (void)printf("AUDIO_OUTPUT_CLIP_CONTROL_PASS: peak=%u clips=%u\n",
                 (unsigned)info.preclamp_peak,
                 (unsigned)info.preclamp_clip_count);
    twx_machine_destroy(machine);
    return 0;
}

int main(int argc, char **argv)
{
    const char *lane = argc == 2 ? argv[1] : "resampler";

    if (strcmp(lane, "resampler") == 0) {
        return run_resampler();
    }
    if (strcmp(lane, "coefficients") == 0) {
        return run_coefficients();
    }
    if (strcmp(lane, "continuity") == 0) {
        return run_continuity();
    }
    if (strcmp(lane, "blocker") == 0) {
        return run_blocker();
    }
    if (strcmp(lane, "clip-control") == 0) {
        return run_clip_control();
    }
    (void)fprintf(stderr,
                  "usage: %s [resampler|coefficients|continuity|blocker|"
                  "clip-control]\n",
                  argv[0]);
    return 2;
}
