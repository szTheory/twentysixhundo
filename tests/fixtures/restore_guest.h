#ifndef TWX_RESTORE_GUEST_H
#define TWX_RESTORE_GUEST_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

/* Original project-authored NTSC 4 KiB guest for the libretro restore and
 * short-frame cases. No bytes are imported from software images.
 *
 * A frame counter in RIOT RAM $80 colors the background, so successive frames
 * differ. A normal frame draws two bands of 130 and 128 lines in different
 * colors. Frames whose counter lies in [first_short, first_short + short_count)
 * draw only 40 lines. The VSYNC-off write lands early in a line, or with
 * `off_at_line_end` on the line's last color clock. */
#define TWX_RESTORE_GUEST_SIZE 4096u

static inline size_t restore_build_guest(uint8_t *out, size_t capacity,
    uint8_t first_short, uint8_t short_count, int off_at_line_end)
{
    static const uint8_t setup[] = {
        0x78, 0xd8, 0xa2, 0xff, 0x9a,   /* SEI; CLD; LDX #$FF; TXS */
        0xa9, 0x00, 0x85, 0x80,         /* LDA #$00; STA $80 */
        0x85, 0x81                      /* STA $81, a zero kept for the store */
    };
    static const uint8_t vsync_on[] = {
        0xa9, 0x02,                     /* LDA #$02 */
        0x85, 0x02, 0x85, 0x00,         /* STA WSYNC; STA VSYNC */
        0x85, 0x02, 0x85, 0x02, 0x85, 0x02  /* three line starts in VSYNC */
    };
    /* 71 cycles of delay and a 3-cycle load place the store's write so that
     * the first sample without VSYNC is the first clock of the next line. */
    static const uint8_t off_at_end[] = {
        0xa0, 0x0e, 0x88, 0xd0, 0xfd,   /* LDY #$0E; DEY; BNE */
        0xa5, 0x81                      /* LDA $81 */
    };
    static const uint8_t off_early[] = {
        0xa9, 0x00                      /* LDA #$00 */
    };
    static const uint8_t vsync_off[] = {
        0x85, 0x00,                     /* STA VSYNC */
        0xe6, 0x80,                     /* INC $80 */
        0xa5, 0x80, 0x0a, 0x85, 0x09    /* LDA $80; ASL; STA COLUBK */
    };
    uint8_t program[128];
    size_t pos = 0u;
    size_t frame;
    size_t short_branch;

    if (!out || capacity < TWX_RESTORE_GUEST_SIZE)
        return 0u;
#define TWX_EMIT(bytes) \
    do { memcpy(program + pos, bytes, sizeof(bytes)); pos += sizeof(bytes); } while (0)
    TWX_EMIT(setup);
    frame = pos;
    TWX_EMIT(vsync_on);
    if (off_at_line_end)
        TWX_EMIT(off_at_end);
    else
        TWX_EMIT(off_early);
    TWX_EMIT(vsync_off);
    {
        const uint8_t select[] = {
            0xa5, 0x80, 0x38, 0xe9, first_short,  /* LDA $80; SEC; SBC */
            0xc9, short_count, 0x90, 0x00         /* CMP; BCC short */
        };
        TWX_EMIT(select);
        short_branch = pos - 1u;
    }
    {
        const uint8_t bands[] = {
            0xa2, 0x82, 0x85, 0x02, 0xca, 0xd0, 0xfb,  /* 130 lines */
            0xa5, 0x80, 0x0a, 0x49, 0x40, 0x85, 0x09,  /* second color */
            0xa2, 0x80, 0x85, 0x02, 0xca, 0xd0, 0xfb,  /* 128 lines */
            0x4c, (uint8_t)frame, 0xf0                 /* JMP frame */
        };
        TWX_EMIT(bands);
    }
    program[short_branch] = (uint8_t)(pos - (short_branch + 1u));
    {
        const uint8_t shorter[] = {
            0xa2, 0x28, 0x85, 0x02, 0xca, 0xd0, 0xfb,  /* 40 lines */
            0x4c, (uint8_t)frame, 0xf0                 /* JMP frame */
        };
        TWX_EMIT(shorter);
    }
#undef TWX_EMIT
    memset(out, 0xea, TWX_RESTORE_GUEST_SIZE);
    memcpy(out, program, pos);
    out[0xffc] = 0x00u;
    out[0xffd] = 0xf0u;
    return TWX_RESTORE_GUEST_SIZE;
}

/* Original project-authored late-sync guest. The boot code waits out a long
 * run of lines before its first VSYNC, past the running no-sync limit (320
 * lines NTSC, 352 PAL), then runs ordinary frames: VSYNC starts on line 438
 * followed by 262-line frames for NTSC, or on line 470 followed by 312-line
 * frames for PAL. RIOT RAM $80 counts frames and colors the background. */
static inline size_t restore_build_late_guest(uint8_t *out, size_t capacity, int pal)
{
    /* The second delay loop and the two picture bands, in lines. The first
     * delay loop is always 250 lines. */
    const uint8_t delay = pal ? 219u : 187u;
    const uint8_t first = pal ? 155u : 130u;
    const uint8_t second = pal ? 153u : 128u;
    const uint8_t program[] = {
        0x78, 0xd8, 0xa2, 0xff, 0x9a,               /* SEI; CLD; LDX #$FF; TXS */
        0xa9, 0x00, 0x85, 0x80,                     /* LDA #$00; STA $80 */
        0xa2, 0xfa, 0x85, 0x02, 0xca, 0xd0, 0xfb,   /* 250 lines */
        0xa2, delay, 0x85, 0x02, 0xca, 0xd0, 0xfb,  /* the rest of the delay */
        /* The frame loop starts at $F017. */
        0xa9, 0x02, 0x85, 0x02, 0x85, 0x00,         /* STA WSYNC; STA VSYNC */
        0x85, 0x02, 0x85, 0x02, 0x85, 0x02,         /* three line starts */
        0xa9, 0x00, 0x85, 0x00,                     /* STA VSYNC */
        0xe6, 0x80,                                 /* INC $80 */
        0xa5, 0x80, 0x0a, 0x85, 0x09,               /* LDA $80; ASL; STA COLUBK */
        0xa2, first, 0x85, 0x02, 0xca, 0xd0, 0xfb,
        0xa5, 0x80, 0x0a, 0x49, 0x40, 0x85, 0x09,   /* second color */
        0xa2, second, 0x85, 0x02, 0xca, 0xd0, 0xfb,
        0x4c, 0x17, 0xf0                            /* JMP $F017 */
    };

    if (!out || capacity < TWX_RESTORE_GUEST_SIZE)
        return 0u;
    memset(out, 0xea, TWX_RESTORE_GUEST_SIZE);
    memcpy(out, program, sizeof program);
    out[0xffc] = 0x00u;
    out[0xffd] = 0xf0u;
    return TWX_RESTORE_GUEST_SIZE;
}
#endif
