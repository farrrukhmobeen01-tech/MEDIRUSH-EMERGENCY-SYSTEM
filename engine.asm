; MediRush GUI engine: login check, shift reset, emergency generation, and one simulation tick.
; engine.asm - replaces main.asm in the GUI build (all logic stays in ASM)
INCLUDE medi.inc
PUBLIC gTick, paused, delayMs
ForceSpawn PROTO
SpawnEmergency PROTO
ResetAll PROTO
GuiTick PROTO
CheckLogin PROTO, s:PTR BYTE

.data
gTick     DWORD 0
paused    DWORD 0
delayMs   DWORD 250

pwdA      BYTE "FARRUKH033"
PWD_A_LEN = 10
pwdB      BYTE "ABDULLAH048"
PWD_B_LEN = 11

; severity table for the random generator: 10% sev1, 20% sev2, 30% sev3, 20% sev4, 20% sev5
sevTable  BYTE 1,1,2,2,2,2,3,3,3,3,3,3,4,4,4,4,5,5,5,5

.code
; EAX = 1 (Farrukh), 2 (Abdullah), 0 = wrong. s is upper-cased in place
CheckLogin PROC USES esi, s:PTR BYTE
    mov esi, s
upLoop:
    mov al, [esi]
    test al, al
    jz upDone
    cmp al, 'a'
    jb upNext
    cmp al, 'z'
    ja upNext
    and al, 0DFh
    mov [esi], al
upNext:
    inc esi
    jmp upLoop
upDone:
    INVOKE StrLenScas, s
    cmp eax, PWD_A_LEN
    jne checkB
    INVOKE BytesEqual, s, OFFSET pwdA, PWD_A_LEN
    cmp eax, 1
    jne bad
    ret
checkB:
    cmp eax, PWD_B_LEN
    jne bad
    INVOKE BytesEqual, s, OFFSET pwdB, PWD_B_LEN
    cmp eax, 1
    jne bad
    mov eax, 2
    ret
bad:
    xor eax, eax
    ret
CheckLogin ENDP

; ---- reset everything for a new shift ----
ResetAll PROC USES eax
    call BuildMap
    call ResetPatients
    call ResetFleet
    call HeapClear
    call ClearAlerts
    mov hospBeds, 0FFh
    mov hospBeds + 4, 0FFh
    mov hospBeds + 8, 0FFh
    mov gTick, 0
    mov paused, 0
    mov logPtr, OFFSET logBuf
    mov recordsSaved, 0
    call SeedLCG
    ret
ResetAll ENDP

; ---- create an emergency on a random free road cell ----
ForceSpawn PROC USES eax ebx ecx edx
    cmp patCount, MAX_PAT
    jae spawnEnd
    mov ecx, 500
pickCell:
    INVOKE RandRange, MAP_SIZE
    cmp mapData[eax], '.'
    jne pickAgain
    mov ebx, eax                       ; location
    INVOKE RandRange, 20
    movzx edx, sevTable[eax]           ; severity from weighted table
    INVOKE CreatePatient, ebx, edx
    jmp spawnEnd
pickAgain:
    loop pickCell
spawnEnd:
    ret
ForceSpawn ENDP

; ---- random chance of a new emergency each tick ----
SpawnEmergency PROC USES eax
    cmp patCount, MAX_PAT
    jae noSpawn
    INVOKE RandRange, 100
    cmp eax, SPAWN_PCT
    jae noSpawn
    call ForceSpawn
noSpawn:
    ret
SpawnEmergency ENDP

; one simulation step (same order as the console RunSim loop)
GuiTick PROC USES ebx esi edi
    inc gTick
    call SpawnEmergency
    test gTick, 7
    jnz skipAge
    call AgePatients
skipAge:
    call Dispatch
    call StepAmbulances
    call ReleaseDone
    ret
GuiTick ENDP
END
