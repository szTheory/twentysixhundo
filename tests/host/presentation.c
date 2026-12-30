#include "host.h"
#include "../fixtures/restore_guest.h"
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_scancode.h>
#include <stdio.h>
#include <string.h>

#define REQUIRE(x, message) do { if (!(x)) { fprintf(stderr, "PRESENTATION_MISMATCH: %s\n", message); return 1; } } while (0)

/* Independent copy of the pre-change parametric generator's 16x3 offsets.
 * The frozen table must reproduce this formula's 128 outputs exactly; the
 * copy is here so the test does not read the implementation's own data. */
static const int prechange_offsets[16][3] = {
    {0,0,0}, {48,16,-64}, {64,-8,-56}, {64,-32,-32},
    {64,-40,16}, {48,-48,48}, {16,-40,64}, {-16,-24,64},
    {-48,-8,64}, {-64,16,64}, {-64,32,32}, {-48,48,0},
    {-32,48,-32}, {-16,48,-48}, {0,40,-64}, {16,32,-64}
};

/* Synthetic wire signal, not a second raster implementation. The qualified
 * fall is h12 on line4, so crop row38 begins on source line42. */
static twx_av_sample signal(unsigned clock)
{
    unsigned h = clock % 228, line = clock / 228;
    unsigned phase = line % 262;
    bool sync = (phase >= 2 && phase <= 3) || (phase == 4 && h < 12);
    twx_av_sample s = {127, (uint8_t)((h < 68 ? TWX_VIDEO_HBLANK : 0) |
        (sync ? TWX_VIDEO_VSYNC : 0)), 0, 0};
    if (line == 42 && h == 68) s.color_code = 12;
    if (line == 233) s.video_flags |= TWX_VIDEO_VBLANK;
    return s;
}
static bool feed(twx_presentation *p, unsigned begin, unsigned end, unsigned chunk)
{
    twx_av_sample samples[TWX_HOST_CHUNK];
    while (begin < end) {
        size_t n = end - begin;
        if (n > chunk) n = chunk;
        for (size_t i = 0; i < n; ++i) samples[i] = signal(begin + (unsigned)i);
        if (!twx_presentation_consume(p, samples, n)) return false;
        begin += (unsigned)n;
    }
    return true;
}
/* Named comb controls: the documented Phase 21 comb extends HBLANK from 68 to
 * 76 clocks on a combed line. mode 0 is a valid 76-clock line, mode 1 is a
 * 69-clock blank that must be rejected, mode 2 is a combed line with a
 * mid-line blank gap that must be rejected. */
static twx_av_sample comb_signal(unsigned clock, unsigned comb_line, unsigned mode)
{
    unsigned h = clock % 228, line = clock / 228;
    unsigned phase = line % 262;
    bool sync = (phase >= 2 && phase <= 3) || (phase == 4 && h < 12);
    bool blank = h < 68;
    if (line == comb_line) {
        if (mode == 0) blank = h < 76;
        else if (mode == 1) blank = h < 69;
        else blank = h < 68 || (h >= 68 && h < 72) || (h >= 73 && h < 76);
    }
    twx_av_sample s = {127, (uint8_t)((blank ? TWX_VIDEO_HBLANK : 0) |
        (sync ? TWX_VIDEO_VSYNC : 0)), 0, 0};
    if (line == 233) s.video_flags |= TWX_VIDEO_VBLANK;
    return s;
}
static bool feed_comb(twx_presentation *p, unsigned begin, unsigned end,
                      unsigned chunk, unsigned comb_line, unsigned mode)
{
    twx_av_sample samples[TWX_HOST_CHUNK];
    while (begin < end) {
        size_t n = end - begin;
        if (n > chunk) n = chunk;
        for (size_t i = 0; i < n; ++i)
            samples[i] = comb_signal(begin + (unsigned)i, comb_line, mode);
        if (!twx_presentation_consume(p, samples, n)) return false;
        begin += (unsigned)n;
    }
    return true;
}
/* Feeds samples without VSYNC until the presentation has counted `limit` clocks,
 * then one more, which must be refused. `clock` is the next wire clock, so that
 * HBLANK stays in phase with the line position. */
