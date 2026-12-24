#include "internal/twx_internal.h"

/* Phase 57: the single statement of profile identity. One static const row per
 * profile carries the public record, the snapshot wire value, the capability
 * flags, the audio resample pair and the timing domain. The row table is built
 * from a file-local list; the _Static_assert below ties its length to
 * TWX_PROFILE_ROW_TABLE_LENGTH (derived from the public TWX_PROFILE_LIST), so
 * appending an enumerator without a row cannot compile, and adding a row
 * without an enumerator cannot either. */

static const twx_profile_info ntsc_diagnostic_profile = {
    TWX_PROFILE_NTSC_DIAGNOSTIC,
    "2600-ntsc-linear4k-joystick-p0",
    3u,
    1u,
    TWX_MAX_ADVANCE_COLOR_CLOCKS,
    "NTSC TIA color-clock model; cartridge board is selected separately by "
    "load_cartridge; both profiles run the "
    "documented 16-control TIA audio generator; "
    "this profile's verified claim is mode 4 plus silent mode 0",
    "228 clocks per line; 68 blank and 160 picture clocks; raw seven-bit "
    "background color code with separate HBLANK, VBLANK, and VSYNC flags",
    "Counts a VSYNC falling edge only after at least three complete lines "
    "were high; does not require a fixed frame length",
    "P0 directions are active-low on SWCHA D7-D4; P0 fire is INPT4 D7 when "
    "VBLANK D6 latching is disabled; P1 is disconnected; active-low guest "
    "Reset/Select are SWCHB D0/D1; other console switch lines are seeded high",
    "A=X=Y=00, P=24, SP=00 before seven reset bus cycles; reset leaves "
    "SP=FD, clears 128-byte RIOT RAM, RIOT port latches/DDRs, and TIA "
    "registers, and starts guest time and CPU divider at zero; zeroed seeds "
    "are deterministic emulator policy, not physical power-on claims"
};

static const twx_profile_info ntsc_color_profile = {
    TWX_PROFILE_NTSC_COLOR,
    "2600-ntsc-color-joystick-p0",
    3u,
    1u,
    TWX_MAX_ADVANCE_COLOR_CLOCKS,
    "NTSC TIA color-clock model; cartridge board is selected separately by "
    "load_cartridge; both profiles run the "
    "documented 16-control TIA audio generator; legacy poly4/poly9 seeds "
    "remain deterministic compatibility state",
    "228 clocks per line; 68 blank and 160 picture clocks; raw seven-bit "
    "winning playfield/player/background compositor color code with separate "
    "HBLANK, VBLANK, and VSYNC flags",
    "Counts a VSYNC falling edge after three consecutive VSYNC-high h=0 "
    "samples within one uninterrupted pulse; does not require a fixed frame "
    "length",
    "P0 directions are active-low on SWCHA D7-D4; P0 fire is INPT4 D7 when "
    "VBLANK D6 latching is disabled; P1 is disconnected; active-low guest "
    "Reset/Select are SWCHB D0/D1; other console switch lines are seeded high",
    "A=X=Y=00, P=24, SP=00 before seven reset bus cycles; reset leaves "
    "SP=FD, clears 128-byte RIOT RAM, RIOT port latches/DDRs, and TIA "
    "registers, and starts guest time and CPU divider at zero; zeroed seeds "
    "are deterministic emulator policy, not physical power-on claims"
};

/* PAL is a Color-class identity: it shares the full object/colour path. Its
 * frame_observer prose describes the Color observer (three VSYNC-high h=0
 * samples within one pulse), not the thin whole-line Diagnostic observer, and
 * its raw_video prose defers line and crop geometry to the shared presentation
 * descriptor. No PAL timing, palette or geometry value is stated here; those
 * land in later phases. */
static const twx_profile_info pal_color_profile = {
    TWX_PROFILE_PAL_COLOR,
    "2600-pal-color-joystick-p0",
    3u,
    1u,
    TWX_MAX_ADVANCE_COLOR_CLOCKS,
    "PAL TIA color-clock model; cartridge board is selected separately by "
    "load_cartridge; both profiles run the "
    "documented 16-control TIA audio generator; legacy poly4/poly9 seeds "
    "remain deterministic compatibility state",
    "raw seven-bit winning playfield/player/background compositor color code "
    "with separate HBLANK, VBLANK, and VSYNC flags; line and crop geometry are "
    "the shared presentation descriptor's, not this record's",
    "Counts a VSYNC falling edge after three consecutive VSYNC-high h=0 "
    "samples within one uninterrupted pulse; does not require a fixed frame "
    "length",
    "P0 directions are active-low on SWCHA D7-D4; P0 fire is INPT4 D7 when "
    "VBLANK D6 latching is disabled; P1 is disconnected; active-low guest "
    "Reset/Select are SWCHB D0/D1; other console switch lines are seeded high",
    "A=X=Y=00, P=24, SP=00 before seven reset bus cycles; reset leaves "
    "SP=FD, clears 128-byte RIOT RAM, RIOT port latches/DDRs, and TIA "
    "registers, and starts guest time and CPU divider at zero; zeroed seeds "
    "are deterministic emulator policy, not physical power-on claims"
};

