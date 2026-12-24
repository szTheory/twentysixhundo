; Register definitions for the pal_diagnostic guest, written for this project
; from the register tables of the Stella Programmer's Guide
; (https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
; and the R6532 data sheet. Only the registers this fixture's authored schedule
; names are defined. No assembler-distributed header is included.

; TIA write registers (zero-page addresses)
VSYNC   = $00
VBLANK  = $01
WSYNC   = $02
COLUPF  = $08
COLUBK  = $09
COLUP0  = $06
COLUP1  = $07
AUDC0   = $15
AUDF0   = $17
AUDV0   = $19

; TIA read registers: the collision latches and the live input ports. The
; collision latches are named for the coverage list even though this guest
; does not read them; a later lane may.
CXM0P   = $00
CXM1P   = $01
CXP0FB  = $02
CXP1FB  = $03
CXM0FB  = $04
CXM1FB  = $05
CXBLPF  = $06
CXPPMM  = $07
INPT4   = $0C
INPT5   = $0D

; RIOT ports and timer
SWCHA   = $0280
SWCHB   = $0282
INTIM   = $0284
TIMINT  = $0285
TIM64T  = $0296
