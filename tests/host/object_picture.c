#include "app.h"
#include "host.h"
#include "video.h"
#include "tia_object_probe_video_expectations.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL.h>

/* The production presentation lane numbers its first complete published frame
 * 0. The expectation header names that same first published frame as the
 * anchor, so the generation counter must reach anchor + 1 before the front
 * image holds the anchor picture. */
#define PICTURE_ANCHOR_GENERATION (TWX_OBJECT_PROBE_VIDEO_ANCHOR_FRAME + 1u)
#define PICTURE_CROP_PIXELS \
    (TWX_OBJECT_PROBE_VIDEO_CROP_WIDTH * TWX_OBJECT_PROBE_VIDEO_CROP_HEIGHT)
#define PICTURE_MAX_ADVANCE_TURNS 128u

/* The wrong-pixel control flips exactly this one literal expectation sample.
 * The coordinate is authored here and never taken from a captured image. */
#define PICTURE_WRONG_PIXEL_X 74u
#define PICTURE_WRONG_PIXEL_Y 35u

_Static_assert(PICTURE_ANCHOR_GENERATION == 1u,
               "the anchor is the first published frame");
_Static_assert(PICTURE_WRONG_PIXEL_X < TWX_OBJECT_PROBE_VIDEO_CROP_WIDTH &&
                   PICTURE_WRONG_PIXEL_Y < TWX_OBJECT_PROBE_VIDEO_CROP_HEIGHT,
               "the control sample must lie inside the literal crop");

typedef enum picture_control {
    PICTURE_CONTROL_NONE = 0,
    PICTURE_CONTROL_WRONG_PIXEL,
    PICTURE_CONTROL_MISSING_READBACK,
    PICTURE_CONTROL_STALE_FRAME
} picture_control;

/* The receipt's controls=<n> field is derived from the executable control
 * list, never typed as a constant. Each entry binds a control name to its
 * enum value, so name lookup is independent of table order. */
typedef struct picture_control_name {
    const char *name;
    picture_control control;
} picture_control_name;

static const picture_control_name picture_control_names[] = {
    {"wrong-pixel", PICTURE_CONTROL_WRONG_PIXEL},
    {"missing-readback", PICTURE_CONTROL_MISSING_READBACK},
    {"stale-frame", PICTURE_CONTROL_STALE_FRAME}
};
#define PICTURE_NAMED_CONTROLS \
    (sizeof(picture_control_names) / sizeof(picture_control_names[0]))

_Static_assert(PICTURE_NAMED_CONTROLS ==
                   (size_t)(PICTURE_CONTROL_STALE_FRAME - PICTURE_CONTROL_NONE),
               "every control enum value needs a named table entry");

typedef enum checkpoint_result {
    CHECKPOINT_OK = 0,
    CHECKPOINT_STALE,
    CHECKPOINT_MISSING,
    CHECKPOINT_MISMATCH,
    CHECKPOINT_FAILURE
} checkpoint_result;

typedef struct picture_run {
    twx_host host;
    twx_app app;
    uint64_t last_presented_generation;
    uint64_t readbacks;
    picture_control control;
    bool app_attempted;
    bool host_open;
} picture_run;

static uint64_t real_presents;

static bool observed_present(SDL_Renderer *renderer)
{
    if (!SDL_RenderPresent(renderer)) return false;
    ++real_presents;
    return true;
}

static int fail(const char *kind, const char *format, ...)
{
    va_list args;
    (void)fprintf(stderr, "%s: ", kind);
    va_start(args, format);
    (void)vfprintf(stderr, format, args);
    va_end(args);
    (void)fputc('\n', stderr);
    return 1;
}

/* The production app only ever receives dummy video/audio. Re-check the
 * selected drivers, the hidden window and the software renderer before the
 * first advance so a real desktop backend can never substitute itself. */
static int assert_production_backend(picture_run *run)
{
    const char *video = SDL_GetCurrentVideoDriver();
    const char *audio = SDL_GetCurrentAudioDriver();
    const char *renderer;

    if (video == NULL || audio == NULL ||
        strcmp(video, "dummy") != 0 || strcmp(audio, "dummy") != 0) {
        return fail("MISSING_OUTPUT", "dummy driver assertion");
    }
    if (run->app.video.window == NULL ||
        (SDL_GetWindowFlags(run->app.video.window) & SDL_WINDOW_HIDDEN) == 0) {
        return fail("MISSING_OUTPUT", "dummy driver assertion");
    }
    renderer = run->app.video.renderer != NULL
        ? SDL_GetRendererName(run->app.video.renderer) : NULL;
    if (renderer == NULL || strcmp(renderer, "software") != 0) {
        return fail("MISSING_OUTPUT", "dummy driver assertion");
    }
    return 0;
}

