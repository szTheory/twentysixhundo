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

#define NO_REG {0u, 0u, 0u}
#define F_ROW(id_, name_, size_, count_, ram_, enabled_, first_, last_, start_) \
    {id_, name_, size_, count_, ram_, enabled_, 12u, 1u, \
     {{first_, last_, start_}, NO_REG, NO_REG}, 0xffu, 0x0fffu}
static const twx_cartridge_board board_table[] = {
    {TWX_CART_UNBANKED_4K, "unbanked-4k", 4096u, 1u, 0u, true, 12u, 0u,
     {NO_REG, NO_REG, NO_REG}, 0xffu, 0x0fffu},
    {TWX_CART_UNBANKED_2K, "unbanked-2k", 2048u, 1u, 0u, true, 11u, 0u,
     {NO_REG, NO_REG, NO_REG}, 0xffu, 0x07ffu},
    F_ROW(TWX_CART_BANKED_F8_8K, "f8-8k", 8192u, 2u, 0u, true, 0x1ff8u, 0x1ff9u, 1u),
    F_ROW(TWX_CART_BANKED_F6_16K, "f6-16k", 16384u, 4u, 0u, true, 0x1ff6u, 0x1ff9u, 3u),
    F_ROW(TWX_CART_BANKED_F4_32K, "f4-32k", 32768u, 8u, 0u, true, 0x1ff4u, 0x1ffbu, 7u),
    F_ROW(TWX_CART_BANKED_F8SC_8K, "f8sc-8k", 8192u, 2u, 128u, true, 0x1ff8u, 0x1ff9u, 1u),
    F_ROW(TWX_CART_BANKED_F6SC_16K, "f6sc-16k", 16384u, 4u, 128u, true, 0x1ff6u, 0x1ff9u, 3u),
    F_ROW(TWX_CART_BANKED_F4SC_32K, "f4sc-32k", 32768u, 8u, 128u, true, 0x1ff4u, 0x1ffbu, 7u),
    {TWX_CART_BANKED_E0_8K, "e0-8k", 8192u, 8u, 0u, true, 10u, 3u,
     {{0x1fe0u, 0x1fe7u, 4u}, {0x1fe8u, 0x1fefu, 5u},
      {0x1ff0u, 0x1ff7u, 6u}}, 7u, 0x03ffu}
};
#undef F_ROW
#undef NO_REG

static bool board_geometry_valid(const twx_cartridge_board *board)
{
    size_t i;
    size_t granularity;
    if (board->bank_shift < 10u || board->bank_shift > 12u ||
        board->register_count > 3u || board->bank_count == 0u) return false;
    granularity = (size_t)1u << board->bank_shift;
    if (board->image_size != granularity * board->bank_count ||
        board->image_size > TWX_MAX_CARTRIDGE_ROM ||
        board->mirror_mask != granularity - 1u ||
        (board->fixed_final_bank != 0xffu &&
         board->fixed_final_bank >= board->bank_count)) return false;
    for (i = 0u; i < board->register_count; ++i) {
        const twx_cartridge_register *reg = &board->registers[i];
        if (reg->first < 0x1000u || reg->last > 0x1fffu ||
            reg->last < reg->first ||
            (unsigned)(reg->last - reg->first) + 1u != board->bank_count ||
            reg->startup >= board->bank_count) return false;
    }
    return true;
}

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
    if (board == NULL || !board->load_enabled || !board_geometry_valid(board)) {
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
    if (board == NULL || !board->load_enabled || !board_geometry_valid(board)) {
        /* Invariant: cartridge_board is written only by commit from a board
         * that board_find accepted, so this cannot occur. If it ever did,
         * fail safe to the no-cartridge state instead of leaving a banked
         * board with zeroed bank state. */
        machine->cartridge_loaded = false;
        return;
    }
    machine->cart_state.bank_count = board->bank_count;
    machine->cart_state.bank_shift = board->bank_shift;
    machine->cart_state.hotspot_first = board->registers[0].first;
    machine->cart_state.hotspot_count = board->register_count ? board->bank_count : 0u;
    machine->cart_state.bank = board->register_count ? board->registers[0].startup : 0u;
    machine->cart_state.selectors[0] = board->registers[1].startup;
    machine->cart_state.selectors[1] = board->registers[2].startup;
    machine->cart_state.bank_offset =
        (uint16_t)((uint16_t)machine->cart_state.bank << board->bank_shift);
    machine->cartridge_mask = board->mirror_mask;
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
    memset(machine->cart_ram, 0, sizeof(machine->cart_ram));
    machine->cartridge_board = board->id;
    machine->cartridge_size = size;
    twx_sha256(machine->cartridge, size, machine->cartridge_digest);
    machine->cartridge_mask = board->mirror_mask;
    machine->cartridge_loaded = true;
    twx_machine_restart_internal(machine);
    return TWX_OK;
}
