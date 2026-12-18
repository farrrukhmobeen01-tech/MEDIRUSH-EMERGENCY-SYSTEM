; MediRush utility module: random-number generator and basic byte/string functions.
; ============================================================
; MediRush - Hospital Emergency Triage & Ambulance Dispatch
; Course : CEL324 COAL Lab, Bahria University Islamabad
; GitHub : <PUT YOUR REPOSITORY LINK HERE>
; Module : utils.asm  (random numbers and simple string/byte helpers)
; ============================================================
INCLUDE medi.inc

PUBLIC SeedLCG, SetSeed, NextRand, RandRange, CopyBytes, BytesEqual, StrLenScas

.data
lcgSeed DWORD 12345

.code

; Seed the generator from the clock
SeedLCG PROC
    call GetMseconds
    mov lcgSeed, eax
    ret
SeedLCG ENDP

; Use a chosen seed, so that a shift can be repeated
SetSeed PROC USES eax, newSeed:DWORD
    mov eax, newSeed
    mov lcgSeed, eax
    ret
SetSeed ENDP

; Linear congruential generator: seed = seed*1664525 + 1013904223.
; ROR mixes the result bits before returning the random value.
; Returns a pseudo-random DWORD in EAX
NextRand PROC USES ecx edx
    mov eax, lcgSeed
    mov ecx, 1664525
    mul ecx
    add eax, 1013904223
    mov lcgSeed, eax
    ror eax, 8                    ; low bits of an LCG are weak, rotate better ones down
    ret
NextRand ENDP

; EAX = random number in [0, limit)
RandRange PROC USES ecx edx, limit:DWORD
    call NextRand
    xor edx, edx
    mov ecx, limit
    div ecx
    mov eax, edx
    ret
RandRange ENDP

; Copy cnt bytes from src to dst using a simple loop.
CopyBytes PROC USES ecx esi edi, src:PTR BYTE, dst:PTR BYTE, cnt:DWORD
    mov esi, src
    mov edi, dst
    mov ecx, cnt
    cmp ecx, 0
    je copyDone
copyLoop:
    mov al, [esi]
    mov [edi], al
    inc esi
    inc edi
    dec ecx
    jnz copyLoop
copyDone:
    ret
CopyBytes ENDP

; Return EAX = 1 when two byte blocks match; otherwise return 0.
BytesEqual PROC USES ecx edx esi edi, p1:PTR BYTE, p2:PTR BYTE, cnt:DWORD
    mov esi, p1
    mov edi, p2
    mov ecx, cnt
    mov eax, 1
    cmp ecx, 0
    je equalDone
compareLoop:
    mov dl, [esi]
    cmp dl, [edi]
    jne notEqual
    inc esi
    inc edi
    dec ecx
    jnz compareLoop
    jmp equalDone
notEqual:
    mov eax, 0
equalDone:
    ret
BytesEqual ENDP

; Return the number of characters before the zero terminator.
StrLenScas PROC USES esi, s:PTR BYTE
    mov esi, s
    xor eax, eax
lengthLoop:
    cmp BYTE PTR [esi + eax], 0
    je lengthDone
    inc eax
    jmp lengthLoop
lengthDone:
    ret
StrLenScas ENDP

END