/* The comparison coordinates are exactly the literal header's source runs.
 * Requiring contiguous coverage of the whole crop rejects a truncated or
 * captured expectation table before any SDL output is observed. */
static int verify_literal_rows(void)
{
    const size_t count = sizeof(twx_object_probe_video_row) /
        sizeof(twx_object_probe_video_row[0]);
    unsigned next = 0u;
    size_t index;

    for (index = 0u; index < count; ++index) {
        if (twx_object_probe_video_row[index].first_x != next ||
            twx_object_probe_video_row[index].last_x <
                twx_object_probe_video_row[index].first_x) {
            return fail("HARNESS_FAILURE",
                        "literal expectation rows are not contiguous");
        }
        next = (unsigned)twx_object_probe_video_row[index].last_x + 1u;
    }
    if (next != TWX_OBJECT_PROBE_VIDEO_CROP_WIDTH) {
        return fail("HARNESS_FAILURE",
                    "literal expectation rows do not cover the crop");
    }
    return 0;
}

/* Reads the physical backbuffer before SDL_RenderPresent invalidates it. The
 * expected rows are literal source/model-derived values from the independent
 * header; no emulator or readback output is ever copied into the expectation. */
static int compare_picture(picture_run *run, bool flip_one)
{
    SDL_FRect area;
    SDL_Surface *surface;
    bool restored;
    unsigned y;
    size_t run_index;

    int logical_w = 0, logical_h = 0;
    SDL_RendererLogicalPresentation logical_mode = SDL_LOGICAL_PRESENTATION_DISABLED;
    if (!SDL_GetRenderLogicalPresentation(run->app.video.renderer, &logical_w,
            &logical_h, &logical_mode) ||
        !SDL_GetRenderLogicalPresentationRect(run->app.video.renderer, &area) ||
        !isfinite(area.x) || !isfinite(area.y) ||
        !isfinite(area.w) || !isfinite(area.h) ||
        area.w <= 0.0f || area.h <= 0.0f) {
        return fail("MISSING_OUTPUT",
                    "software renderer did not report a logical content rectangle");
    }
    if (!SDL_SetRenderLogicalPresentation(run->app.video.renderer, 640, 480,
            SDL_LOGICAL_PRESENTATION_DISABLED)) {
        return fail("MISSING_OUTPUT",
                    "software renderer could not expose the full target for readback");
    }
    surface = SDL_RenderReadPixels(run->app.video.renderer, NULL);
    restored = SDL_SetRenderLogicalPresentation(run->app.video.renderer,
        logical_w, logical_h, logical_mode);
    if (surface == NULL || !restored) {
        if (surface != NULL) SDL_DestroySurface(surface);
        return fail("MISSING_OUTPUT",
                    "software renderer readback or logical-presentation restore failed");
    }
    if (area.x < 0.0f || area.y < 0.0f ||
        area.x + area.w > (float)surface->w + 1.0f ||
        area.y + area.h > (float)surface->h + 1.0f) {
        SDL_DestroySurface(surface);
        return fail("PICTURE_MISMATCH",
                    "logical content rectangle lies outside the physical readback surface");
    }
    for (y = 0u; y < TWX_OBJECT_PROBE_VIDEO_CROP_HEIGHT; ++y) {
        for (run_index = 0u;
             run_index < sizeof(twx_object_probe_video_row) /
                 sizeof(twx_object_probe_video_row[0]);
             ++run_index) {
            const twx_object_probe_video_run *row =
                &twx_object_probe_video_row[run_index];
            unsigned x;
            for (x = row->first_x; x <= row->last_x; ++x) {
                const float center_x = area.x + area.w * ((float)x + 0.5f) /
                    (float)TWX_OBJECT_PROBE_VIDEO_CROP_WIDTH;
                const float center_y = area.y + area.h * ((float)y + 0.5f) /
                    (float)TWX_OBJECT_PROBE_VIDEO_CROP_HEIGHT;
                const int sample_x = (int)floorf(center_x);
                const int sample_y = (int)floorf(center_y);
                Uint8 red, green, blue, alpha;
                uint32_t expected = row->argb;
                uint32_t actual;

                if (flip_one && x == PICTURE_WRONG_PIXEL_X &&
                    y == PICTURE_WRONG_PIXEL_Y) {
                    expected ^= 1u;
                }
                if (center_x < area.x || center_x >= area.x + area.w ||
                    center_y < area.y || center_y >= area.y + area.h ||
                    sample_x < 0 || sample_x >= surface->w ||
                    sample_y < 0 || sample_y >= surface->h) {
                    SDL_DestroySurface(surface);
                    return fail("PICTURE_MISMATCH",
                                "logical content sample lies outside the readback surface at source pixel (%u,%u)",
                                x, y);
                }
                if (!SDL_ReadSurfacePixel(surface, sample_x, sample_y,
                        &red, &green, &blue, &alpha)) {
                    SDL_DestroySurface(surface);
                    return fail("PICTURE_MISMATCH",
                                "could not read logical content sample at source pixel (%u,%u)",
                                x, y);
                }
                actual = ((uint32_t)alpha << 24) | ((uint32_t)red << 16) |
                    ((uint32_t)green << 8) | blue;
                if (actual != expected || alpha != 255u) {
                    SDL_DestroySurface(surface);
                    if (flip_one && x == PICTURE_WRONG_PIXEL_X &&
                        y == PICTURE_WRONG_PIXEL_Y) {
                        return 2;
                    }
                    return fail("PICTURE_MISMATCH",
                                "fresh full-crop readback differs at source pixel (%u,%u)",
                                x, y);
                }
            }
        }
    }
    SDL_DestroySurface(surface);
    ++run->readbacks;
    return 0;
}

