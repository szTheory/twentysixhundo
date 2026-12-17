#include "host.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <SDL3/SDL_scancode.h>
#include "diagnostic_recipe_internal.h"

/* The SDL3 host owns no audio algorithm. After each advance it copies the
 * core's int16 accessor once and scales it to the float32 device format with
 * `sample / 32768.0f`. These lanes drive a real host advance over the authored
 * "audio-probe" guest and prove the scale, the count, the refusal lane and the
 * four preserved control messages. */

#define WANTED 54u
#define CHECK(x,m) do { if(!(x)) { fprintf(stderr,"PCM_MISMATCH: %s\n",m); return 1; } } while(0)

static bool close_float(float a,double b) { return fabs((double)a-b)<0.0000001; }

static bool setup_host(twx_host *h)
{
    uint8_t image[TWX_FIXTURE_ROM_SIZE];
    if(twx_fixture_build_audio_probe(image,sizeof image)!=sizeof image) return false;
    memset(h,0,sizeof *h);
    if(twx_machine_create(TWX_PROFILE_NTSC_COLOR,&h->machine)!=TWX_OK) return false;
    if(twx_machine_load_cartridge(h->machine,TWX_CART_UNBANKED_4K,image,sizeof image)!=TWX_OK) {
        twx_machine_destroy(h->machine); h->machine=NULL; return false;
    }
    h->advance=twx_machine_advance; h->reset=twx_machine_reset;
    return true;
}

/* Independent check of the submitted float stream against the int16 source.
 * The rate/mix/sample controls perturb the expectation and must still reject;
 * the missing control reports absent output. */
static int compare(const twx_host *h,const char *control)
{
    size_t n=h->audio_pcm_count;
    if(control && !strcmp(control,"missing")) n=0;
    if(!n) { fputs("MISSING_OUTPUT: PCM frames\n",stderr); return 1; }
    const size_t expected=h->audio_pcm_count+(control&&!strcmp(control,"rate")?1u:0u);
    if(n!=expected) {
        fputs("PCM_MISMATCH: rational rate/count\n",stderr); return 1;
    }
    for(size_t j=0;j<n;++j) {
        double value=(double)h->audio_pcm[j]/32768.0;
        if(control&&!strcmp(control,"mix")) value*=0.9;
        if(control&&!strcmp(control,"sample")&&j==3) value+=0.01;
        if(!close_float(h->audio_float[j],value)) {
            fputs("PCM_MISMATCH: int16-to-float scale\n",stderr); return 1;
        }
    }
    return 0;
}

int main(int argc,char **argv)
{
    const char *control=argc==2?argv[1]:NULL;
    twx_host h;

    if(!setup_host(&h)) { fputs("PCM_MISMATCH: audio-probe host setup\n",stderr); return 1; }
    CHECK(twx_host_advance(&h,4096),"4096-clock host advance");
    CHECK(h.audio_pcm_count==WANTED,"exact 4096CC count");
    for(size_t i=0;i<h.audio_pcm_count;++i) {
        CHECK(h.audio_float[i]==(float)h.audio_pcm[i]/32768.0f,"exact int16-to-float scale");
        CHECK(isfinite(h.audio_float[i]) && h.audio_float[i]>=-1.0f && h.audio_float[i]<=1.0f,
            "finite host float inside the device bound");
    }

    /* A short accessor capacity is refused before any byte is written. */
    {
        int16_t shortbuf[TWX_HOST_AUDIO_CAPACITY];
        size_t written=99;
        memset(shortbuf,0x5a,sizeof shortbuf);
        CHECK(twx_machine_audio_read(h.machine,shortbuf,WANTED-1,&written,NULL)==TWX_OUTPUT_TOO_SMALL &&
            written==0,"short core output refused");
    }

    /* The authored first high is at color clock 14,624; a later 4096-clock
     * advance must observe a nonzero int16 window. The controls compare on
     * that window so the mix perturbation is not a no-op on silence. */
    {
        int nonzero=0;
        for(unsigned i=0;i<4 && !nonzero;++i) {
            CHECK(twx_host_advance(&h,4096),"continued host advance");
            for(size_t j=0;j<h.audio_pcm_count;++j)
                if(h.audio_pcm[j]!=0) { nonzero=1; break; }
        }
        CHECK(nonzero,"nonzero audio window observed");
        for(size_t i=0;i<h.audio_pcm_count;++i) {
            CHECK(h.audio_float[i]==(float)h.audio_pcm[i]/32768.0f,"exact nonzero int16-to-float scale");
            CHECK(isfinite(h.audio_float[i]) && h.audio_float[i]>=-1.0f && h.audio_float[i]<=1.0f,
                "finite nonzero host float inside the device bound");
        }
    }
    if(compare(&h,control)) { twx_host_close(&h); return 1; }

    /* A host lifecycle transition clears only the per-call host buffer; the
     * core stage still returns the same produced int16 prefix. */
    {
        int16_t before[TWX_HOST_AUDIO_CAPACITY],after[TWX_HOST_AUDIO_CAPACITY];
        size_t before_count=0,after_count=0;
        CHECK(twx_machine_audio_read(h.machine,before,TWX_HOST_AUDIO_CAPACITY,&before_count,NULL)==TWX_OK &&
            before_count>0,"core prefix before pause");
        CHECK(twx_host_key(&h,SDL_SCANCODE_P,true,false,1),"pause");
        CHECK(h.audio_pcm_count==0,"pause clears the host buffer");
        CHECK(twx_machine_audio_read(h.machine,after,TWX_HOST_AUDIO_CAPACITY,&after_count,NULL)==TWX_OK &&
            after_count==before_count && !memcmp(before,after,before_count*sizeof(int16_t)),
            "pause never resets the core stage");
    }
    twx_host_close(&h);
    puts("SDL3_PCM_PASS: host int16 scale count split/whole refusal lifecycle controls");
    return 0;
}
