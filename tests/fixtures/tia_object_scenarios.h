#ifndef TWX_TIA_OBJECT_SCENARIOS_H
#define TWX_TIA_OBJECT_SCENARIOS_H

#include "tia_object_anchors.h"

#include <stdint.h>

/* Table-driven scenario rows for the independent TIA object model. Each row
 * names a family, indexes one literal anchor, and carries the register writes
 * that drive the model. A write is applied when the model reaches its line and
 * color clock, before that clock is sampled. */

#define TWX_TIA_OBJECT_MAX_WRITES 16u

typedef struct twx_tia_object_write {
    uint8_t reg;
    uint8_t value;
    uint8_t line;
    uint8_t clock;
} twx_tia_object_write;

typedef struct twx_tia_object_scenario {
    const char *name;
    uint8_t family;
    uint8_t anchor;
    uint8_t lines;
    uint8_t write_count;
    twx_tia_object_write writes[TWX_TIA_OBJECT_MAX_WRITES];
} twx_tia_object_scenario;

static const twx_tia_object_scenario twx_tia_object_scenarios[] = {
    {
        .name = "reset player 1x W=69 exception",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 0,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},  /* COLUP0: lit code 0x0F */
            {0x10u, 0x00u, 0u, 69u}, /* RESP0 at W=69 */
            {0x1Bu, 0xFFu, 0u, 69u}  /* GRP0: all eight pixels lit */
        }
    },
    {
        .name = "nusiz one copy",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 1,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "nusiz two close copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 2,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x01u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "nusiz two medium copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 3,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x02u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "nusiz three close copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 4,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x03u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "nusiz two wide copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 5,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x04u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "nusiz double width",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 6,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x05u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "nusiz three medium copies",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 7,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x06u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "nusiz quad width",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 8,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x07u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "missile width 1",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .anchor = 9,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x00u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "missile width 2",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .anchor = 10,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x10u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "missile width 4",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .anchor = 11,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x20u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "missile width 8",
        .family = TWX_TIA_FAMILY_MISSILE_WIDTH,
        .anchor = 12,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x30u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "ball width 1",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .anchor = 13,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x00u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "ball width 2",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .anchor = 14,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x10u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "ball width 4",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .anchor = 15,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x20u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "ball width 8",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .anchor = 16,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x30u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "refp 00 player 0 normal",
        .family = TWX_TIA_FAMILY_REFP,
        .anchor = 17,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x0Bu, 0x00u, 0u, 0u},
            {0x0Cu, 0x00u, 0u, 0u},
            {0x1Bu, 0x80u, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "refp 01 player 1 reflected",
        .family = TWX_TIA_FAMILY_REFP,
        .anchor = 18,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x07u, 0x3Cu, 0u, 0u},
            {0x0Bu, 0x00u, 0u, 0u},
            {0x0Cu, 0x08u, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u},
            {0x1Cu, 0x80u, 0u, 0u}
        }
    },
    {
        .name = "refp 10 player 0 reflected",
        .family = TWX_TIA_FAMILY_REFP,
        .anchor = 19,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x0Bu, 0x08u, 0u, 0u},
            {0x0Cu, 0x00u, 0u, 0u},
            {0x1Bu, 0x80u, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "refp 11 player 1 reflected",
        .family = TWX_TIA_FAMILY_REFP,
        .anchor = 20,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x07u, 0x3Cu, 0u, 0u},
            {0x0Bu, 0x08u, 0u, 0u},
            {0x0Cu, 0x08u, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u},
            {0x1Cu, 0x80u, 0u, 0u}
        }
    },
    {
        .name = "vdel 000 player 0 clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 21,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x25u, 0x00u, 0u, 0u},
            {0x26u, 0x00u, 0u, 0u},
            {0x27u, 0x00u, 0u, 0u},
            {0x06u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "vdel 001 ball delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 22,
        .lines = 1,
        .write_count = 8,
        .writes = {
            {0x25u, 0x00u, 0u, 0u},
            {0x26u, 0x00u, 0u, 0u},
            {0x27u, 0x01u, 0u, 0u},
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x00u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u}, /* GRP1 copies the new ball enable */
            {0x1Fu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "vdel 010 player 1 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 23,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x25u, 0x00u, 0u, 0u},
            {0x26u, 0x01u, 0u, 0u},
            {0x27u, 0x00u, 0u, 0u},
            {0x07u, 0x3Cu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "vdel 011 ball delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 24,
        .lines = 1,
        .write_count = 8,
        .writes = {
            {0x25u, 0x00u, 0u, 0u},
            {0x26u, 0x01u, 0u, 0u},
            {0x27u, 0x01u, 0u, 0u},
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x00u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u}, /* GRP1 copies the new ball enable */
            {0x1Fu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "vdel 100 player 0 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 25,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x25u, 0x01u, 0u, 0u},
            {0x26u, 0x00u, 0u, 0u},
            {0x27u, 0x00u, 0u, 0u},
            {0x06u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "vdel 101 player 1 clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 26,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x25u, 0x01u, 0u, 0u},
            {0x26u, 0x00u, 0u, 0u},
            {0x27u, 0x01u, 0u, 0u},
            {0x07u, 0x3Cu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "vdel 110 player 1 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 27,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x25u, 0x01u, 0u, 0u},
            {0x26u, 0x01u, 0u, 0u},
            {0x27u, 0x00u, 0u, 0u},
            {0x07u, 0x3Cu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "vdel 111 player 0 delayed enable",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 28,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x25u, 0x01u, 0u, 0u},
            {0x26u, 0x01u, 0u, 0u},
            {0x27u, 0x01u, 0u, 0u},
            {0x06u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x1Cu, 0x00u, 0u, 0u},
            {0x1Bu, 0x00u, 0u, 0u}
        }
    },
    {
        .name = "counter visible 40x4",
        .family = TWX_TIA_FAMILY_COUNTER,
        .anchor = 29,
        .lines = 1,
        .write_count = 0,
        .writes = {{0u, 0u, 0u, 0u}}
    },
    {
        .name = "counter HBLANK pause",
        .family = TWX_TIA_FAMILY_COUNTER,
        .anchor = 30,
        .lines = 1,
        .write_count = 0,
        .writes = {{0u, 0u, 0u, 0u}}
    },
    {
        .name = "counter 159 wrap",
        .family = TWX_TIA_FAMILY_COUNTER,
        .anchor = 31,
        .lines = 1,
        .write_count = 0,
        .writes = {{0u, 0u, 0u, 0u}}
    },
    {
        .name = "counter reset replant",
        .family = TWX_TIA_FAMILY_COUNTER,
        .anchor = 32,
        .lines = 1,
        .write_count = 1,
        .writes = {
            {0x10u, 0x00u, 0u, 69u}
        }
    },
    {
        .name = "counter next line reset",
        .family = TWX_TIA_FAMILY_COUNTER,
        .anchor = 33,
        .lines = 2,
        .write_count = 0,
        .writes = {{0u, 0u, 0u, 0u}}
    },
    {
        .name = "reset player 1x W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 34,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x10u, 0x00u, 0u, 100u},
            {0x1Bu, 0xFFu, 0u, 100u}
        }
    },
    {
        .name = "reset player 2x W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 35,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x05u, 0u, 0u},
            {0x10u, 0x00u, 0u, 100u},
            {0x1Bu, 0xFFu, 0u, 100u}
        }
    },
    {
        .name = "reset missile W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 36,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x12u, 0x00u, 0u, 100u},
            {0x1Du, 0x02u, 0u, 100u}
        }
    },
    {
        .name = "reset ball W=100",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 37,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x14u, 0x00u, 0u, 100u},
            {0x1Fu, 0x02u, 0u, 100u}
        }
    },
    {
        .name = "reset player blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 38,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "reset missile blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 39,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x12u, 0x00u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "reset player combed blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 40,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 6u},
            {0x10u, 0x00u, 0u, 10u},
            {0x1Bu, 0xFFu, 0u, 10u}
        }
    },
    {
        .name = "reset missile combed blank armed",
        .family = TWX_TIA_FAMILY_RESET,
        .anchor = 41,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 6u},
            {0x12u, 0x00u, 0u, 10u},
            {0x1Du, 0x02u, 0u, 10u}
        }
    },
    {
        .name = "hmove early net zero",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 42,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 6u}
        }
    },
    {
        .name = "hmove early net one left",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 43,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x20u, 0x10u, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 6u}
        }
    },
    {
        .name = "hmove late k=74",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 44,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 74u}
        }
    },
    {
        .name = "hmove k=75 next line",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 45,
        .lines = 2,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 75u}
        }
    },
    {
        .name = "hmove k=76 next line",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 46,
        .lines = 2,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 76u}
        }
    },
    {
        .name = "hmove HMCLR preserves motion",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 47,
        .lines = 2,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x20u, 0x10u, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 75u},
            {0x2Bu, 0x00u, 0u, 76u}
        }
    },
    {
        .name = "priority normal p0 over p1",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .anchor = 48,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x07u, 0x3Cu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "priority pfp pf over p0",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .anchor = 49,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x04u, 0u, 0u},
            {0x0Du, 0xF0u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x0Du, 0x00u, 0u, 148u}
        }
    },
    {
        .name = "priority score left p0 over pf",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .anchor = 50,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x02u, 0u, 0u},
            {0x0Du, 0x10u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x0Du, 0x00u, 0u, 148u}
        }
    },
    {
        .name = "priority score right p1 over pf",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .anchor = 51,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x07u, 0x3Cu, 0u, 0u},
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x02u, 0u, 0u},
            {0x11u, 0x00u, 0u, 147u},
            {0x1Cu, 0xFFu, 0u, 147u},
            {0x0Du, 0x20u, 0u, 148u}
        }
    },
    {
        .name = "collision p0 p1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 52,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x07u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u}
        }
    },
    {
        .name = "collision p0 m0",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 53,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x04u, 0x30u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision p0 m1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 54,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x05u, 0x30u, 0u, 0u},
            {0x1Eu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision p0 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 55,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x0Au, 0x30u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision p0 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 56,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x0Du, 0x30u, 0u, 0u},
            {0x0Du, 0x00u, 0u, 148u}
        }
    },
    {
        .name = "collision p1 m0",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 57,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x07u, 0x1Eu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u},
            {0x04u, 0x30u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision p1 m1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 58,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x07u, 0x1Eu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u},
            {0x05u, 0x30u, 0u, 0u},
            {0x1Eu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision p1 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 59,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x07u, 0x1Eu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u},
            {0x0Au, 0x30u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision p1 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 60,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x07u, 0x1Eu, 0u, 0u},
            {0x1Cu, 0xFFu, 0u, 0u},
            {0x0Du, 0x30u, 0u, 0u},
            {0x0Du, 0x00u, 0u, 148u}
        }
    },
    {
        .name = "collision m0 m1",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 61,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x30u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u},
            {0x05u, 0x30u, 0u, 0u},
            {0x1Eu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision m0 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 62,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x30u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u},
            {0x0Au, 0x30u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision m0 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 63,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x30u, 0u, 0u},
            {0x1Du, 0x02u, 0u, 0u},
            {0x0Du, 0x30u, 0u, 0u},
            {0x0Du, 0x00u, 0u, 148u}
        }
    },
    {
        .name = "collision m1 bl",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 64,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x07u, 0x1Eu, 0u, 0u},
            {0x05u, 0x30u, 0u, 0u},
            {0x1Eu, 0x02u, 0u, 0u},
            {0x0Au, 0x30u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u}
        }
    },
    {
        .name = "collision m1 pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 65,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x07u, 0x1Eu, 0u, 0u},
            {0x05u, 0x30u, 0u, 0u},
            {0x1Eu, 0x02u, 0u, 0u},
            {0x0Du, 0x30u, 0u, 0u},
            {0x0Du, 0x00u, 0u, 148u}
        }
    },
    {
        .name = "collision bl pf",
        .family = TWX_TIA_FAMILY_COLLISION,
        .anchor = 66,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x08u, 0x1Eu, 0u, 0u},
            {0x0Au, 0x30u, 0u, 0u},
            {0x1Fu, 0x02u, 0u, 0u},
            {0x0Du, 0x30u, 0u, 0u},
            {0x0Du, 0x00u, 0u, 148u}
        }
    },
    {
        .name = "playfield pf1 d7 first cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .anchor = 67,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},  /* COLUPF: lit code 0x17 */
            {0x0Au, 0x00u, 0u, 0u},  /* CTRLPF: no reflect, normal priority */
            {0x0Eu, 0x80u, 0u, 0u}   /* PF1 D7 */
        }
    },
    {
        .name = "playfield pf1 d0 last cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .anchor = 68,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x00u, 0u, 0u},
            {0x0Eu, 0x01u, 0u, 0u}   /* PF1 D0 */
        }
    },
    {
        .name = "playfield pf2 d0 first cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .anchor = 69,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x00u, 0u, 0u},
            {0x0Fu, 0x01u, 0u, 0u}   /* PF2 D0 */
        }
    },
    {
        .name = "playfield pf2 d7 last cell",
        .family = TWX_TIA_FAMILY_PLAYFIELD,
        .anchor = 70,
        .lines = 1,
        .write_count = 3,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x00u, 0u, 0u},
            {0x0Fu, 0x80u, 0u, 0u}   /* PF2 D7 */
        }
    },
    {
        .name = "hmove early HMxx=8 moves right",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 71,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x20u, 0x80u, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 6u}
        }
    },
    {
        .name = "hmove early HMxx=F moves right one",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 72,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x20u, 0xF0u, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 6u}
        }
    },
    {
        .name = "hmove late HMxx=8 cancels the late extra",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 73,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x20u, 0x80u, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 74u}
        }
    },
    {
        .name = "hmove late HMxx=F moves left seven",
        .family = TWX_TIA_FAMILY_HMOVE,
        .anchor = 74,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x20u, 0xF0u, 0u, 0u},
            {0x10u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x2Au, 0x00u, 0u, 74u}
        }
    },
    {
        .name = "nusiz midline grp0 write",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 75,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x1Bu, 0xF0u, 0u, 70u} /* only x=2..3 remain lit */
        }
    },
    {
        .name = "nusiz midline second copy",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 76,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},
            {0x04u, 0x00u, 0u, 0u},
            {0x1Bu, 0xFFu, 0u, 0u},
            {0x04u, 0x01u, 0u, 70u} /* the +16 copy starts at x=16 */
        }
    },
    {
        .name = "vdel midline ball disable",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 77,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x30u, 0u, 0u}, /* eight-clock ball */
            {0x1Fu, 0x02u, 0u, 0u},
            {0x1Fu, 0x00u, 0u, 70u} /* remaining x=2..7 dark */
        }
    },
    {
        .name = "ball width midline ctrlpf write",
        .family = TWX_TIA_FAMILY_BALL_WIDTH,
        .anchor = 78,
        .lines = 1,
        .write_count = 4,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},
            {0x0Au, 0x00u, 0u, 0u}, /* one-clock ball */
            {0x1Fu, 0x02u, 0u, 0u},
            {0x0Au, 0x30u, 0u, 70u} /* widens to eight clocks */
        }
    },
    {
        .name = "nusiz two wide second copy wraps past x=159",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 79,
        .lines = 2,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x04u, 0x04u, 0u, 0u},   /* NUSIZ0: two wide copies */
            {0x10u, 0x00u, 0u, 193u}, /* RESP0: base x=130 */
            {0x1Bu, 0xFFu, 0u, 193u}  /* GRP0: all eight pixels lit */
        }
    },
    {
        .name = "nusiz two wide second copy straddles x=159",
        .family = TWX_TIA_FAMILY_NUSIZ,
        .anchor = 80,
        .lines = 2,
        .write_count = 4,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x04u, 0x04u, 0u, 0u},   /* NUSIZ0: two wide copies */
            {0x10u, 0x00u, 0u, 155u}, /* RESP0: base x=92 */
            {0x1Bu, 0xFFu, 0u, 155u}  /* GRP0: all eight pixels lit */
        }
    },
    {
        .name = "priority score left playfield only",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .anchor = 81,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x07u, 0x3Cu, 0u, 0u},   /* COLUP1: lit code 0x1E */
            {0x08u, 0x2Eu, 0u, 0u},   /* COLUPF: the pre-fix color */
            {0x0Au, 0x02u, 0u, 0u},   /* CTRLPF: score mode, no reflect */
            {0x0Du, 0x10u, 0u, 0u},   /* PF0 D4: cells 0 and 20 */
            {0x0Du, 0x00u, 0u, 148u}  /* clear before the right half */
        }
    },
    {
        .name = "priority score right playfield only",
        .family = TWX_TIA_FAMILY_PRIORITY,
        .anchor = 82,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x07u, 0x3Cu, 0u, 0u},   /* COLUP1: lit code 0x1E */
            {0x08u, 0x2Eu, 0u, 0u},   /* COLUPF: the pre-fix color */
            {0x0Au, 0x02u, 0u, 0u},   /* CTRLPF: score mode, no reflect */
            {0x0Du, 0x10u, 0u, 148u}  /* PF0 D4 lights x=80..83 */
        }
    },
    {
        .name = "vdel flip p0 set then clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 83,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x25u, 0x00u, 0u, 0u},   /* VDELP0 clear for the writes */
            {0x1Bu, 0xFFu, 0u, 0u},   /* P0 new=FF */
            {0x1Cu, 0x00u, 0u, 0u},   /* P0 old=P0 new=FF */
            {0x1Bu, 0x00u, 0u, 0u},   /* P0 new=00, old stays FF */
            {0x25u, 0x01u, 0u, 0u},   /* VDELP0 set selects old=FF */
            {0x25u, 0x00u, 0u, 70u}   /* clear at x=2 selects new=00 */
        }
    },
    {
        .name = "vdel flip p1 set then clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 84,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x07u, 0x3Cu, 0u, 0u},   /* COLUP1: lit code 0x1E */
            {0x26u, 0x00u, 0u, 0u},   /* VDELP1 clear for the writes */
            {0x1Cu, 0xFFu, 0u, 0u},   /* P1 new=FF */
            {0x1Bu, 0x00u, 0u, 0u},   /* P1 old=P1 new=FF */
            {0x1Cu, 0x00u, 0u, 0u},   /* P1 new=00, old stays FF */
            {0x26u, 0x01u, 0u, 0u},   /* VDELP1 set selects old=FF */
            {0x26u, 0x00u, 0u, 70u}   /* clear at x=2 selects new=00 */
        }
    },
    {
        .name = "vdel flip ball set then clear",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 85,
        .lines = 1,
        .write_count = 8,
        .writes = {
            {0x08u, 0x2Eu, 0u, 0u},   /* COLUPF: lit code 0x17 */
            {0x0Au, 0x30u, 0u, 0u},   /* CTRLPF: eight-clock ball */
            {0x27u, 0x00u, 0u, 0u},   /* VDELBL clear for the writes */
            {0x1Fu, 0x02u, 0u, 0u},   /* ball new=02 */
            {0x1Cu, 0x00u, 0u, 0u},   /* ball old=ball new=02 */
            {0x1Fu, 0x00u, 0u, 0u},   /* ball new=00, old stays 02 */
            {0x27u, 0x01u, 0u, 0u},   /* VDELBL set selects old=02 */
            {0x27u, 0x00u, 0u, 70u}   /* clear at x=2 selects new=00 */
        }
    },
    {
        .name = "vdel clear draws new with stale old",
        .family = TWX_TIA_FAMILY_VDEL,
        .anchor = 86,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x25u, 0x01u, 0u, 0u},   /* VDELP0 set for the writes */
            {0x1Bu, 0xFFu, 0u, 0u},   /* P0 new=FF */
            {0x1Cu, 0x00u, 0u, 0u},   /* P0 old=P0 new=FF */
            {0x1Bu, 0x00u, 0u, 0u},   /* P0 new=00, old stays FF */
            {0x25u, 0x00u, 0u, 0u}    /* clear selects new=00: nothing lit */
        }
    },
    {
        .name = "missile two close copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 87,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x01u, 0u, 0u},   /* NUSIZ0: two close copies */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "missile two medium copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 88,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x02u, 0u, 0u},   /* NUSIZ0: two medium copies */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "missile three close copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 89,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x03u, 0u, 0u},   /* NUSIZ0: three close copies */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "missile two wide copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 90,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x04u, 0u, 0u},   /* NUSIZ0: two wide copies */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "missile mode 5 one unstretched copy",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 91,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x05u, 0u, 0u},   /* NUSIZ0: double width, one copy */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "missile three medium copies",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 92,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x06u, 0u, 0u},   /* NUSIZ0: three medium copies */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "missile mode 7 one unstretched copy",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 93,
        .lines = 1,
        .write_count = 5,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x07u, 0u, 0u},   /* NUSIZ0: quad width, one copy */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "missile copies change mid-line",
        .family = TWX_TIA_FAMILY_MISSILE_COPY,
        .anchor = 94,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x04u, 0x00u, 0u, 0u},   /* NUSIZ0: one copy at first */
            {0x12u, 0x00u, 0u, 0u},   /* RESM0: blank-armed first_x=2 */
            {0x04u, 0x01u, 0u, 70u}   /* NUSIZ0: two close copies at x=2 */
        }
    },
    {
        .name = "resmp hides the missile",
        .family = TWX_TIA_FAMILY_RESMP,
        .anchor = 95,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x28u, 0x02u, 0u, 0u},   /* RESMP0: hide and lock */
            {0x04u, 0x00u, 0u, 0u},   /* NUSIZ0: one copy */
            {0x12u, 0x00u, 0u, 0u}    /* RESM0: blank-armed first_x=2 */
        }
    },
    {
        .name = "resmp release 1x",
        .family = TWX_TIA_FAMILY_RESMP,
        .anchor = 96,
        .lines = 1,
        .write_count = 6,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x28u, 0x02u, 0u, 0u},   /* RESMP0: hide and lock */
            {0x10u, 0x00u, 0u, 83u},  /* RESP0: player first pixel x=20 */
            {0x28u, 0x00u, 0u, 84u}   /* RESMP0 1->0: release x=24 */
        }
    },
    {
        .name = "resmp release 2x",
        .family = TWX_TIA_FAMILY_RESMP,
        .anchor = 97,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x28u, 0x02u, 0u, 0u},   /* RESMP0: hide and lock */
            {0x04u, 0x05u, 0u, 0u},   /* NUSIZ0: double width before RESP0 */
            {0x10u, 0x00u, 0u, 83u},  /* RESP0: player first pixel x=21 */
            {0x28u, 0x00u, 0u, 84u}   /* RESMP0 1->0: release x=27 */
        }
    },
    {
        .name = "resmp release 4x",
        .family = TWX_TIA_FAMILY_RESMP,
        .anchor = 98,
        .lines = 1,
        .write_count = 7,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x28u, 0x02u, 0u, 0u},   /* RESMP0: hide and lock */
            {0x04u, 0x07u, 0u, 0u},   /* NUSIZ0: quad width before RESP0 */
            {0x10u, 0x00u, 0u, 83u},  /* RESP0: player first pixel x=21 */
            {0x28u, 0x00u, 0u, 84u}   /* RESMP0 1->0: release x=31 */
        }
    },
    {
        .name = "resmp release in HBLANK",
        .family = TWX_TIA_FAMILY_RESMP,
        .anchor = 99,
        .lines = 2,
        .write_count = 8,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x28u, 0x02u, 0u, 0u},   /* RESMP0: hide and lock */
            {0x04u, 0x00u, 0u, 0u},   /* NUSIZ0: one copy */
            {0x12u, 0x00u, 0u, 0u},   /* RESM0: blank-armed first_x=2 */
            {0x10u, 0x00u, 0u, 83u},  /* RESP0: player first pixel x=20 */
            {0x28u, 0x00u, 1u, 60u}   /* RESMP0 1->0 in HBLANK: x=24 */
        }
    },
    {
        .name = "resmp release follows the player",
        .family = TWX_TIA_FAMILY_RESMP,
        .anchor = 100,
        .lines = 1,
        .write_count = 9,
        .writes = {
            {0x06u, 0x1Eu, 0u, 0u},   /* COLUP0: lit code 0x0F */
            {0x1Bu, 0x00u, 0u, 0u},   /* GRP0: player dark */
            {0x1Du, 0x02u, 0u, 0u},   /* ENAM0: missile enabled */
            {0x28u, 0x02u, 0u, 0u},   /* RESMP0: hide and lock */
            {0x04u, 0x00u, 0u, 0u},   /* NUSIZ0: one copy */
            {0x12u, 0x00u, 0u, 0u},   /* RESM0: blank-armed first_x=2 */
            {0x10u, 0x00u, 0u, 83u},  /* RESP0: player first_x=20 */
            {0x10u, 0x00u, 0u, 120u}, /* RESP0: player first_x=57 */
            {0x28u, 0x00u, 0u, 121u}  /* RESMP0 1->0: release x=61 */
        }
    }
};

#define TWX_TIA_OBJECT_SCENARIO_COUNT \
    (sizeof(twx_tia_object_scenarios) / sizeof(twx_tia_object_scenarios[0]))

_Static_assert(TWX_TIA_OBJECT_SCENARIO_COUNT >= 1u,
               "the scenario table must carry at least one row");

#endif /* TWX_TIA_OBJECT_SCENARIOS_H */