static checkpoint_result publish_checkpoint(picture_run *run, bool skip)
{
    const uint64_t generation = run->host.presentation.frames;
    const uint64_t reads = run->readbacks;
    const uint64_t presents = real_presents;

    /* Exactly one new complete frame per checkpoint. A repeated, skipped or
     * jumped generation is not a fresh publication. */
    if (generation != run->last_presented_generation + 1u) {
        return CHECKPOINT_STALE;
    }
    if (!skip) {
        if (!twx_video_draw(&run->app.video, &run->host.presentation)) {
            return CHECKPOINT_FAILURE;
        }
        if (compare_picture(run, false) != 0) {
            return CHECKPOINT_MISMATCH;
        }
        if (!twx_video_present(&run->app.video)) {
            return CHECKPOINT_FAILURE;
        }
    }
    if (run->readbacks != reads + 1u || real_presents != presents + 1u) {
        return CHECKPOINT_MISSING;
    }
    run->last_presented_generation = generation;
    return CHECKPOINT_OK;
}

static int report_checkpoint(checkpoint_result result)
{
    switch (result) {
    case CHECKPOINT_STALE:
        return fail("STATE_MISMATCH", "stale publication");
    case CHECKPOINT_MISSING:
        return fail("MISSING_OUTPUT", "no fresh readback and present");
    case CHECKPOINT_MISMATCH:
        return 1; /* compare_picture already named the exact source pixel. */
    case CHECKPOINT_OK:
        return 0;
    case CHECKPOINT_FAILURE:
    default:
        return fail("MISSING_OUTPUT", "production draw/present path failed");
    }
}

static int advance_to_generation(picture_run *run, uint64_t generation)
{
    unsigned turns = 0u;

    while (run->host.presentation.frames < generation) {
        if (turns++ >= PICTURE_MAX_ADVANCE_TURNS) {
            return fail("NO_PROGRESS",
                        "bounded advance did not reach the requested frame");
        }
        /* Fixed synthetic input: every control released for the whole run. */
        memset(&run->host.input, 0, sizeof run->host.input);
        if (!twx_host_advance(&run->host, TWX_HOST_CHUNK)) {
            return fail("GUEST_STOP", "production host advance stopped");
        }
    }
    if (run->host.presentation.frames != generation) {
        return fail("STATE_MISMATCH", "stale publication");
    }
    return 0;
}

static int advance_to_anchor(picture_run *run)
{
    return advance_to_generation(run, PICTURE_ANCHOR_GENERATION);
}

static int close_run(picture_run *run, int rc)
{
    if (run->app_attempted) {
        if (run->app.audio != NULL &&
            !twx_app_audio_stop(&run->app, &run->host)) {
            (void)fail("HARNESS_FAILURE",
                       "submitted PCM stream did not stop cleanly");
            rc = 2;
        }
        if (!twx_app_close(&run->app)) {
            (void)fail("HARNESS_FAILURE",
                       "SDL audio/video resources did not close cleanly");
            rc = 2;
        }
    }
    if (run->host_open) twx_host_close(&run->host);
    if (SDL_WasInit(0) != 0u) {
        (void)fail("HARNESS_FAILURE",
                   "SDL remained initialized after app close");
        SDL_Quit();
        rc = 2;
    }
    return rc;
}

