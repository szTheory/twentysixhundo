#ifndef TWX_TEST_BOARD_REFERENCE_H
#define TWX_TEST_BOARD_REFERENCE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <twentysixhundo/twentysixhundo.h>

/* Snapshot wire IDs are a published mapping, independent of enum layout. */
static uint32_t twx_test_board_wire(twx_cartridge_id id)
{
    switch(id) {
    case TWX_CART_UNBANKED_4K: return 0;
    case TWX_CART_UNBANKED_2K: return 1;
    case TWX_CART_BANKED_F8_8K: return 2;
    case TWX_CART_BANKED_F6_16K: return 3;
    case TWX_CART_BANKED_F4_32K: return 4;
    case TWX_CART_BANKED_F8SC_8K: return 5;
    case TWX_CART_BANKED_F6SC_16K: return 6;
    case TWX_CART_BANKED_F4SC_32K: return 7;
    case TWX_CART_BANKED_E0_8K: return 8;
    default: return UINT32_MAX;
    }
}

static uint32_t twx_test_le32(const uint8_t *p)
{ return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24; }

static const char *twx_test_snapshot_compare(const uint8_t *expected,const uint8_t *observed)
{
    if(memcmp(expected+20,observed+20,4)) return "snapshot board";
    if(memcmp(expected,observed,692)) return "snapshot bytes";
    return NULL;
}

/* Synthetic test program: NOP fill with a fixed last-bank loop and reset
 * vector. This project-owned test recipe is freely redistributable and its
 * expected result is bounded continuation, not game behavior. */
static void twx_test_board_probe(uint8_t *image,size_t size)
{
    memset(image,0xea,size);
    image[size-256]=0x4c; image[size-255]=0x00; image[size-254]=0x1f;
    image[size-4]=0x00; image[size-3]=0x1f;
}

/* Returns a diagnostic on failure, NULL on equality. The independent machine
 * receives exactly the caller's content and starts at the same power-on point. */
static const char *twx_test_board_reference(twx_cartridge_id id,const char *name,
    const uint8_t *image,size_t image_size,const uint8_t *observed,size_t observed_size)
{
    twx_cartridge_info info;
    twx_machine *machine=NULL;
    uint8_t reference[692]; size_t size=0,written=0;
    const char *error=NULL;
    if(twx_cartridge_get_info(id,&info)!=TWX_OK || info.id!=id ||
       strcmp(info.name,name) || info.image_size!=image_size) return "board info";
    if(observed_size!=sizeof reference) return "snapshot extent";
    if(observed[8]!=8 || observed[9]!=0) return "snapshot version";
    if(twx_test_le32(observed+20)!=twx_test_board_wire(id)) return "snapshot board";
    if(twx_test_le32(observed+24)!=image_size) return "snapshot image extent";
    if(twx_machine_create(TWX_PROFILE_NTSC_COLOR,&machine)!=TWX_OK) return "native create";
    if(twx_machine_load_cartridge(machine,id,image,image_size)!=TWX_OK ||
       twx_machine_snapshot_size(machine,&size)!=TWX_OK || size!=sizeof reference ||
       twx_machine_save_snapshot(machine,reference,sizeof reference,&written)!=TWX_OK ||
       written!=sizeof reference) error="native snapshot";
    else if(memcmp(observed+32,reference+32,32)) error="snapshot digest";
    else error=twx_test_snapshot_compare(reference,observed);
    twx_machine_destroy(machine);
    return error;
}
#endif
