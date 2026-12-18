; ============================================================
; consts.inc - constants shared by every module of MediRush
; ============================================================

DEBUG        = 0          ; 1 = show extra debug info (conditional assembly)

; ---- city map (row stride is 64 so index = row SHL 6 + col) ----
MAP_ROWS     = 20
MAP_COLS     = 40
MAP_STRIDE   = 64
MAP_SIZE     = 1280       ; MAP_ROWS * MAP_STRIDE
MAP_TOP      = 2          ; first console row used by the map
MAP_LEFT     = 1          ; first console column used by the map

; ---- simulation sizes ----
MAX_PAT      = 40         ; emergencies per shift
MAX_AMB      = 3
MAX_HOSP     = 3
MAX_ROUTE    = 300        ; longest stored path
HEAP_MAX     = 64
TREAT_TIME   = 30         ; ticks a patient occupies a bed
SPAWN_PCT    = 12         ; % chance of a new emergency each tick
AGE_LEVEL    = 24         ; waiting ticks needed to raise priority by 1
NAME_COLS    = 8          ; width of one row of the name table

; ---- bed bitmasks (bit = 1 means bed is free) ----
ICU_MASK     = 03h        ; beds 0-1
GEN_MASK     = 0FCh       ; beds 2-7

; ---- ambulance states ----
AMB_IDLE     = 0
AMB_TO_SCENE = 1
AMB_TO_HOSP  = 2

; ---- patient states ----
PST_FREE     = 0
PST_WAIT     = 1          ; in the priority queue
PST_ASSIGNED = 2          ; ambulance on its way
PST_ONBOARD  = 3          ; inside the ambulance
PST_TREAT    = 4          ; occupying a bed
PST_DONE     = 5

; ---- user-interface characters ----
; Set BOX_ASCII = 1 if the box-drawing characters look wrong on your PC
BOX_ASCII    = 0
IF BOX_ASCII
B_TL    = '+'
B_TR    = '+'
B_BL    = '+'
B_BR    = '+'
B_H     = '-'
B_V     = '|'
B_FULL  = '#'
B_SHADE = '.'
B_WALL  = '#'
B_ROAD  = '.'
ELSE
B_TL    = 0DAh            ; corner characters of single-line boxes
B_TR    = 0BFh
B_BL    = 0C0h
B_BR    = 0D9h
B_H     = 0C4h
B_V     = 0B3h
B_FULL  = 0DBh            ; solid block
B_SHADE = 0B0h            ; light shade
B_WALL  = 0B1h            ; buildings
B_ROAD  = 0FAh            ; road dot
ENDIF
