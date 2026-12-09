#ifndef TWX_PRESENTATION_H
#define TWX_PRESENTATION_H
#include <twentysixhundo/twentysixhundo.h>
#define TWX_HOST_WIDTH 160u
#define TWX_HOST_HEIGHT 192u
typedef struct twx_presentation {
    uint32_t pixels[160 * 192];
    uint64_t frames;
    uint32_t working[160 * 192];
    uint32_t palette[128];
    float pcm[64];
    size_t pcm_count;
    uint64_t boundaries, clocks_since_sync;
    uint64_t pcm_phase, pcm_area;
    double previous_x, previous_z;
    unsigned h, row, high_lines, written;
    bool initialized, previous_blank, previous_sync, anchored, palette_ready, line_combed;
} twx_presentation;
uint32_t twx_palette(uint8_t code);
void twx_presentation_reset(twx_presentation *p);
void twx_pcm_reset(twx_presentation *p);
/* Validates the complete raw span and output capacity before writing or
 * changing fractional/filter state. At most4096CC and55 output frames. */
bool twx_pcm_convert(twx_presentation *,const twx_av_sample *,size_t,float *,size_t,size_t *);
bool twx_presentation_consume(twx_presentation *p, const twx_av_sample *s, size_t count);
bool twx_presentation_copy(const twx_presentation *p, void *pixels, size_t extent, size_t pitch);
#endif
