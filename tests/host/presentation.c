#include "host.h"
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
    for(unsigned c=0;c<72960;++c) {
        twx_av_sample s={7,(uint8_t)(c%228<68?TWX_VIDEO_HBLANK:0),0,0};
        REQUIRE(twx_presentation_consume(p,&s,1),"exact no-sync bound allowed");
    }
    twx_av_sample s={7,TWX_VIDEO_HBLANK,0,0};
    REQUIRE(!twx_presentation_consume(p,&s,1),"one past no-sync bound refused");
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
        twx_presentation_select_palette(&alt, (twx_palette_id)2);
        REQUIRE(alt.palette_id == TWX_PALETTE_TEST_ALT, "invalid palette id refused");
    }
    puts("SDL3_PRESENTATION_PASS: crop splits palette lifecycle bounds malformed prefixes comb canaries");
    return 0;
}
