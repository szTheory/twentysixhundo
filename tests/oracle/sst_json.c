#include "sst_json.h"

#include <string.h>

#define SST_MAX_DEPTH 4u
#define SST_MAX_DIGITS 5u
#define SST_KEY_CAP 16u

typedef struct sst_cursor {
    const char *p;
    const char *end;
    unsigned depth;
} sst_cursor;

static void skip_space(sst_cursor *c)
{
    while (c->p < c->end && *c->p == ' ') {
        c->p++;
    }
}

static sst_parse_status expect_char(sst_cursor *c, char want)
{
    if (c->p >= c->end || *c->p != want) {
        return SST_PARSE_SYNTAX;
    }
    c->p++;
    return SST_PARSE_OK;
}

static sst_parse_status enter(sst_cursor *c, char open)
{
    sst_parse_status status = expect_char(c, open);
    if (status != SST_PARSE_OK) {
        return status;
    }
    if (++c->depth > SST_MAX_DEPTH) {
        return SST_PARSE_SYNTAX;
    }
    return SST_PARSE_OK;
}

static sst_parse_status leave(sst_cursor *c, char close)
{
    sst_parse_status status = expect_char(c, close);
    if (status == SST_PARSE_OK) {
        c->depth--;
    }
    return status;
}

/* Digits only; at most five; range checked against max. */
static sst_parse_status parse_uint(sst_cursor *c, unsigned max, unsigned *value)
{
    unsigned digits = 0;
    unsigned long accumulated = 0;
    if (c->p >= c->end || *c->p < '0' || *c->p > '9') {
        return SST_PARSE_SYNTAX;
    }
    while (c->p < c->end && *c->p >= '0' && *c->p <= '9') {
        if (digits < SST_MAX_DIGITS) {
            accumulated = accumulated * 10u + (unsigned long)(*c->p - '0');
        }
        digits++;
        c->p++;
    }
    if (digits > SST_MAX_DIGITS || accumulated > max) {
        return SST_PARSE_RANGE;
    }
    *value = (unsigned)accumulated;
    return SST_PARSE_OK;
}

/* No escapes. A string longer than cap-1 is reported through *overflow. */
static sst_parse_status parse_string(sst_cursor *c, char *buffer, size_t cap, size_t *length, int *overflow)
{
    size_t n = 0;
    sst_parse_status status = expect_char(c, '"');
    if (status != SST_PARSE_OK) {
        return status;
    }
    *overflow = 0;
    while (c->p < c->end && *c->p != '"') {
        if (*c->p == '\\') {
            return SST_PARSE_SYNTAX;
        }
        if (n + 1u < cap) {
            buffer[n] = *c->p;
        } else {
            *overflow = 1;
        }
        n++;
        c->p++;
    }
    if (c->p >= c->end) {
        return SST_PARSE_SYNTAX;
    }
    c->p++;
    buffer[n < cap ? n : cap - 1u] = '\0';
    *length = n;
    return SST_PARSE_OK;
}

static int hex_lower(char ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return ch - 'a' + 10;
    }
    return -1;
}

static sst_parse_status parse_name(sst_cursor *c, sst_test *out)
{
    char text[16];
    size_t length = 0;
    int overflow = 0;
    size_t i;
    sst_parse_status status = parse_string(c, text, sizeof text, &length, &overflow);
    if (status != SST_PARSE_OK) {
        return status;
    }
    if (overflow || length != 8u || text[2] != ' ' || text[5] != ' ') {
        return SST_PARSE_SCHEMA;
    }
    for (i = 0; i < 3u; i++) {
        int hi = hex_lower(text[i * 3u]);
        int lo = hex_lower(text[i * 3u + 1u]);
        if (hi < 0 || lo < 0) {
            return SST_PARSE_SCHEMA;
        }
        out->name_bytes[i] = (uint8_t)(hi * 16 + lo);
    }
    return SST_PARSE_OK;
}

