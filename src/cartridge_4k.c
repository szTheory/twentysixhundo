#include "internal/twx_internal.h"

#include <string.h>

#ifdef TWX_TEST_TRACE
static bool fail_next_cartridge_allocation;

void twx_test_fail_next_cartridge_allocation(void)
{
    fail_next_cartridge_allocation = true;
}

bool twx_test_cartridge_allocation_failure_pending(void)
{
    return fail_next_cartridge_allocation;
}

void twx_test_clear_cartridge_allocation_failure(void)
{
    fail_next_cartridge_allocation = false;
}

uint8_t twx_test_cartridge_bank(const twx_machine *machine)
{
    return machine->cart_state.bank;
}
#endif

static const twx_cartridge_board board_table[] = {
    {TWX_CART_UNBANKED_4K, "unbanked-4k", 4096u, 1u, 0u, 0u},
    {TWX_CART_UNBANKED_2K, "unbanked-2k", 2048u, 1u, 0u, 0u},
    {TWX_CART_BANKED_F8_8K, "f8-8k", 8192u, 2u, 1u, 0x1ff8u},
    {TWX_CART_BANKED_F6_16K, "f6-16k", 16384u, 4u, 3u, 0x1ff6u},
    {TWX_CART_BANKED_F4_32K, "f4-32k", 32768u, 8u, 7u, 0x1ff4u}
};

const twx_cartridge_board *twx_cartridge_board_find(twx_cartridge_id id)
{
    size_t i;

    for (i = 0; i < sizeof(board_table) / sizeof(board_table[0]); ++i) {
        if (board_table[i].id == id) {
            return &board_table[i];
        }
    }
    return NULL;
}

twx_status twx_cartridge_validate(twx_cartridge_id cartridge,
                                  const uint8_t *bytes,
                                  size_t size)
{
    const twx_cartridge_board *board;

    if (bytes == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    board = twx_cartridge_board_find(cartridge);
    if (board == NULL) {
        return TWX_UNSUPPORTED_CARTRIDGE;
    }
    if (size != board->image_size) {
        return TWX_INVALID_IMAGE_SIZE;
    }
    return TWX_OK;
}

void twx_cartridge_restart(twx_machine *machine)
{
    const twx_cartridge_board *board;

    memset(&machine->cart_state, 0, sizeof(machine->cart_state));
    if (!machine->cartridge_loaded) {
        return;
    }
    board = twx_cartridge_board_find(machine->cartridge_board);
    if (board == NULL) {
        /* Invariant: cartridge_board is written only by commit from a board
         * that board_find accepted, so this cannot occur. If it ever did,
         * fail safe to the no-cartridge state instead of leaving a banked
         * board with zeroed bank state. */
        machine->cartridge_loaded = false;
        return;
    }
    machine->cart_state.bank_count = board->bank_count;
    machine->cart_state.hotspot_first = board->first_hotspot;
    machine->cart_state.hotspot_count =
        board->first_hotspot != 0u ? board->bank_count : 0u;
    machine->cart_state.power_on_bank = board->power_on_bank;
    machine->cart_state.bank = board->power_on_bank;
    machine->cart_state.bank_offset =
        (uint16_t)((uint16_t)board->power_on_bank * 4096u);
}

twx_status twx_cartridge_commit(twx_machine *machine,
                                twx_cartridge_id board_id,
                                const uint8_t *bytes,
                                size_t size)
{
    const twx_cartridge_board *board;
    twx_status status;

    if (machine == NULL || bytes == NULL) {
        return TWX_INVALID_ARGUMENT;
    }
    status = twx_cartridge_validate(board_id, bytes, size);
    if (status != TWX_OK) {
        return status;
    }
    board = twx_cartridge_board_find(board_id);
    memcpy(machine->cartridge, bytes, size);
    memset(machine->cartridge + size, 0, TWX_MAX_CARTRIDGE_ROM - size);
    machine->cartridge_board = board->id;
    machine->cartridge_size = size;
    twx_sha256(machine->cartridge, size, machine->cartridge_digest);
    machine->cartridge_mask = board->id == TWX_CART_UNBANKED_2K ? 0x07ffu
                                                                : 0x0fffu;
    machine->cartridge_loaded = true;
    twx_machine_restart_internal(machine);
    return TWX_OK;
}