static int require_no_sync_limit(twx_presentation *p, uint64_t clock, uint64_t limit)
{
    for(;;) {
        const bool last = p->clocks_since_sync >= limit;
        twx_av_sample s={7,(uint8_t)(clock%228<68?TWX_VIDEO_HBLANK:0),0,0};
        const bool accepted = twx_presentation_consume(p,&s,1);
        if (last) { REQUIRE(!accepted,"one past the no-sync bound refused"); return 0; }
        REQUIRE(accepted,"exact no-sync bound allowed");
        ++clock;
    }
}

/* The late-sync guest's first VSYNC comes after the running bound, so these
 * cases only publish while the startup bound applies. All paths are relative to
 * the test's own working directory. */
#define LATE_ROM "late-sync-guest.bin"
#define LATE_DIR "late-sync-state"
#define LATE_STATE LATE_DIR "/continue.tws"

static int host_publish(twx_host *h, unsigned frames)
{
    const uint64_t target = h->presentation.frames + frames;
    for (unsigned i = 0; i < 400 && h->presentation.frames < target; ++i)
        REQUIRE(twx_host_advance(h,4096),"late-sync guest stopped the host");
    REQUIRE(h->presentation.frames >= target,"late-sync guest published no frame");
    return 0;
}
static int host_late_sync(bool pal)
{
    static twx_host h;
    uint8_t image[TWX_RESTORE_GUEST_SIZE];
    REQUIRE(restore_build_late_guest(image,sizeof image,pal)==sizeof image,"late-sync guest build");
    FILE *f=fopen(LATE_ROM,"wb");
    REQUIRE(f,"late-sync guest create");
    const size_t written=fwrite(image,1,sizeof image,f);
    REQUIRE(!fclose(f) && written==sizeof image,"late-sync guest write");
    REQUIRE(SDL_CreateDirectory(LATE_DIR),"late-sync state directory");
    REQUIRE(twx_host_open_region(&h,LATE_ROM,TWX_CART_UNBANKED_4K,
        pal?TWX_PRESENTATION_PAL:TWX_PRESENTATION_NTSC),"late-sync guest open");
    h.state_directory=LATE_DIR;
    if (host_publish(&h,2)) return 1;
    /* F5 restarts the guest and resets the presentation. */
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_F5,true,false,0),"F5");
    if (host_publish(&h,2)) return 1;
    /* A state saved during startup, resumed in this warmed session. */
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_F5,true,false,0),"F5 before saving");
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_F6,true,false,0) &&
        h.state_action==TWX_HOST_STATE_SAVED,"startup state saved");
    if (host_publish(&h,2)) return 1;
    REQUIRE(twx_host_key(&h,SDL_SCANCODE_F7,true,false,0) &&
        h.state_action==TWX_HOST_STATE_RESUMED,"startup state resumed");
    if (host_publish(&h,2)) return 1;
    twx_host_close(&h);
    REQUIRE(SDL_RemovePath(LATE_STATE) && SDL_RemovePath(LATE_DIR) &&
        SDL_RemovePath(LATE_ROM),"late-sync cleanup");
    return 0;
}

