#ifndef TWX_HOST_ROM_H
#define TWX_HOST_ROM_H
#include <twentysixhundo/twentysixhundo.h>
typedef enum twx_rom_result {
    TWX_ROM_OK, TWX_ROM_ACCESS, TWX_ROM_EXTENT, TWX_ROM_BOARD, TWX_ROM_NATIVE
} twx_rom_result;
/* Descriptor ownership stays inside the reader; failures still close once.
 * The injected operations are per-host, never process-global. */
typedef struct twx_file_ops {
    int (*open)(const char *);
    bool (*regular)(int);
    ptrdiff_t (*read)(int, void *, size_t);
    int (*close)(int);
} twx_file_ops;
twx_file_ops twx_file_defaults(void);
/* Largest board image plus one: the read bound that detects a longer file. */
#define TWX_ROM_BUFFER 32769u
typedef struct twx_board_row { const char *spelling; twx_cartridge_id id; } twx_board_row;
/* Host spellings in core enum order; each is checked against the core name. */
const twx_board_row *twx_board_table(size_t *count);
bool twx_board_parse(const char *spelling, twx_cartridge_id *id);
/* Extent from twx_cartridge_get_info; false for an id outside the table. */
bool twx_board_extent(twx_cartridge_id id, size_t *extent);
twx_rom_result twx_rom_read(const char *, twx_cartridge_id, uint8_t [TWX_ROM_BUFFER], size_t *, const twx_file_ops *);
const char *twx_rom_message(twx_rom_result, twx_cartridge_id);
#endif
