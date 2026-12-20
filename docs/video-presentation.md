# Video presentation policy

This document records the selected presentation policy that turns the
machine's raw seven-bit color code into a 160x192 host picture. It is
presentation policy, not a measurement of a physical television, composite
encoder or CRT. The machine's raw color plane remains the contract; the
presented RGB is a deterministic project-authored conversion.

## Palette provenance and derivation

The 128-entry palette is project-authored from the public 16-hue by
8-luminance structure of the TIA color registers and the documented NTSC
chroma relationship. There is no third-party table in this derivation: no GPL
or unlicensed palette array contributed to these values, and no captured
screenshot was used as an oracle. The derivation is:

    channel = clamp(32 * luma + offset[hue][channel], 0, 255)
    rgb     = 0xff000000 | (red << 16) | (green << 8) | blue

for code `hue * 8 + luma`. The libretro adapter exposes the selection through
the presentation-only `twx_palette` core option, and the option cannot alter
machine state. The 16x3 offset table is:

| hue | red | green | blue |
|-----|-----|-------|------|
| 0 | 0 | 0 | 0 |
| 1 | 48 | 16 | -64 |
| 2 | 64 | -8 | -56 |
| 3 | 64 | -32 | -32 |
| 4 | 64 | -40 | 16 |
| 5 | 48 | -48 | 48 |
| 6 | 16 | -40 | 64 |
| 7 | -16 | -24 | 64 |
| 8 | -48 | -8 | 64 |
| 9 | -64 | 16 | 64 |
| 10 | -64 | 32 | 32 |
| 11 | -48 | 48 | 0 |
| 12 | -32 | 48 | -32 |
| 13 | -16 | 48 | -48 |
| 14 | 0 | 40 | -64 |
| 15 | 16 | 32 | -64 |

## Documented 128-entry table

Each line names the code, its hue and luminance, and the derived six-digit
RGB. The doc/data gate requires this block to match the independent expected
header exactly.

