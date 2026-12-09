; Register definitions for the f8game guest, written for this project from the
; register tables of the Stella Programmer's Guide
; (https://www.ataricompendium.com/archives/documents/tech_docs/2600_Stella_Guide_12-3-79_reformatted.pdf)
; and the R6532 data sheet. Only the registers the guest uses are defined. No
; assembler-distributed header is included.

; TIA write registers (zero-page addresses)
VSYNC   = $00
VBLANK  = $01
WSYNC   = $02
COLUPF  = $08
COLUBK  = $09
CTRLPF  = $0A
PF0     = $0D
PF1     = $0E
PF2     = $0F
AUDC0   = $15
AUDF0   = $17
AUDV0   = $19

; TIA read register (the zero-page address reads INPT4: fire button, bit 7)
INPT4   = $0C

; RIOT ports and timer
SWCHA   = $0280
SWCHB   = $0282
INTIM   = $0284
TIM64T  = $0296