#define TWX_PROFILE_ROWS(X)                                                    \
    X(TWX_PROFILE_NTSC_DIAGNOSTIC, &ntsc_diagnostic_profile,                   \
      TWX_PROFILE_WIRE_NTSC_DIAGNOSTIC, TWX_PROFILE_CAP_DIAGNOSTIC_PATH,       \
      528000u, 39375000u, 0u)                                                  \
    X(TWX_PROFILE_NTSC_COLOR, &ntsc_color_profile,                             \
      TWX_PROFILE_WIRE_NTSC_COLOR, TWX_PROFILE_CAP_COLOR_OBJECTS,              \
      528000u, 39375000u, 0u)                                                  \
    X(TWX_PROFILE_PAL_COLOR, &pal_color_profile,                               \
      TWX_PROFILE_WIRE_PAL_COLOR, TWX_PROFILE_CAP_COLOR_OBJECTS,               \
      TWX_AUDIO_RESAMPLE_STEP_PAL, TWX_AUDIO_RESAMPLE_DENOMINATOR_PAL, 1u)

static const twx_profile_row twx_profile_rows[] = {
#define TWX_PROFILE_ROW_ENTRY(name, info_ptr, wire, caps, step, denom, domain) \
    {info_ptr, wire, caps, step, denom, domain},
    TWX_PROFILE_ROWS(TWX_PROFILE_ROW_ENTRY)
#undef TWX_PROFILE_ROW_ENTRY
};

_Static_assert(sizeof(twx_profile_rows) / sizeof(twx_profile_rows[0]) ==
                   (size_t)TWX_PROFILE_ROW_TABLE_LENGTH,
               "profile row count must match TWX_PROFILE_LIST");

/* Identity, not just count. The length assert above proves the row count
 * matches TWX_PROFILE_LIST; this mask proves the set of enumerators named by
 * the row list is exactly {0 .. TWX_PROFILE_ROW_TABLE_LENGTH-1}. A duplicate
 * row paired with a dropped row keeps the count equal but collapses one bit
 * and leaves a hole, so the mask equality fails and the pair cannot compile. */
enum {
    TWX_PROFILE_ROW_ID_MASK = 0
#define TWX_PROFILE_ROW_ID_MASK_ENTRY(name, info_ptr, wire, caps, step, denom, domain) \
    | ((name) < 32u ? (1u << (name)) : 0u)
    TWX_PROFILE_ROWS(TWX_PROFILE_ROW_ID_MASK_ENTRY)
#undef TWX_PROFILE_ROW_ID_MASK_ENTRY
};

_Static_assert(TWX_PROFILE_ROW_TABLE_LENGTH <= 32u,
               "profile row table must fit the 32-bit identity mask");
_Static_assert(TWX_PROFILE_ROW_ID_MASK ==
                   (TWX_PROFILE_ROW_TABLE_LENGTH < 32u
                        ? (1u << TWX_PROFILE_ROW_TABLE_LENGTH) - 1u
                        : 0xFFFFFFFFu),
               "every twx_profile_id enumerator needs exactly one named profile row");

const twx_profile_row *twx_profile_row_find(twx_profile_id profile)
{
    size_t i;

    for (i = 0u; i < sizeof(twx_profile_rows) / sizeof(twx_profile_rows[0]);
         ++i) {
        if (twx_profile_rows[i].info->id == profile) {
            return &twx_profile_rows[i];
        }
    }
    return NULL;
}

uint32_t twx_profile_capabilities(twx_profile_id profile)
{
    const twx_profile_row *row = twx_profile_row_find(profile);

    return row == NULL ? 0u : row->capabilities;
}

bool twx_profile_to_wire(twx_profile_id profile, uint32_t *wire)
{
    const twx_profile_row *row;

    if (wire == NULL) {
        return false;
    }
    row = twx_profile_row_find(profile);
    if (row == NULL) {
        return false;
    }
    *wire = row->wire;
    return true;
}

bool twx_profile_from_wire(uint32_t wire, twx_profile_id *profile)
{
    size_t i;

    if (profile == NULL) {
        return false;
    }
    for (i = 0u; i < sizeof(twx_profile_rows) / sizeof(twx_profile_rows[0]);
         ++i) {
        if (twx_profile_rows[i].wire == wire) {
            *profile = twx_profile_rows[i].info->id;
            return true;
        }
    }
    return false;
}