static sst_parse_status parse_ram(sst_cursor *c, sst_state *state)
{
    sst_parse_status status = enter(c, '[');
    if (status != SST_PARSE_OK) {
        return status;
    }
    skip_space(c);
    if (c->p < c->end && *c->p == ']') {
        return leave(c, ']');
    }
    for (;;) {
        unsigned address = 0;
        unsigned value = 0;
        if (state->ram_count >= SST_MAX_RAM) {
            return SST_PARSE_BOUNDS;
        }
        status = enter(c, '[');
        if (status != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        status = parse_uint(c, 65535u, &address);
        if (status != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = expect_char(c, ',')) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        status = parse_uint(c, 255u, &value);
        if (status != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = leave(c, ']')) != SST_PARSE_OK) {
            return status;
        }
        state->ram[state->ram_count].address = (uint16_t)address;
        state->ram[state->ram_count].value = (uint8_t)value;
        state->ram_count++;
        skip_space(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            skip_space(c);
            continue;
        }
        return leave(c, ']');
    }
}

static sst_parse_status parse_state(sst_cursor *c, sst_state *state)
{
    unsigned seen = 0;
    sst_parse_status status = enter(c, '{');
    if (status != SST_PARSE_OK) {
        return status;
    }
    skip_space(c);
    if (c->p < c->end && *c->p == '}') {
        return SST_PARSE_SCHEMA;
    }
    for (;;) {
        char key[SST_KEY_CAP];
        size_t key_length = 0;
        int overflow = 0;
        unsigned bit;
        unsigned value = 0;
        status = parse_string(c, key, sizeof key, &key_length, &overflow);
        if (status != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = expect_char(c, ':')) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if (overflow) {
            return SST_PARSE_SCHEMA;
        }
        if (strcmp(key, "pc") == 0) {
            bit = 1u << 0;
        } else if (strcmp(key, "s") == 0) {
            bit = 1u << 1;
        } else if (strcmp(key, "a") == 0) {
            bit = 1u << 2;
        } else if (strcmp(key, "x") == 0) {
            bit = 1u << 3;
        } else if (strcmp(key, "y") == 0) {
            bit = 1u << 4;
        } else if (strcmp(key, "p") == 0) {
            bit = 1u << 5;
        } else if (strcmp(key, "ram") == 0) {
            bit = 1u << 6;
        } else {
            return SST_PARSE_SCHEMA;
        }
        if (seen & bit) {
            return SST_PARSE_SCHEMA;
        }
        seen |= bit;
        if (bit == (1u << 6)) {
            status = parse_ram(c, state);
        } else if (bit == (1u << 0)) {
            status = parse_uint(c, 65535u, &value);
            state->pc = (uint16_t)value;
        } else {
            status = parse_uint(c, 255u, &value);
            if (status == SST_PARSE_OK) {
                switch (bit) {
                case 1u << 1: state->s = (uint8_t)value; break;
                case 1u << 2: state->a = (uint8_t)value; break;
                case 1u << 3: state->x = (uint8_t)value; break;
                case 1u << 4: state->y = (uint8_t)value; break;
                default: state->p = (uint8_t)value; break;
                }
            }
        }
        if (status != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            skip_space(c);
            continue;
        }
        if ((status = leave(c, '}')) != SST_PARSE_OK) {
            return status;
        }
        return seen == 0x7fu ? SST_PARSE_OK : SST_PARSE_SCHEMA;
    }
}

static sst_parse_status parse_cycles(sst_cursor *c, sst_test *out)
{
    sst_parse_status status = enter(c, '[');
    if (status != SST_PARSE_OK) {
        return status;
    }
    skip_space(c);
    if (c->p < c->end && *c->p == ']') {
        return SST_PARSE_SCHEMA;
    }
    for (;;) {
        unsigned address = 0;
        unsigned value = 0;
        char kind[8];
        size_t kind_length = 0;
        int overflow = 0;
        if (out->cycle_count >= SST_MAX_CYCLES) {
            return SST_PARSE_BOUNDS;
        }
        if ((status = enter(c, '[')) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = parse_uint(c, 65535u, &address)) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = expect_char(c, ',')) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = parse_uint(c, 255u, &value)) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = expect_char(c, ',')) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = parse_string(c, kind, sizeof kind, &kind_length, &overflow)) != SST_PARSE_OK) {
            return status;
        }
        if (overflow || (strcmp(kind, "read") != 0 && strcmp(kind, "write") != 0)) {
            return SST_PARSE_SCHEMA;
        }
        skip_space(c);
        if ((status = leave(c, ']')) != SST_PARSE_OK) {
            return status;
        }
        out->cycles[out->cycle_count].address = (uint16_t)address;
        out->cycles[out->cycle_count].value = (uint8_t)value;
        out->cycles[out->cycle_count].is_write = (uint8_t)(kind[0] == 'w');
        out->cycle_count++;
        skip_space(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            skip_space(c);
            continue;
        }
        return leave(c, ']');
    }
}

