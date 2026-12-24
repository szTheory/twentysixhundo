#ifndef TWX_LIBRETRO_INSTANCE_H
#define TWX_LIBRETRO_INSTANCE_H

#include "libretro.h"
#include "presentation.h"
#include "twentysixhundo/twentysixhundo.h"

#define TWX_LIBRETRO_MESSAGE_CAPACITY 192

/* One row of the public twx_mapper contract: the persisted value string and
 * the cartridge board it selects. The table is defined in mapper.c. */
typedef struct twx_mapper_entry {
    const char *value;
    twx_cartridge_id board;
} twx_mapper_entry;

/* One core instance. The module is a single frontend plugin, so the state is a
 * single process-wide object rather than a heap allocation. The frontend
 * callbacks are stored here and survive retro_init/retro_deinit so a retained
 * module can be reinitialized without re-registering them. */
typedef struct twx_libretro_instance {
    bool initialized;
    bool loaded;
    twx_machine *machine;
    twx_cartridge_id loaded_mapper;
    const char *loaded_mapper_value;
    const char *reported_mapper_value;
    /* The region is captured once at load: the machine is created on the
     * matching profile and this value is what retro_get_region reports. The
     * value strings are the fixed static ntsc/pal literals; the reported
     * latch records a post-load change already reported for this session. */
    twx_presentation_region loaded_region;
    const char *loaded_region_value;
    const char *reported_region_value;
    bool region_update_reported;
    /* The palette selection is applied at load. The value strings are the
     * normalized region/ntsc/pal values; an unset or unknown option resolves
     * to `region`, which follows the loaded region's default. The reported
     * latch records a post-load change already reported for this session, so
     * the restart-required message is emitted at most once per load. */
    const char *loaded_palette_value;
    const char *reported_palette_value;
    bool palette_update_reported;
    retro_environment_t environ_cb;
    retro_video_refresh_t video_cb;
    retro_audio_sample_t audio_cb;
    retro_audio_sample_batch_t audio_batch_cb;
    retro_input_poll_t input_poll_cb;
    retro_input_state_t input_state_cb;
    /* The once-per-call input snapshot and the accepted port-0 device. The
     * snapshot is built after the poll and passed unchanged to every advance
     * chunk; the device defaults to RETRO_DEVICE_JOYPAD. */
    twx_input input;
    unsigned port0_device;
    retro_log_printf_t log_cb;
    char message[TWX_LIBRETRO_MESSAGE_CAPACITY];
} twx_libretro_instance;

/* The single definition lives in libretro.c. A static definition here would
 * give every translation unit a private zeroed copy that never sees the
 * callbacks stored by retro_set_environment. */
extern twx_libretro_instance g_instance;

void twx_libretro_register_options(void);
const twx_mapper_entry *twx_libretro_mapper_lookup(const char *value);
twx_cartridge_id twx_libretro_resolve_mapper(void);
const char *twx_libretro_mapper_value(twx_cartridge_id board);
/* Read twx_region exactly once and resolve it to a presentation region. An
 * unset, empty or unknown value returns NTSC after one bounded, path-free
 * message that never echoes the caller value. */
twx_presentation_region twx_libretro_resolve_region(void);
/* The fixed ntsc/pal value string for a region; any non-PAL value maps to
 * ntsc. */
const char *twx_libretro_region_value(twx_presentation_region region);
void twx_libretro_emit_message(const char *text, enum retro_log_level level);

#endif
