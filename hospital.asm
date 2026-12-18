; MediRush hospital module: choose a hospital and reserve/release beds.
; ============================================================
; Module : hospital.asm  (beds stored as bits: 1 = free)
; Bits 0-1 = ICU beds, bits 2-7 = general beds
; Critical patients (severity 1-2) prefer ICU, others go to general.
; ============================================================
INCLUDE medi.inc

PUBLIC FindHospital, ReserveBed, ReleaseBed, CountFree, hospBeds

.data
hospBeds DWORD 0FFh, 0FFh, 0FFh

.code

; After BFS from the patient: EAX = nearest hospital (by road distance)
; that has a suitable free bed, or -1
FindHospital PROC USES ebx ecx edx esi, sev:DWORD
    mov esi, -1                        ; best hospital
    mov edx, 7FFFFFFFh                 ; best distance
    xor ebx, ebx
hospLoop:
    mov eax, hospBeds[ebx*4]
    cmp sev, 2
    jle anyBed                         ; critical: ICU or general
    and eax, GEN_MASK                  ; others: general only
anyBed:
    test eax, eax
    jz nextHosp
    mov ecx, hospIdx[ebx*4]
    mov eax, distArr[ecx*4]
    cmp eax, 0
    jl nextHosp                        ; unreachable (blocked roads)
    cmp eax, edx
    jge nextHosp
    mov edx, eax
    mov esi, ebx
nextHosp:
    inc ebx
    cmp ebx, MAX_HOSP
    jb hospLoop
    mov eax, esi
    ret
FindHospital ENDP

; Take a bed in hospital h. EAX = bed number (0-7)
ReserveBed PROC USES ebx ecx edx, h:DWORD, sev:DWORD
    mov ebx, h
    mov edx, hospBeds[ebx*4]
    cmp sev, 2
    jg useGeneral
    mov eax, edx
    and eax, ICU_MASK
    jnz chooseBed                      ; use ICU when one is free
useGeneral:
    mov eax, edx
    and eax, GEN_MASK                  ; otherwise use a general bed
chooseBed:
    xor ecx, ecx                       ; start checking at bed zero
findFreeBed:
    test eax, 1                        ; is the lowest bit set?
    jnz bedFound
    shr eax, 1                         ; check the next bed bit
    inc ecx
    cmp ecx, 8
    jb findFreeBed
    mov eax, -1                        ; safety return; normally never reached
    ret
bedFound:
    mov eax, 1
    shl eax, cl                        ; create a mask for the selected bed
    not eax
    and hospBeds[ebx*4], eax           ; clear that bit (bed is now occupied)
    mov eax, ecx                       ; return the bed number
    ret
ReserveBed ENDP

; Free bed number `bed` in hospital h
ReleaseBed PROC USES ebx ecx, h:DWORD, bed:DWORD
    mov ebx, h
    mov ecx, bed
    mov eax, 1
    shl eax, cl                        ; make a mask for this bed
    or hospBeds[ebx*4], eax            ; set bit to one (bed is free)
    ret
ReleaseBed ENDP

; Return the number of free beds selected by bitsMask.
CountFree PROC USES ebx ecx edx, h:DWORD, bitsMask:DWORD
    mov ebx, h
    mov edx, hospBeds[ebx*4]
    and edx, bitsMask
    xor eax, eax                       ; EAX = free-bed counter
    mov ecx, 8
countLoop:
    test edx, 1                        ; check the lowest bit
    jz nextBit
    inc eax
nextBit:
    shr edx, 1                         ; move the next bit into position zero
    loop countLoop
    ret
CountFree ENDP

END