static sst_parse_status parse_object(sst_cursor *c, sst_test *out)
{
    unsigned seen = 0;
    sst_parse_status status = enter(c, '{');
    if (status != SST_PARSE_OK) {
        return status;
    }
    skip_space(c);
    if (c->p < c->end && *c->p == '}') {
        return SST_PARSE_SCHEMA;
    }
    for (;;) {
        char key[SST_KEY_CAP];
        size_t key_length = 0;
        int overflow = 0;
        unsigned bit;
        status = parse_string(c, key, sizeof key, &key_length, &overflow);
        if (status != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if ((status = expect_char(c, ':')) != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if (overflow) {
            return SST_PARSE_SCHEMA;
        }
        if (strcmp(key, "name") == 0) {
            bit = 1u << 0;
        } else if (strcmp(key, "initial") == 0) {
            bit = 1u << 1;
        } else if (strcmp(key, "final") == 0) {
            bit = 1u << 2;
        } else if (strcmp(key, "cycles") == 0) {
            bit = 1u << 3;
        } else {
            return SST_PARSE_SCHEMA;
        }
        if (seen & bit) {
            return SST_PARSE_SCHEMA;
        }
        seen |= bit;
        switch (bit) {
        case 1u << 0: status = parse_name(c, out); break;
        case 1u << 1: status = parse_state(c, &out->initial); break;
        case 1u << 2: status = parse_state(c, &out->final_state); break;
        default: status = parse_cycles(c, out); break;
        }
        if (status != SST_PARSE_OK) {
            return status;
        }
        skip_space(c);
        if (c->p < c->end && *c->p == ',') {
            c->p++;
            skip_space(c);
            continue;
        }
        if ((status = leave(c, '}')) != SST_PARSE_OK) {
            return status;
        }
        return seen == 0x0fu ? SST_PARSE_OK : SST_PARSE_SCHEMA;
    }
}

sst_parse_status sst_parse_test_line(const char *line, size_t length, sst_test *out)
{
    sst_test local;
    sst_cursor cursor;
    sst_parse_status status;
    size_t trimmed;
    size_t i;

    memset(out, 0, sizeof *out);
    if (length > SST_MAX_LINE) {
        return SST_PARSE_TOO_LONG;
    }
    /* Only trailing CR/LF is trimmed; every other byte must be printable ASCII. */
    trimmed = length;
    while (trimmed > 0 && (line[trimmed - 1u] == '\n' || line[trimmed - 1u] == '\r')) {
        trimmed--;
    }
    for (i = 0; i < trimmed; i++) {
        unsigned char ch = (unsigned char)line[i];
        if (ch < 0x20u || ch > 0x7eu) {
            return SST_PARSE_SYNTAX;
        }
    }
    memset(&local, 0, sizeof local);
    cursor.p = line;
    cursor.end = line + trimmed;
    cursor.depth = 0;
    skip_space(&cursor);
    status = parse_object(&cursor, &local);
    if (status != SST_PARSE_OK) {
        return status;
    }
    skip_space(&cursor);
    if (cursor.p < cursor.end && *cursor.p == ',') {
        cursor.p++;
        skip_space(&cursor);
    }
    if (cursor.p != cursor.end) {
        return SST_PARSE_SYNTAX;
    }
    *out = local;
    return SST_PARSE_OK;
}

const char *sst_parse_status_name(sst_parse_status status)
{
    switch (status) {
    case SST_PARSE_OK: return "SST_PARSE_OK";
    case SST_PARSE_TOO_LONG: return "SST_PARSE_TOO_LONG";
    case SST_PARSE_SYNTAX: return "SST_PARSE_SYNTAX";
    case SST_PARSE_RANGE: return "SST_PARSE_RANGE";
    case SST_PARSE_SCHEMA: return "SST_PARSE_SCHEMA";
    case SST_PARSE_BOUNDS: return "SST_PARSE_BOUNDS";
    }
    return "SST_PARSE_UNKNOWN";
}