int main(int argc,char **argv)
{
    struct { uint64_t before; twx_presentation p; uint64_t after; } guarded = {0};
    twx_presentation *p = &guarded.p;
    guarded.before = guarded.after = UINT64_C(0xabcdeffedcba0123);
    const uint32_t literals[] = {0xff000000,0xffe0e0e0,0xffb09040,0xffc07848,0xfff0ffa0};
    const uint8_t codes[] = {0,7,12,20,127};
    for (unsigned i = 0; i < 5; ++i) REQUIRE(twx_palette(codes[i]) == literals[i], "literal palette");
    for (unsigned i = 0; i < 128; ++i) REQUIRE((twx_palette((uint8_t)i) >> 24) == 255, "opaque palette");
    REQUIRE(!twx_palette(128), "out-of-range palette");
    /* Every frozen entry must match the independent pre-change formula, not
     * only the five literals, so one wrong non-literal entry cannot pass. */
    for (unsigned code = 0; code < 128; ++code) {
        uint32_t ref = 0xff000000u;
        for (unsigned c = 0; c < 3; ++c) {
            int value = 32 * (int)(code & 7) + prechange_offsets[code >> 3][c];
            if (value < 0) value = 0;
            if (value > 255) value = 255;
            ref |= (uint32_t)value << (16 - 8*c);
        }
        REQUIRE(twx_palette((uint8_t)code) == ref, "frozen table matches pre-change formula");
    }
    /* The palette is deliberately non-injective: 124 distinct RGB values. */
    REQUIRE(twx_palette(16) == twx_palette(24), "duplicate group 16/24");
    REQUIRE(twx_palette(56) == twx_palette(64), "duplicate group 56/64");
    REQUIRE(twx_palette(88) == twx_palette(96) && twx_palette(96) == twx_palette(104),
            "duplicate group 88/96/104");
    {
        unsigned distinct = 0;
        for (unsigned a = 0; a < 128; ++a) {
            bool seen = false;
            for (unsigned b = 0; b < a; ++b)
                if (twx_palette((uint8_t)a) == twx_palette((uint8_t)b)) { seen = true; break; }
            if (!seen) ++distinct;
        }
        REQUIRE(distinct == 124, "124 distinct palette values");
    }
    /* Row identity: the NTSC row must equal every existing macro at runtime, a
     * zeroed struct must still select NTSC, the PAL row must carry the exact
     * Phase 56 values, and every row must satisfy the pixel-aspect identity.
     * This pins the Plan 58-02 descriptor refactor without altering any of the
     * synthetic-frame assertions that follow. */
    {
        const twx_presentation_row *ntsc = twx_presentation_row_for_region(TWX_PRESENTATION_NTSC);
        const twx_presentation_row *pal = twx_presentation_row_for_region(TWX_PRESENTATION_PAL);
        const twx_presentation_row *rows[2];
        twx_presentation zeroed;
        twx_presentation sel;
        memset(&zeroed, 0, sizeof zeroed);
        REQUIRE(ntsc != NULL && pal != NULL, "row lookup returns a row");
        REQUIRE(ntsc->frame_lines == TWX_NTSC_FRAME_LINES, "ntsc row frame_lines");
        REQUIRE(ntsc->clocks_per_line == TWX_NTSC_COLOR_CLOCKS_PER_LINE, "ntsc row clocks_per_line");
        REQUIRE(ntsc->color_clock_hz == TWX_NTSC_COLOR_CLOCK_HZ, "ntsc row color_clock_hz");
        REQUIRE(ntsc->frame_rate_num == TWX_NTSC_FRAME_RATE_NUM, "ntsc row frame_rate_num");
        REQUIRE(ntsc->frame_rate_den == TWX_NTSC_FRAME_RATE_DEN, "ntsc row frame_rate_den");
        REQUIRE(ntsc->aspect_num == TWX_DISPLAY_ASPECT_NUM && ntsc->aspect_den == TWX_DISPLAY_ASPECT_DEN, "ntsc row display aspect");
        REQUIRE(ntsc->pixel_aspect_num == TWX_NTSC_PIXEL_ASPECT_NUM && ntsc->pixel_aspect_den == TWX_NTSC_PIXEL_ASPECT_DEN, "ntsc row pixel aspect");
        REQUIRE(ntsc->crop_width == TWX_PRESENTATION_CROP_WIDTH, "ntsc row crop_width");
        REQUIRE(ntsc->crop_height == TWX_PRESENTATION_CROP_HEIGHT, "ntsc row crop_height");
        REQUIRE(ntsc->crop_top == TWX_NTSC_CROP_TOP, "ntsc row crop_top");
        REQUIRE(ntsc->hblank_clocks == TWX_PRESENTATION_HBLANK_CLOCKS, "ntsc row hblank_clocks");
        REQUIRE(ntsc->publish_min_row == 230u && ntsc->publish_max_row == 320u, "ntsc row publish window");
        REQUIRE(ntsc->publish_exact == TWX_PRESENTATION_CROP_WIDTH * TWX_PRESENTATION_CROP_HEIGHT, "ntsc row publish_exact");
        REQUIRE(ntsc->no_sync_bound_clocks == TWX_NTSC_NO_SYNC_BOUND_CLOCKS, "ntsc row no_sync_bound_clocks");
        REQUIRE(ntsc->startup_no_sync_bound_clocks == TWX_NTSC_STARTUP_NO_SYNC_BOUND_CLOCKS, "ntsc row startup bound");
        REQUIRE(ntsc->pacing_num == TWX_NTSC_PACING_NUM && ntsc->pacing_den == TWX_NTSC_PACING_DEN, "ntsc row pacing");
        REQUIRE(ntsc->frame_color_clocks == TWX_NTSC_FRAME_RATE_DEN, "ntsc row frame_color_clocks");
        REQUIRE(ntsc->nominal_frame_samples == TWX_NTSC_NOMINAL_FRAME_SAMPLES, "ntsc row nominal_frame_samples");
        REQUIRE(ntsc->default_palette == TWX_PALETTE_NTSC, "ntsc row default_palette");
        REQUIRE(pal->frame_lines == TWX_PAL_FRAME_LINES, "pal row frame_lines");
        REQUIRE(pal->clocks_per_line == TWX_PAL_COLOR_CLOCKS_PER_LINE, "pal row clocks_per_line");
        REQUIRE(pal->color_clock_hz == TWX_PAL_COLOR_CLOCK_HZ, "pal row color_clock_hz");
        REQUIRE(pal->frame_rate_num == TWX_PAL_FRAME_RATE_NUM, "pal row frame_rate_num");
        REQUIRE(pal->frame_rate_den == TWX_PAL_FRAME_RATE_DEN, "pal row frame_rate_den");
        REQUIRE(pal->aspect_num == TWX_DISPLAY_ASPECT_NUM && pal->aspect_den == TWX_DISPLAY_ASPECT_DEN, "pal row display aspect");
        REQUIRE(pal->pixel_aspect_num == TWX_PAL_PIXEL_ASPECT_NUM && pal->pixel_aspect_den == TWX_PAL_PIXEL_ASPECT_DEN, "pal row pixel aspect");
        REQUIRE(pal->crop_width == TWX_PRESENTATION_CROP_WIDTH, "pal row crop_width");
        REQUIRE(pal->crop_height == TWX_PAL_CROP_HEIGHT, "pal row crop_height");
        REQUIRE(pal->crop_top == TWX_PAL_CROP_TOP, "pal row crop_top");
        REQUIRE(pal->hblank_clocks == TWX_PRESENTATION_HBLANK_CLOCKS, "pal row hblank_clocks");
        REQUIRE(pal->publish_min_row == TWX_PAL_CROP_TOP + 1u && pal->publish_max_row == 0u, "pal row publish window");
        REQUIRE(pal->publish_exact == 0u, "pal row publish_exact");
        REQUIRE(pal->no_sync_bound_clocks == TWX_PAL_NO_SYNC_BOUND_CLOCKS, "pal row no_sync_bound_clocks");
        REQUIRE(pal->startup_no_sync_bound_clocks == TWX_PAL_STARTUP_NO_SYNC_BOUND_CLOCKS, "pal row startup bound");
        REQUIRE(pal->pacing_num == TWX_PAL_PACING_NUM && pal->pacing_den == TWX_PAL_PACING_DEN, "pal row pacing");
        REQUIRE(pal->frame_color_clocks == TWX_PAL_FRAME_RATE_DEN, "pal row frame_color_clocks");
        REQUIRE(pal->nominal_frame_samples == TWX_PAL_NOMINAL_FRAME_SAMPLES, "pal row nominal_frame_samples");
        REQUIRE(pal->default_palette == TWX_PALETTE_PAL, "pal row default_palette");
        rows[0] = ntsc;
        rows[1] = pal;
        for (unsigned i = 0; i < 2; ++i)
            REQUIRE(rows[i]->aspect_num * rows[i]->crop_height * rows[i]->pixel_aspect_den ==
                    rows[i]->aspect_den * rows[i]->crop_width * rows[i]->pixel_aspect_num,
                    "row satisfies pixel-aspect identity");
        REQUIRE(twx_presentation_row_for_region((twx_presentation_region)TWX_PRESENTATION_REGION_COUNT) == NULL,
                "row lookup refuses invalid region");
        REQUIRE(zeroed.region == TWX_PRESENTATION_NTSC, "zeroed presentation selects NTSC");
        REQUIRE(twx_presentation_region_for_profile(TWX_PROFILE_NTSC_DIAGNOSTIC) == TWX_PRESENTATION_NTSC,
                "profile mapping ntsc diagnostic");
        REQUIRE(twx_presentation_region_for_profile(TWX_PROFILE_NTSC_COLOR) == TWX_PRESENTATION_NTSC,
                "profile mapping ntsc color");
        REQUIRE(twx_presentation_region_for_profile(TWX_PROFILE_PAL_COLOR) == TWX_PRESENTATION_PAL,
                "profile mapping pal color");
        REQUIRE(twx_presentation_region_for_profile((twx_profile_id)99) == TWX_PRESENTATION_REGION_COUNT,
                "profile mapping invalid");
        memset(&sel, 0, sizeof sel);
        twx_presentation_select_region(&sel, TWX_PRESENTATION_PAL);
        REQUIRE(sel.region == TWX_PRESENTATION_PAL, "select region stores PAL");
        twx_presentation_select_region(&sel, (twx_presentation_region)TWX_PRESENTATION_REGION_COUNT);
        REQUIRE(sel.region == TWX_PRESENTATION_PAL, "select region refuses invalid and keeps prior");
        twx_presentation_reset(&sel);
        REQUIRE(sel.region == TWX_PRESENTATION_PAL, "reset preserves PAL region");
    }
    unsigned end = 266 * 228 + 13;
    REQUIRE(feed(p, 100, 4*228+13, 4096) && p->boundaries == 1 && !p->frames, "startup cannot publish");
    REQUIRE(feed(p, 4*228+13, end, 4096) && p->frames == 1, "complete crop publication");
    REQUIRE(p->pixels[0] == literals[2] && p->pixels[1] == literals[4], "containing h0 crop origin");
    for (unsigned i = 191*160; i < 192*160; ++i) REQUIRE(p->pixels[i] == literals[0], "last row blank override");
    /* The native-index plane publishes the raw code, independent of the blank
     * override applied to the RGB plane. */
    REQUIRE(p->codes[0] == 12 && p->codes[1] == 127, "published native code plane");
    for (unsigned i = 191*160; i < 192*160; ++i) REQUIRE(p->codes[i] == 127, "native code retained under blank override");
    uint32_t expected[160*192]; memcpy(expected, p->pixels, sizeof expected);
    const unsigned splits[] = {227,228,4*228+11,4*228+12,4*228+13,42*228+67,42*228+68,42*228+69,42*228+227,43*228};
    for (unsigned k = 0; k < sizeof splits / sizeof *splits; ++k) {
        memset(p, 0, sizeof *p);
        REQUIRE(feed(p, 100, splits[k], 4096) && feed(p, splits[k], end, 4096), "split consume");
        REQUIRE(p->frames == 1 && !memcmp(expected,p->pixels,sizeof expected), "split stable image");
    }
    memset(p, 0, sizeof *p);
    REQUIRE(feed(p,100,end,1) && !memcmp(expected,p->pixels,sizeof expected), "every sample as a call");
    uint8_t expected_codes[160*192]; memcpy(expected_codes, p->codes, sizeof expected_codes);
    uint64_t frames = p->frames;
    twx_presentation_reset(p);
    REQUIRE(p->frames == frames && !memcmp(expected,p->pixels,sizeof expected), "reset retains complete front");
    REQUIRE(!memcmp(expected_codes,p->codes,sizeof expected_codes), "reset retains published code plane");
    {
        bool cleared = true;
        for (unsigned i = 0; i < 160*192; ++i) if (p->working_codes[i]) { cleared = false; break; }
        REQUIRE(cleared, "reset clears working code plane");
    }
    REQUIRE(!p->palette_ready, "reset clears palette readiness");
    REQUIRE(!p->anchored && !p->written, "reset discards partial state");
    REQUIRE(feed(p,100,10000,31) && p->frames == frames && !memcmp(expected,p->pixels,sizeof expected), "partial replacement retains front");
    /* Named comb controls: exactly 68 or 76 contiguous blank clocks. */
    memset(p,0,sizeof *p);
    REQUIRE(feed_comb(p,100,end,4096,100,0), "comb-valid: 76-clock contiguous blank accepted");
    REQUIRE(p->frames == 1, "comb-valid: combed frame publishes");
    for (unsigned x = 0; x < 8; ++x)
        REQUIRE(p->pixels[(100u - 42u) * 160u + x] == 0xff000000u,
                "comb-valid: combed x 0-7 render black");
    REQUIRE(p->pixels[(100u - 42u) * 160u + 8u] == literals[4],
            "comb-valid: combed x 8 renders picture");
    memset(p,0,sizeof *p);
    REQUIRE(!feed_comb(p,100,100u * 228u + 80u,4096,100,1),
            "comb-length-69: 69-clock blank rejected");
    memset(p,0,sizeof *p);
    REQUIRE(!feed_comb(p,100,100u * 228u + 80u,4096,100,2),
            "comb-mid-line-toggle: mid-line blank gap rejected");
    /* A pulse with only two high h0 samples must not establish an origin. */
    memset(p,0,sizeof *p);
    for (unsigned c=100; c<2000; ++c) {
        twx_av_sample s=signal(c);
        if (c/228 == 1 || c/228 == 2) s.video_flags &= (uint8_t)~TWX_VIDEO_VSYNC;
        REQUIRE(twx_presentation_consume(p,&s,1), "short pulse consume");
    }
    REQUIRE(!p->boundaries && !p->frames, "short sync ignored");
    /* Qualified boundaries less than230 complete rows apart cannot publish. */
    memset(p,0,sizeof *p);
    REQUIRE(feed(p,100,5*228,1), "short frame anchor");
    for(unsigned c=5*228;c<105*228;++c) {
        twx_av_sample s=signal(c);
        unsigned line=c/228,h=c%228;
        if(line>=101 && (line<=103 || (line==104 && h<12))) s.video_flags|=TWX_VIDEO_VSYNC;
        REQUIRE(twx_presentation_consume(p,&s,1), "short frame stream");
    }
    REQUIRE(p->boundaries==2 && !p->frames,"short frame cannot publish");
    for(unsigned complete=229;complete<=230;++complete) {
        memset(p,0,sizeof *p);
        REQUIRE(feed(p,100,5*228,1),"extent frame anchor");
        unsigned fall=4+complete;
        for(unsigned c=5*228;c<=fall*228+12;++c) {
            twx_av_sample sample=signal(c);
            unsigned line=c/228,h=c%228;
            if(line>=fall-3 && (line<fall || h<12)) sample.video_flags|=TWX_VIDEO_VSYNC;
            REQUIRE(twx_presentation_consume(p,&sample,1),"extent frame stream");
        }
        REQUIRE(p->frames==(complete==230?1:0),"230 complete row starts required");
    }
    memset(p,0,sizeof *p);
    for(unsigned c=0;c<600*228;++c) {
        twx_av_sample s={7,(uint8_t)(c%228<68?TWX_VIDEO_HBLANK:0),0,0};
        REQUIRE(twx_presentation_consume(p,&s,1),"exact startup no-sync bound allowed");
    }
    twx_av_sample s={7,TWX_VIDEO_HBLANK,0,0};
    REQUIRE(!twx_presentation_consume(p,&s,1),"one past startup no-sync bound refused");
    /* After a boundary the bound is 320 lines, counted from the start of the
     * boundary's line. */
    memset(p,0,sizeof *p);
    REQUIRE(feed(p,100,4*228+13,4096) && p->boundaries==1,"anchor for the running bound");
    if (require_no_sync_limit(p,4*228+13,320*228)) return 1;
    /* A restore mark restarts the count with the startup bound and keeps the
     * assembly state; the next boundary ends the allowance. */
    memset(p,0,sizeof *p);
    REQUIRE(feed(p,100,4*228+13,4096) && p->boundaries==1,"anchor for the restore mark");
    twx_presentation_mark_restored(p);
    REQUIRE(!p->clocks_since_sync && p->anchored && p->boundaries==1,
        "restore mark keeps the assembly state");
    if (require_no_sync_limit(p,4*228+13,600*228)) return 1;
    memset(p,0,sizeof *p);
    REQUIRE(feed(p,100,4*228+13,4096),"anchor before a second restore mark");
    twx_presentation_mark_restored(p);
    REQUIRE(feed(p,4*228+13,266*228+13,4096) && p->boundaries==2,"boundary after the restore mark");
    if (require_no_sync_limit(p,266*228+13,320*228)) return 1;
    memset(p,0,sizeof *p);
    twx_av_sample bad[2]={{7,0,0,0},{128,0,0,0}};
    REQUIRE(!twx_presentation_consume(p,bad,2) && !p->clocks_since_sync,"validate entire prefix before mutation");
    bad[1].color_code=7; bad[1].video_flags=8;
    REQUIRE(!twx_presentation_consume(p,bad,2),"invalid flags");
    bad[1].video_flags=0; bad[1].audio_channel_1=16;
    REQUIRE(!twx_presentation_consume(p,bad,2),"invalid channel");
    REQUIRE(!twx_presentation_consume(p,NULL,1) && !twx_presentation_consume(p,bad,4097),"invalid extents");
    unsigned char copy[192*644+1]; memset(copy,0xa5,sizeof copy);
    REQUIRE(!twx_presentation_copy(p,copy,192*640-1,640),"copy extent minus one");
    REQUIRE(!twx_presentation_copy(p,copy,sizeof copy,639) &&
        !twx_presentation_copy(p,copy,SIZE_MAX,SIZE_MAX),"short and overflowing pitch");
    REQUIRE(twx_presentation_copy(p,copy,191*644+640,644),"exact strided copy extent");
    REQUIRE(copy[640]==0xa5 && copy[191*644+640]==0xa5 && copy[sizeof copy-1]==0xa5,"strided padding and tail");
    copy[192*640]=0xa5;
    REQUIRE(twx_presentation_copy(p,copy,192*640+1,640) && copy[192*640]==0xa5,"copy extent plus one");
    REQUIRE(guarded.before == guarded.after && guarded.after==UINT64_C(0xabcdeffedcba0123),"canary tails");
    twx_host host;
    REQUIRE(argc==2 && twx_host_open(&host,argv[1],TWX_CART_UNBANKED_2K),"installed source fixture");
    while(host.guest_cc<7764) {
        uint64_t n=7764-host.guest_cc;
        host.input.joystick_fire=host.guest_cc>=6200 && host.guest_cc<6400;
        /* Respect exact Fire edges from admitted source/listing. */
        if(host.guest_cc<6200 && n>6200-host.guest_cc) n=6200-host.guest_cc;
        if(host.guest_cc<6400 && n>6400-host.guest_cc) n=6400-host.guest_cc;
        REQUIRE(twx_host_advance(&host,n>4096?4096:n),"source VSYNC prefix");
    }
    REQUIRE(host.native_boundaries==host.presentation.boundaries+1,"call-ending VSYNC write has one pending sampled edge");
    REQUIRE(twx_host_advance(&host,1) && host.native_boundaries==host.presentation.boundaries,"next sampled fall reconciles pending edge");
    uint64_t clock=host.guest_cc;
    REQUIRE(!twx_host_advance(&host,0) && !twx_host_advance(&host,4097) && host.guest_cc==clock,"native budget extents refused");
    twx_host_close(&host);
    if (host_late_sync(false) || host_late_sync(true)) return 1;
    /* Selecting the test-only alternate palette must change only presented
     * RGB: codes, frames and boundaries stay byte-identical, pixels differ. */
    {
        twx_presentation ntsc, alt;
        memset(&ntsc, 0, sizeof ntsc);
        memset(&alt, 0, sizeof alt);
        twx_presentation_select_palette(&ntsc, TWX_PALETTE_NTSC);
        twx_presentation_select_palette(&alt, TWX_PALETTE_TEST_ALT);
        REQUIRE(ntsc.palette_id == TWX_PALETTE_NTSC &&
                alt.palette_id == TWX_PALETTE_TEST_ALT, "palette selection stored");
        REQUIRE(feed(&ntsc, 100, end, 4096) && feed(&alt, 100, end, 4096),
                "palette comparison consume");
        REQUIRE(ntsc.frames == 1 && alt.frames == 1, "palette comparison publishes one frame");
        REQUIRE(ntsc.frames == alt.frames && ntsc.boundaries == alt.boundaries,
                "alternate palette changed machine-side state");
        REQUIRE(!memcmp(ntsc.codes, alt.codes, sizeof ntsc.codes),
                "alternate palette changed machine-side state");
        REQUIRE(memcmp(ntsc.pixels, alt.pixels, sizeof ntsc.pixels) != 0,
                "alternate palette did not change presented RGB");
        twx_presentation_select_palette(&alt, (twx_palette_id)3);
        REQUIRE(alt.palette_id == TWX_PALETTE_TEST_ALT, "invalid palette id refused");
        /* PAL is now a selectable presentation palette: it is accepted, marks
         * the selection explicit, and still cannot express a region. */
        twx_presentation_select_palette(&alt, TWX_PALETTE_PAL);
        REQUIRE(alt.palette_id == TWX_PALETTE_PAL && alt.palette_selected,
                "PAL palette selection not stored as explicit");
        REQUIRE(alt.region == TWX_PRESENTATION_NTSC,
                "palette selection changed the region");
        /* A region selection returns the palette to the region default. */
        twx_presentation_select_region(&alt, TWX_PRESENTATION_PAL);
        REQUIRE(!alt.palette_selected && alt.region == TWX_PRESENTATION_PAL,
                "region selection left a stale explicit palette");
        /* A plain reset preserves an explicit selection exactly as it
         * preserves palette_id. */
        twx_presentation_select_palette(&alt, TWX_PALETTE_PAL);
        twx_presentation_reset(&alt);
        REQUIRE(alt.palette_selected && alt.palette_id == TWX_PALETTE_PAL,
                "reset cleared the explicit palette selection");
    }
    puts("SDL3_PRESENTATION_PASS: crop splits palette lifecycle bounds startup late-sync malformed prefixes comb canaries");
    return 0;
}