int main(int argc, char **argv)
{
    picture_run run = {0};
    twx_app_ops operations;
    const char *control = NULL;
    size_t control_index;
    int rc;

    if (argc == 4 && strcmp(argv[2], "--control") == 0) {
        control = argv[3];
    } else if (argc != 2) {
        return fail("HARNESS_FAILURE",
                    "usage: twx_sdl3_object_picture <object-probe image> "
                    "[--control NAME]");
    }
    if (control != NULL) {
        for (control_index = 0u; control_index < PICTURE_NAMED_CONTROLS;
             ++control_index) {
            if (strcmp(control, picture_control_names[control_index].name) ==
                0) {
                break;
            }
        }
        if (control_index == PICTURE_NAMED_CONTROLS) {
            return fail("HARNESS_FAILURE", "unknown control");
        }
        run.control = picture_control_names[control_index].control;
    }
    if (verify_literal_rows() != 0) {
        return 1;
    }
    if (SDL_setenv_unsafe("SDL_VIDEO_DRIVER", "dummy", 1) != 0 ||
        SDL_setenv_unsafe("SDL_AUDIO_DRIVER", "dummy", 1) != 0) {
        return fail("MISSING_OUTPUT", "dummy driver assertion");
    }
    operations = twx_app_defaults();
    operations.video.present = observed_present;
    run.app_attempted = true;
    if (!twx_app_open(&run.app, true, "dummy", "dummy", &operations)) {
        rc = fail("MISSING_OUTPUT",
                  "hidden dummy software renderer and audio stream did not open");
        return close_run(&run, rc);
    }
    if (!twx_host_open(&run.host, argv[1], TWX_CART_UNBANKED_4K)) {
        rc = fail("CONTENT_INPUT_FAILURE",
                  "bounded ROM loader refused the object-probe image");
        return close_run(&run, rc);
    }
    run.host_open = true;
    if (assert_production_backend(&run) != 0) {
        return close_run(&run, 1);
    }
    if (advance_to_anchor(&run) != 0) {
        return close_run(&run, 1);
    }
    {
        const checkpoint_result result = publish_checkpoint(&run, false);
        if (result != CHECKPOINT_OK) {
            return close_run(&run, report_checkpoint(result));
        }
    }
    if (run.control == PICTURE_CONTROL_NONE) {
        rc = close_run(&run, 0);
        if (rc == 0) {
            (void)printf("SDL3_OBJECT_PICTURE_PASS: frame=%u pixels=%u controls=%u "
                         "synthetic input software picture\n",
                         (unsigned)TWX_OBJECT_PROBE_VIDEO_ANCHOR_FRAME,
                         (unsigned)PICTURE_CROP_PIXELS,
                         (unsigned)PICTURE_NAMED_CONTROLS);
        }
        return rc;
    }
    if (run.control == PICTURE_CONTROL_WRONG_PIXEL) {
        if (!twx_video_draw(&run.app.video, &run.host.presentation)) {
            rc = fail("MISSING_OUTPUT", "production draw path failed");
            return close_run(&run, rc);
        }
        if (compare_picture(&run, true) != 2) {
            rc = fail("HARNESS_FAILURE",
                      "wrong-pixel control did not reject the flipped sample");
            return close_run(&run, rc);
        }
        rc = close_run(&run, 0);
        if (rc == 0) {
            (void)printf("SDL3_OBJECT_PICTURE_WRONG_PIXEL_PASS: PICTURE_MISMATCH: "
                         "source pixel (%u,%u)\n",
                         (unsigned)PICTURE_WRONG_PIXEL_X,
                         (unsigned)PICTURE_WRONG_PIXEL_Y);
        }
        return rc;
    }
    if (run.control == PICTURE_CONTROL_MISSING_READBACK) {
        checkpoint_result result;
        if (advance_to_generation(&run,
                run.last_presented_generation + 1u) != 0) {
            return close_run(&run, 1);
        }
        result = publish_checkpoint(&run, true);
        if (result != CHECKPOINT_MISSING) {
            rc = fail("HARNESS_FAILURE",
                      "missing-readback control produced a different diagnostic");
            return close_run(&run, rc);
        }
        rc = close_run(&run, 0);
        if (rc == 0) {
            (void)printf("SDL3_OBJECT_PICTURE_MISSING_READBACK_PASS: MISSING_OUTPUT: "
                         "no fresh readback and present\n");
        }
        return rc;
    }
    /* PICTURE_CONTROL_STALE_FRAME: re-publish the already presented generation
     * without advancing; publish_checkpoint must reject it as stale. */
    {
        const checkpoint_result result = publish_checkpoint(&run, false);
        if (result != CHECKPOINT_STALE) {
            rc = fail("HARNESS_FAILURE",
                      "stale-frame control produced a different diagnostic");
            return close_run(&run, rc);
        }
    }
    rc = close_run(&run, 0);
    if (rc == 0) {
        (void)printf("SDL3_OBJECT_PICTURE_STALE_FRAME_PASS: STATE_MISMATCH: "
                     "stale publication\n");
    }
    return rc;
}
