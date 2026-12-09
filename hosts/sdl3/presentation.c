#include "presentation.h"
#include <string.h>
#include <math.h>

uint32_t twx_palette(uint8_t code)
{
    static const int offsets[16][3] = {
        {0,0,0}, {48,16,-64}, {64,-8,-56}, {64,-32,-32},
        {64,-40,16}, {48,-48,48}, {16,-40,64}, {-16,-24,64},
        {-48,-8,64}, {-64,16,64}, {-64,32,32}, {-48,48,0},
        {-32,48,-32}, {-16,48,-48}, {0,40,-64}, {16,32,-64}
    };
    if (code >= 128) return 0;
    uint32_t pixel = 0xff000000u;
    for (unsigned c = 0; c < 3; ++c) {
        int value = 32 * (code & 7) + offsets[code >> 3][c];
        if (value < 0) value = 0;
        if (value > 255) value = 255;
        pixel |= (uint32_t)value << (16 - 8*c);
    }
    return pixel;
}
void twx_presentation_reset(twx_presentation *p)
{
    /* A native lifecycle operation invalidates assembly, never the complete
     * front image or its monotonic publication generation. */
    memset((unsigned char *)p + offsetof(twx_presentation, working), 0,
        sizeof(*p) - offsetof(twx_presentation, working));
}
bool twx_presentation_copy(const twx_presentation *p, void *pixels, size_t extent, size_t pitch)
{
    const size_t row = TWX_HOST_WIDTH * sizeof(uint32_t);
    if (!p || !pixels || pitch < row ||
        pitch > (SIZE_MAX - row) / (TWX_HOST_HEIGHT - 1) ||
        extent < (TWX_HOST_HEIGHT - 1) * pitch + row) return false;
    for (unsigned y = 0; y < TWX_HOST_HEIGHT; ++y)
        memcpy((unsigned char *)pixels + y * pitch, p->pixels + y * TWX_HOST_WIDTH, row);
    return true;
}
void twx_pcm_reset(twx_presentation *p)
{
    p->pcm_phase = p->pcm_area = 0; p->pcm_count = 0;
    p->previous_x = p->previous_z = 0;
}
static void pcm_sample(twx_presentation *p, unsigned sum,float *output,size_t *written)
{
    uint64_t remaining = 528000;
    while (remaining) {
        uint64_t weight = 39375000 - p->pcm_phase;
        if (weight > remaining) weight = remaining;
        p->pcm_area += sum * weight; p->pcm_phase += weight; remaining -= weight;
        if (p->pcm_phase == 39375000) {
            double x = (double)p->pcm_area / (30.0 * 39375000.0);
            double z = x - p->previous_x + 0.995 * p->previous_z;
            p->previous_x = x; p->previous_z = z;
            if (z < -1) z = -1;
            if (z > 1) z = 1;
            output[(*written)++] = (float)(0.5 * z);
            p->pcm_area = p->pcm_phase = 0;
        }
    }
}
bool twx_pcm_convert(twx_presentation *p,const twx_av_sample *s,size_t count,
    float *output,size_t capacity,size_t *written)
{
    if(!p || !s || !count || count>4096 || !output || !written ||
        p->pcm_phase>=39375000 || p->pcm_area>30*p->pcm_phase ||
        !isfinite(p->previous_x) || !isfinite(p->previous_z)) return false;
    const size_t needed=(size_t)((p->pcm_phase+count*UINT64_C(528000))/39375000);
    if(capacity<needed) return false;
    for(size_t i=0;i<count;++i)
        if(s[i].audio_channel_0>15 || s[i].audio_channel_1>15) return false;
    *written=0;
    for(size_t i=0;i<count;++i)
        pcm_sample(p,s[i].audio_channel_0+s[i].audio_channel_1,output,written);
    return true;
}
bool twx_presentation_consume(twx_presentation *p, const twx_av_sample *s, size_t count)
{
    /* The producer's fixed scratch span bounds PCM and avoids size arithmetic
     * on untrusted extents. Validate every field before mutating any state. */
    if (!p || !s || !count || count > 4096) return false;
    for (size_t i = 0; i < count; ++i)
        if (s[i].color_code >= 128 || s[i].audio_channel_0 > 15 ||
            s[i].audio_channel_1 > 15 || (s[i].video_flags & ~7u)) return false;
    if(!twx_pcm_convert(p,s,count,p->pcm,64,&p->pcm_count)) return false;
    if (!p->palette_ready) {
        for (unsigned c = 0; c < 128; ++c) p->palette[c] = twx_palette((uint8_t)c);
        p->palette_ready = true;
    }
    for (size_t i = 0; i < count; ++i) {
        bool blank = (s[i].video_flags & TWX_VIDEO_HBLANK) != 0;
        bool sync = (s[i].video_flags & TWX_VIDEO_VSYNC) != 0;
        if (!p->initialized) {
            /* Acquire a real horizontal entry, ignoring startup fragments. */
            if (blank && !p->previous_blank && p->clocks_since_sync) {
                p->initialized = true; p->h = 0; p->line_combed = false;
            }
        }
        if (++p->clocks_since_sync > 228 * 320) return false;
        if (p->initialized) {
            /* Documented Phase 21 comb: an early HMOVE extends HBLANK from 68
             * to 76 clocks. Infer the line-level comb from the clock-68 blank,
             * then require a contiguous blank of exactly 68 or 76 clocks and a
             * non-blank h 76. line_combed lives in the presentation state so
             * it survives the 42*228+68/+69 split across consume calls. */
            if (p->h == 68u) p->line_combed = blank;
            const unsigned blank_end = p->line_combed ? 76u : 68u;
            if (blank != (p->h < blank_end)) return false;
            if (p->h == 0 && sync) ++p->high_lines;
            if (p->previous_sync && !sync) {
                if (p->high_lines >= 3) {
                    if (p->anchored && p->row >= 230 && p->row <= 320 && p->written == 160 * 192) {
                        memcpy(p->pixels, p->working, sizeof(p->pixels)); ++p->frames;
                    }
                    ++p->boundaries; p->anchored = true; p->row = 0;
                    p->written = 0; p->clocks_since_sync = p->h;
                }
                p->high_lines = 0;
            }
            if (p->anchored && p->row >= 38 && p->row < 230 && p->h >= 68) {
                p->working[(p->row - 38) * 160 + p->h - 68] =
                    s[i].video_flags ? 0xff000000u : p->palette[s[i].color_code];
                ++p->written;
            }
            if (++p->h == 228) { p->h = 0; p->line_combed = false; if (p->anchored) ++p->row; }
        }
        if (!sync) p->high_lines = 0;
        p->previous_blank = blank; p->previous_sync = sync;
    }
    return true;
}
