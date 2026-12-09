; Project-owned Atari 2600/RIOT register definitions used by Beacon Relay.
; Values are the TIA write-register offsets and RIOT addresses documented in
; the project's hardware-timing notes. No assembler-provided include is used.

VSYNC   = $00
VBLANK  = $01
WSYNC   = $02
COLUP0  = $06
COLUP1  = $07
COLUPF  = $08
COLUBK  = $09
CTRLPF  = $0A
NUSIZ0  = $04
NUSIZ1  = $05
PF0     = $0D
PF1     = $0E
PF2     = $0F
RESP0   = $10
RESP1   = $11
RESM0   = $12
RESM1   = $13
RESBL   = $14
GRP0    = $1B
GRP1    = $1C
ENAM0   = $1D
ENAM1   = $1E
ENABL   = $1F
HMM0    = $22
HMM1    = $23
HMBL    = $24
VDELP0  = $25
VDELP1  = $26
HMP0    = $20
HMP1    = $21
HMOVE   = $2A
AUDC0   = $15
AUDF0   = $17
AUDV0   = $19

INPT4   = $0C
SWCHA   = $0280
SWCHB   = $0282
INTIM   = $0284
TIM64T  = $0296
