; MediRush console front end: splash screen, login, menu, and simulation loop.
; ============================================================
; MediRush - Hospital Emergency Triage & Ambulance Dispatch
; Course : CEL324 COAL Lab, Bahria University Islamabad
; GitHub : <PUT YOUR REPOSITORY LINK HERE>
; Module : main.asm  (splash, login, menu, simulation loop)
; Login passwords: FARRUKH033  or  ABDULLAH048  (not case sensitive)
; ============================================================
INCLUDE medi.inc

.stack 4096

PUBLIC gTick, paused, delayMs

.data
gTick     DWORD 0
paused    DWORD 0
delayMs   DWORD 250

pwdA      BYTE "FARRUKH033"
PWD_A_LEN = 10
pwdB      BYTE "ABDULLAH048"
PWD_B_LEN = 11
nameA     BYTE "FARRUKH",0
nameB     BYTE "ABDULLAH",0
inBuf     BYTE 40 DUP(0)

; severity table for the random generator: 10% sev1, 20% sev2, 30% sev3, 20% sev4, 20% sev5
sevTable  BYTE 1,1,2,2,2,2,3,3,3,3,3,3,4,4,4,4,5,5,5,5

sLogHdr   BYTE "  SAVED PATIENT LOG  (medirush_log.txt)",0Dh,0Ah,0Dh,0Ah,0
sPressKey BYTE 0Dh,0Ah,"Press any key to return to the menu...",0

.code

main PROC
    call SplashScreen
loginAgain:                            ; logout comes back here
    call Login
    test eax, eax
    jz closeProgram
menuLoop:
    call MenuScreen                    ; EAX = 0..5
    cmp eax, 0
    je opt1
    cmp eax, 1
    je opt2
    cmp eax, 2
    je opt3
    cmp eax, 3
    je opt4
    cmp eax, 4
    je opt5
    cmp eax, 5
    je opt6
    cmp eax, 6
    je opt7
    cmp eax, 7
    je loginAgain                      ; logout
    jmp closeProgram
opt1:
    call RunSim
    jmp menuLoop
opt2:
    call Clrscr
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov edx, OFFSET sLogHdr
    call WriteString
    mov eax, lightGray + (black * 16)
    call SetTextColor
    call ShowSavedLog
    mov edx, OFFSET sPressKey
    call WriteString
    call ReadChar
    jmp menuLoop
opt3:
    call ShowStats
    jmp menuLoop
opt4:
    call ShowSorted
    jmp menuLoop
opt5:
    call SearchByID
    jmp menuLoop
opt6:
    call CompareAlgorithms
    jmp menuLoop
opt7:
    call DeletePatient
    jmp menuLoop
closeProgram:
    mov eax, lightGray + (black * 16)
    call SetTextColor
    call Clrscr
    exit
main ENDP

; ---- login: 3 tries, masked input, two valid passwords (either user) ----
; Input is converted to upper case first, then simple loops check the length
; and compare the entered password with both stored passwords.
Login PROC USES ebx ecx edx esi
    mov ebx, 1                         ; attempt number
tryLogin:
    INVOKE DrawLoginScreen, ebx
    INVOKE ReadPassword, OFFSET inBuf, 30
    mov esi, OFFSET inBuf              ; make letters upper case
upLoop:
    mov al, [esi]
    test al, al
    jz upDone
    cmp al, 'a'
    jb upNext
    cmp al, 'z'
    ja upNext
    and al, 0DFh                       ; clear bit 5: 'a' -> 'A'
    mov [esi], al
upNext:
    inc esi
    jmp upLoop
upDone:
    INVOKE StrLenScas, OFFSET inBuf
    cmp eax, PWD_A_LEN
    jne checkB
    INVOKE BytesEqual, OFFSET inBuf, OFFSET pwdA, PWD_A_LEN
    cmp eax, 1
    jne checkB
    mov esi, OFFSET nameA
    jmp loginOk
checkB:
    INVOKE StrLenScas, OFFSET inBuf
    cmp eax, PWD_B_LEN
    jne badPwd
    INVOKE BytesEqual, OFFSET inBuf, OFFSET pwdB, PWD_B_LEN
    cmp eax, 1
    jne badPwd
    mov esi, OFFSET nameB
    jmp loginOk
badPwd:
    INVOKE LoginMessage, 0
    mov eax, 1200
    call Delay
    inc ebx
    cmp ebx, 3
    jbe tryLogin
    INVOKE LoginMessage, 2
    mov eax, 1500
    call Delay
    xor eax, eax
    ret
loginOk:
    INVOKE LoginWelcome, esi
    mov eax, 1200
    call Delay
    mov eax, 1
    ret
Login ENDP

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

; ---- one step of the world (used by the live screen and the comparison) ----
SimTick PROC
    inc gTick
    call SpawnEmergency
    test gTick, 7                      ; every 8 ticks re-age the queue
    jnz skipAge
    call AgePatients
skipAge:
    call Dispatch
    call StepAmbulances
    call ReleaseDone
    ret
SimTick ENDP

; ---- the live simulation ----
RunSim PROC USES eax
    call ResetAll
    mov schedPolicy, 0
    call DrawFrame
simLoop:
    call ReadKey                       ; non-blocking: ZF=1 when no key
    jz noKey
    or al, 20h                         ; to lower case
    cmp al, 'q'
    je simEnd
    cmp al, 'p'
    jne key1
    xor paused, 1                      ; toggle pause
    jmp noKey
key1:
    cmp al, 'b'
    jne key2
    call BlockRandom                   ; EAX = 1 if a road was blocked
    INVOKE AlertRoad, eax
    call MarkReplan
    jmp noKey
key2:
    cmp al, 'u'
    jne key3
    call UnblockAll
    INVOKE AlertRoad, 2
    call MarkReplan
    jmp noKey
key3:
    cmp al, 'e'
    jne key4
    call ForceSpawn
    jmp noKey
key4:
    cmp al, '+'
    jne key5
    cmp delayMs, 60
    jbe noKey
    sub delayMs, 50
    jmp noKey
key5:
    cmp al, '-'
    jne key6
    cmp delayMs, 950
    jae noKey
    add delayMs, 50
    jmp noKey
key6:
    cmp al, 's'
    jne key7
    call SaveLog
    jmp noKey
key7:
    cmp al, 'm'
    jne noKey
    call AddManualPatient

noKey:
    cmp paused, 0
    jne drawIt
    call SimTick
drawIt:
    call DrawAll
    mov eax, delayMs
    call Delay
    cmp doneCount, MAX_PAT             ; shift over when everyone is treated
    jb simLoop
simEnd:
    call SaveLog
    mov recordsSaved, 1
    call ShowStats
    ret
RunSim ENDP

END main