```text
code 000 hue 00 luma 0 rgb 000000
code 001 hue 00 luma 1 rgb 202020
code 002 hue 00 luma 2 rgb 404040
code 003 hue 00 luma 3 rgb 606060
code 004 hue 00 luma 4 rgb 808080
code 005 hue 00 luma 5 rgb a0a0a0
code 006 hue 00 luma 6 rgb c0c0c0
code 007 hue 00 luma 7 rgb e0e0e0
code 008 hue 01 luma 0 rgb 301000
code 009 hue 01 luma 1 rgb 503000
code 010 hue 01 luma 2 rgb 705000
code 011 hue 01 luma 3 rgb 907020
code 012 hue 01 luma 4 rgb b09040
code 013 hue 01 luma 5 rgb d0b060
code 014 hue 01 luma 6 rgb f0d080
code 015 hue 01 luma 7 rgb fff0a0
code 016 hue 02 luma 0 rgb 400000
code 017 hue 02 luma 1 rgb 601800
code 018 hue 02 luma 2 rgb 803808
code 019 hue 02 luma 3 rgb a05828
code 020 hue 02 luma 4 rgb c07848
code 021 hue 02 luma 5 rgb e09868
code 022 hue 02 luma 6 rgb ffb888
code 023 hue 02 luma 7 rgb ffd8a8
code 024 hue 03 luma 0 rgb 400000
code 025 hue 03 luma 1 rgb 600000
code 026 hue 03 luma 2 rgb 802020
code 027 hue 03 luma 3 rgb a04040
code 028 hue 03 luma 4 rgb c06060
code 029 hue 03 luma 5 rgb e08080
code 030 hue 03 luma 6 rgb ffa0a0
code 031 hue 03 luma 7 rgb ffc0c0
code 032 hue 04 luma 0 rgb 400010
code 033 hue 04 luma 1 rgb 600030
code 034 hue 04 luma 2 rgb 801850
code 035 hue 04 luma 3 rgb a03870
code 036 hue 04 luma 4 rgb c05890
code 037 hue 04 luma 5 rgb e078b0
code 038 hue 04 luma 6 rgb ff98d0
code 039 hue 04 luma 7 rgb ffb8f0
code 040 hue 05 luma 0 rgb 300030
code 041 hue 05 luma 1 rgb 500050
code 042 hue 05 luma 2 rgb 701070
code 043 hue 05 luma 3 rgb 903090
code 044 hue 05 luma 4 rgb b050b0
code 045 hue 05 luma 5 rgb d070d0
code 046 hue 05 luma 6 rgb f090f0
code 047 hue 05 luma 7 rgb ffb0ff
code 048 hue 06 luma 0 rgb 100040
code 049 hue 06 luma 1 rgb 300060
code 050 hue 06 luma 2 rgb 501880
code 051 hue 06 luma 3 rgb 7038a0
code 052 hue 06 luma 4 rgb 9058c0
code 053 hue 06 luma 5 rgb b078e0
code 054 hue 06 luma 6 rgb d098ff
code 055 hue 06 luma 7 rgb f0b8ff
code 056 hue 07 luma 0 rgb 000040
code 057 hue 07 luma 1 rgb 100860
code 058 hue 07 luma 2 rgb 302880
code 059 hue 07 luma 3 rgb 5048a0
code 060 hue 07 luma 4 rgb 7068c0
code 061 hue 07 luma 5 rgb 9088e0
code 062 hue 07 luma 6 rgb b0a8ff
code 063 hue 07 luma 7 rgb d0c8ff
code 064 hue 08 luma 0 rgb 000040
code 065 hue 08 luma 1 rgb 001860
code 066 hue 08 luma 2 rgb 103880
code 067 hue 08 luma 3 rgb 3058a0
code 068 hue 08 luma 4 rgb 5078c0
code 069 hue 08 luma 5 rgb 7098e0
code 070 hue 08 luma 6 rgb 90b8ff
code 071 hue 08 luma 7 rgb b0d8ff
code 072 hue 09 luma 0 rgb 001040
code 073 hue 09 luma 1 rgb 003060
code 074 hue 09 luma 2 rgb 005080
code 075 hue 09 luma 3 rgb 2070a0
code 076 hue 09 luma 4 rgb 4090c0
code 077 hue 09 luma 5 rgb 60b0e0
code 078 hue 09 luma 6 rgb 80d0ff
code 079 hue 09 luma 7 rgb a0f0ff
code 080 hue 10 luma 0 rgb 002020
code 081 hue 10 luma 1 rgb 004040
code 082 hue 10 luma 2 rgb 006060
code 083 hue 10 luma 3 rgb 208080
code 084 hue 10 luma 4 rgb 40a0a0
code 085 hue 10 luma 5 rgb 60c0c0
code 086 hue 10 luma 6 rgb 80e0e0
code 087 hue 10 luma 7 rgb a0ffff
code 088 hue 11 luma 0 rgb 003000
code 089 hue 11 luma 1 rgb 005020
code 090 hue 11 luma 2 rgb 107040
code 091 hue 11 luma 3 rgb 309060
code 092 hue 11 luma 4 rgb 50b080
code 093 hue 11 luma 5 rgb 70d0a0
code 094 hue 11 luma 6 rgb 90f0c0
code 095 hue 11 luma 7 rgb b0ffe0
code 096 hue 12 luma 0 rgb 003000
code 097 hue 12 luma 1 rgb 005000
code 098 hue 12 luma 2 rgb 207020
code 099 hue 12 luma 3 rgb 409040
code 100 hue 12 luma 4 rgb 60b060
code 101 hue 12 luma 5 rgb 80d080
code 102 hue 12 luma 6 rgb a0f0a0
code 103 hue 12 luma 7 rgb c0ffc0
code 104 hue 13 luma 0 rgb 003000
code 105 hue 13 luma 1 rgb 105000
code 106 hue 13 luma 2 rgb 307010
code 107 hue 13 luma 3 rgb 509030
code 108 hue 13 luma 4 rgb 70b050
code 109 hue 13 luma 5 rgb 90d070
code 110 hue 13 luma 6 rgb b0f090
code 111 hue 13 luma 7 rgb d0ffb0
code 112 hue 14 luma 0 rgb 002800
code 113 hue 14 luma 1 rgb 204800
code 114 hue 14 luma 2 rgb 406800
code 115 hue 14 luma 3 rgb 608820
code 116 hue 14 luma 4 rgb 80a840
code 117 hue 14 luma 5 rgb a0c860
code 118 hue 14 luma 6 rgb c0e880
code 119 hue 14 luma 7 rgb e0ffa0
code 120 hue 15 luma 0 rgb 102000
code 121 hue 15 luma 1 rgb 304000
code 122 hue 15 luma 2 rgb 506000
code 123 hue 15 luma 3 rgb 708020
code 124 hue 15 luma 4 rgb 90a040
code 125 hue 15 luma 5 rgb b0c060
code 126 hue 15 luma 6 rgb d0e080
code 127 hue 15 luma 7 rgb f0ffa0
```

The palette is deliberately non-injective: codes 16 and 24, 56 and 64, and
88, 96 and 104 collide, so an RGB-only check cannot distinguish those codes.
That is why the native-index plane is hashed before conversion.

## Timing rationals

The video contract is the exact rational `3579545/59736` (the NTSC color clock
over a 262-line by 228-clock frame), whose six-decimal documentation value is
`59.922743` frames per second. The display aspect is the exact rational `4/3`,
published as `4:3`.

The host pacing and audio stage use a separate declared clock,
`39375000/11`. The audio stage advances `528000/39375000` of an output sample
per color clock, which is exactly 48,000 Hz under that clock. The video
rational `3579545/59736` is not the source of the 48 kHz ratio; do not derive
the audio rate from it.

## Presentation policy

The presentation crops the machine's raw stream to `160x192`: it treats the
first 68 clocks of each 228-clock line as HBLANK, takes picture clocks 68
through 227, and maps source rows 38 through 229 to crop rows 0 through 191.
A nonzero video flag in the visible window applies the blank override, which
presents black in the RGB plane while the native seven-bit code plane retains
the machine's raw code. The crop and blanking rule is presentation policy,
distinct from machine timing.

## Limits

The presented RGB is a deterministic project-authored conversion. It is not a measured composite or CRT color. The palette is not a claim about analog
signal levels, phosphor response or a specific console revision. Only the NTSC
television standard is offered. No PAL profile exists and no SECAM profile
exists; no host or adapter advertises a PAL or SECAM region, so this is a
documented non-goal rather than a compatibility claim. Reopen a PAL or SECAM
profile only when all four conditions exist: a permitted PAL workload; a
reviewed primary-source timing, color and palette derivation; an audio-resampler and snapshot-format decision; and a project-authored PAL diagnostic.
No PAL profile is advertised by any host or adapter.
