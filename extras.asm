; MediRush extra features: manual patient entry, algorithm comparison, and record deletion.
; ============================================================
; Module : extras.asm  (manual patient, algorithm comparison)
; ============================================================
INCLUDE medi.inc

GuiTick PROTO

PUBLIC AddManualPatient, CompareAlgorithms, DeletePatient, recordsSaved
PUBLIC resFcfs, resUrgent, CompareAlgorithmsData, DeletePatientByID

.data
nameBuf   BYTE 32 DUP(0)
defName   BYTE "Patient",0
sAskName  BYTE " Patient name (max 7 letters), then Enter: ",0
sAskSev   BYTE " Severity 1-5 (1 = critical): ",0
sAskPlace BYTE " Arrows = move +   Enter = place on a road   Esc = cancel",0
sFull     BYTE " Limit of 40 patients reached. Press any key.",0

cmpSeed   DWORD 0
recordsSaved DWORD 0            ; 1 = the records in memory are the saved log
sDelHdr   BYTE "  DELETE A PATIENT RECORD",0Dh,0Ah,0Dh,0Ah,0
sDelNone  BYTE "  No patient records yet. Run a simulation first.",0Dh,0Ah,0
sDelAsk   BYTE "  Enter patient ID to delete: ",0
sDelBad   BYTE "  No patient with that ID.",0Dh,0Ah,0
sDelSure  BYTE 0Dh,0Ah,"  Delete this record? (Y/N) ",0
sDelYes   BYTE 0Dh,0Ah,"  Record deleted.",0Dh,0Ah,0
sDelNo    BYTE 0Dh,0Ah,"  Nothing was deleted.",0Dh,0Ah,0
curCell   DWORD 0               ; cursor cell while placing a patient
resFcfs   DWORD 4 DUP(0)        ; avg all, avg critical (x100), worst critical, ticks
resUrgent DWORD 4 DUP(0)

sCmpHdr   BYTE "  ALGORITHM COMPARISON  (same 40 emergencies, two queue rules)",0
sCols     BYTE "  Result (in ticks, lower is better)   First-come   Urgent-first",0
sRow1     BYTE "  Average response, all patients",0
sRow2     BYTE "  Average response, severity 1-2",0
sRow3     BYTE "  Worst response, severity 1-2",0
sRow4     BYTE "  Total shift length",0
sWorking  BYTE "  Simulating...",0

.code

; ---- show a prompt on the legend row, cursor stays after the text ----
ShowPrompt PROC USES eax edx, msg:PTR BYTE
    mov eax, black + (yellow * 16)
    call SetTextColor
    INVOKE GoXY, 0, 23
    INVOKE WriteStrPad, msg, 78
    INVOKE GoXY, 0, 23
    mov edx, msg
    call WriteString
    ret
ShowPrompt ENDP

; ---- the user creates a patient: name, severity, place on the map ----
AddManualPatient PROC USES eax ebx ecx edx esi edi
    cmp patCount, MAX_PAT
    jb canAdd
    INVOKE ShowPrompt, OFFSET sFull
    call ReadChar
    jmp leaveIt
canAdd:
    mov edi, OFFSET nameBuf             ; clear the old name
    mov ecx, 32
    mov al, 0
clearName:
    mov BYTE PTR [edi], al
    inc edi
    loop clearName
    INVOKE ShowPrompt, OFFSET sAskName
    mov edx, OFFSET nameBuf
    mov ecx, 20
    call ReadString
    mov nameBuf[7], 0                   ; a name field holds 7 letters + 0
    cmp nameBuf[0], 0
    jne haveName
    INVOKE CopyBytes, OFFSET defName, OFFSET nameBuf, 8
haveName:
    call DrawFrame                      ; typing may have disturbed the screen
    call DrawAll
    INVOKE ShowPrompt, OFFSET sAskSev
askSev:
    call ReadChar
    cmp al, '1'
    jb askSev
    cmp al, '5'
    ja askSev
    sub al, '0'
    movzx esi, al                       ; ESI = severity

    INVOKE ShowPrompt, OFFSET sAskPlace
    mov ebx, 9 * MAP_STRIDE + 17        ; EBX = cursor cell (a road)
showCursor:
    mov curCell, ebx                    ; ReadKey overwrites EBX
    call DrawAll
    INVOKE PutCell, ebx, '+', white + (magenta * 16)
waitKey:
    call ReadKey
    jnz gotKey
    mov eax, 25
    call Delay
    jmp waitKey
gotKey:
    mov ebx, curCell                    ; get the cursor back
    cmp al, 1Bh                         ; Esc
    je cancelled
    cmp al, 0Dh                         ; Enter
    je placeIt
    mov ecx, ebx                        ; ECX = column, EDI = row
    and ecx, MAP_STRIDE - 1
    mov edi, ebx
    shr edi, 6
    cmp dx, 26h                         ; up
    jne notUp
    cmp edi, 0
    je waitKey
    INVOKE DrawCellBase, ebx
    sub ebx, MAP_STRIDE
    jmp showCursor
notUp:
    cmp dx, 28h                         ; down
    jne notDown
    cmp edi, MAP_ROWS - 1
    jae waitKey
    INVOKE DrawCellBase, ebx
    add ebx, MAP_STRIDE
    jmp showCursor
notDown:
    cmp dx, 25h                         ; left
    jne notLeft
    cmp ecx, 0
    je waitKey
    INVOKE DrawCellBase, ebx
    dec ebx
    jmp showCursor
notLeft:
    cmp dx, 27h                         ; right
    jne waitKey
    cmp ecx, MAP_COLS - 1
    jae waitKey
    INVOKE DrawCellBase, ebx
    inc ebx
    jmp showCursor
placeIt:
    cmp mapData[ebx], '.'               ; only on an open road
    jne waitKey
    INVOKE CreatePatient, ebx, esi
    INVOKE PatientAddr, eax
    lea edi, (PATIENT PTR [eax]).pname
    INVOKE CopyBytes, OFFSET nameBuf, edi, NAME_COLS
cancelled:
    INVOKE DrawCellBase, ebx
leaveIt:
    call DrawFrame
    call DrawAll
    ret
AddManualPatient ENDP

; ---- run one whole shift without drawing and store four results ----
RunSilent PROC USES eax ebx ecx edx esi edi, rule:DWORD, res:PTR DWORD
    LOCAL sumCrit:DWORD, numCrit:DWORD, worst:DWORD
    call ResetAll
    INVOKE SetSeed, cmpSeed             ; same seed = same emergencies
    mov eax, rule
    mov schedPolicy, eax
runLoop:
    call GuiTick
    cmp doneCount, MAX_PAT
    jae runDone
    cmp gTick, 20000                    ; safety stop
    jb runLoop
runDone:
    mov sumCrit, 0
    mov numCrit, 0
    mov worst, 0
    xor ebx, ebx
scan:
    cmp ebx, patCount
    jae scanned
    INVOKE PatientAddr, ebx
    mov esi, eax
    cmp (PATIENT PTR [esi]).severity, 2
    ja scanNext
    mov eax, (PATIENT PTR [esi]).respTime
    add sumCrit, eax
    inc numCrit
    cmp eax, worst
    jbe scanNext
    mov worst, eax
scanNext:
    inc ebx
    jmp scan
scanned:
    mov edi, res
    mov eax, totalResp                  ; average x 100
    imul eax, 100
    xor edx, edx
    mov ecx, respCount
    test ecx, ecx
    jz noAll
    div ecx
noAll:
    mov [edi], eax
    mov eax, sumCrit
    imul eax, 100
    xor edx, edx
    mov ecx, numCrit
    test ecx, ecx
    jz noCrit
    div ecx
noCrit:
    mov [edi + 4], eax
    mov eax, worst
    mov [edi + 8], eax
    mov eax, gTick
    mov [edi + 12], eax
    ret
RunSilent ENDP

; ---- menu option: first-come-first-served against urgent-first ----
CompareAlgorithms PROC USES eax ebx edx
    call Clrscr
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov edx, OFFSET sWorking
    call WriteString
    call GetMseconds
    mov cmpSeed, eax
    INVOKE RunSilent, 1, OFFSET resFcfs
    INVOKE RunSilent, 0, OFFSET resUrgent    ; run last: records show this one

    call Clrscr
    mov eax, yellow + (black * 16)
    call SetTextColor
    INVOKE GoXY, 0, 2
    mov edx, OFFSET sCmpHdr
    call WriteString
    mov eax, lightCyan + (black * 16)
    call SetTextColor
    INVOKE GoXY, 0, 5
    mov edx, OFFSET sCols
    call WriteString
    mov eax, white + (black * 16)
    call SetTextColor
    INVOKE GoXY, 0, 7
    mov edx, OFFSET sRow1
    call WriteString
    INVOKE GoXY, 0, 9
    mov edx, OFFSET sRow2
    call WriteString
    INVOKE GoXY, 0, 11
    mov edx, OFFSET sRow3
    call WriteString
    INVOKE GoXY, 0, 13
    mov edx, OFFSET sRow4
    call WriteString

    INVOKE GoXY, 39, 7
    INVOKE PrintFixed2, resFcfs
    INVOKE GoXY, 52, 7
    INVOKE PrintFixed2, resUrgent
    INVOKE GoXY, 39, 9
    INVOKE PrintFixed2, resFcfs + 4
    INVOKE GoXY, 52, 9
    INVOKE PrintFixed2, resUrgent + 4
    INVOKE GoXY, 39, 11
    mov eax, resFcfs + 8
    call WriteDec
    INVOKE GoXY, 52, 11
    mov eax, resUrgent + 8
    call WriteDec
    INVOKE GoXY, 39, 13
    mov eax, resFcfs + 12
    call WriteDec
    INVOKE GoXY, 52, 13
    mov eax, resUrgent + 12
    call WriteDec

    mov eax, lightGray + (black * 16)
    call SetTextColor
    INVOKE GoXY, 0, 16
    call WaitMsg
    ret
CompareAlgorithms ENDP

; ---- menu option: remove one patient record ----
DeletePatient PROC USES eax ebx ecx edx esi edi
    mov eax, yellow + (black * 16)
    call SetTextColor
    call Clrscr
    mov edx, OFFSET sDelHdr
    call WriteString
    mov eax, lightGray + (black * 16)
    call SetTextColor
    cmp patCount, 0
    jne haveRecords
    mov edx, OFFSET sDelNone
    call WriteString
    jmp delEnd
haveRecords:
    mov edx, OFFSET sDelAsk
    call WriteString
    call ReadDec
    INVOKE FindPatientByID, eax        ; binary search
    cmp eax, -1
    jne foundOne
    mov edx, OFFSET sDelBad
    call WriteString
    jmp delEnd
foundOne:
    mov ebx, eax                       ; EBX = slot
    call Crlf
    call PrintTableHeader
    INVOKE PrintPatient, ebx
    mov edx, OFFSET sDelSure
    call WriteString
    call ReadChar
    or al, 20h
    cmp al, 'y'
    je doDelete
    mov edx, OFFSET sDelNo
    call WriteString
    jmp delEnd
doDelete:
    INVOKE PatientAddr, ebx
    mov esi, eax
    cmp (PATIENT PTR [esi]).status, PST_DONE
    jne notDone
    dec doneCount
notDone:
    cmp (PATIENT PTR [esi]).status, PST_ONBOARD
    jb noResponse                      ; no response time counted yet
    mov eax, (PATIENT PTR [esi]).respTime
    sub totalResp, eax
    dec respCount
noResponse:
    mov ecx, patCount                  ; move the later records up one place
    sub ecx, ebx
    dec ecx
    imul ecx, SIZEOF PATIENT            ; number of bytes to move
    mov edi, esi                        ; destination = deleted record
    add esi, SIZEOF PATIENT             ; source = next record
    cmp ecx, 0
    je shiftFinished
shiftRecords:
    mov al, [esi]
    mov [edi], al
    inc esi
    inc edi
    dec ecx
    jnz shiftRecords
shiftFinished:
    dec patCount
    cmp recordsSaved, 1                ; also rewrite the saved log
    jne deleted
    mov logPtr, OFFSET logBuf
    xor ebx, ebx
rebuild:
    cmp ebx, patCount
    jae rebuilt
    INVOKE PatientAddr, ebx
    cmp (PATIENT PTR [eax]).status, PST_DONE
    jne nextRow
    INVOKE AppendLog, ebx
nextRow:
    inc ebx
    jmp rebuild
rebuilt:
    call SaveLog
deleted:
    mov edx, OFFSET sDelYes
    call WriteString
delEnd:
    mov eax, lightGray + (black * 16)
    call SetTextColor
    call Crlf
    call WaitMsg
    ret
DeletePatient ENDP


; GUI-friendly comparison entry point. Results stay in resFcfs and resUrgent.
; Like the console comparison, this runs two fresh shifts with the same seed.
CompareAlgorithmsData PROC USES ebx edx
    call GetMseconds
    mov cmpSeed, eax
    INVOKE RunSilent, 1, OFFSET resFcfs
    INVOKE RunSilent, 0, OFFSET resUrgent
    ret
CompareAlgorithmsData ENDP

; Delete a patient safely from the GUI.
; EAX = 1 deleted, 0 not found, 2 cannot delete an active case.
; Waiting-patient heap indexes and saved log are rebuilt after deletion.
DeletePatientByID PROC USES ebx ecx edx esi edi, wanted:DWORD
    INVOKE FindPatientByID, wanted
    cmp eax, -1
    je deleteNotFound

    mov ebx, eax                       ; EBX = patient slot
    INVOKE PatientAddr, ebx
    mov esi, eax                       ; ESI = patient address

    ; Do not remove a patient currently assigned to an ambulance or hospital.
    movzx eax, (PATIENT PTR [esi]).status
    cmp eax, PST_ASSIGNED
    je deleteActive
    cmp eax, PST_ONBOARD
    je deleteActive
    cmp eax, PST_TREAT
    je deleteActive

    cmp eax, PST_DONE
    jne deleteResponseCheck
    dec doneCount

deleteResponseCheck:
    cmp eax, PST_ONBOARD
    jb deleteShiftRecords
    mov eax, (PATIENT PTR [esi]).respTime
    sub totalResp, eax
    cmp respCount, 0
    je deleteShiftRecords
    dec respCount

deleteShiftRecords:
    ; Move every later patient record one slot toward the beginning.
    mov ecx, patCount
    sub ecx, ebx
    dec ecx
    imul ecx, SIZEOF PATIENT
    mov edi, esi
    add esi, SIZEOF PATIENT
    cmp ecx, 0
    je deleteShiftDone

deleteCopyLoop:
    mov al, [esi]
    mov [edi], al
    inc esi
    inc edi
    dec ecx
    jnz deleteCopyLoop

deleteShiftDone:
    dec patCount

    ; Correct active ambulance patient indexes after the array shifts.
    xor edi, edi
adjustAmbulances:
    cmp edi, 3
    jae rebuildWaitingHeap
    INVOKE AmbAddr, edi
    mov esi, eax
    cmp (AMBULANCE PTR [esi]).state, 0
    je nextAmbulance
    movzx edx, (AMBULANCE PTR [esi]).patSlot
    cmp edx, ebx
    jbe nextAmbulance
    mov dl, (AMBULANCE PTR [esi]).patSlot
    dec dl
    mov (AMBULANCE PTR [esi]).patSlot, dl
nextAmbulance:
    inc edi
    jmp adjustAmbulances

rebuildWaitingHeap:
    call HeapClear
    xor ebx, ebx
heapRebuildLoop:
    cmp ebx, patCount
    jae checkSavedLog
    INVOKE PatientAddr, ebx
    mov esi, eax
    cmp (PATIENT PTR [esi]).status, PST_WAIT
    jne heapNext
    INVOKE MakeKey, ebx
    INVOKE HeapInsert, eax
heapNext:
    inc ebx
    jmp heapRebuildLoop

checkSavedLog:
    cmp recordsSaved, 1
    jne deleteSuccess
    mov logPtr, OFFSET logBuf
    xor ebx, ebx
rebuildSavedLog:
    cmp ebx, patCount
    jae writeSavedLog
    INVOKE PatientAddr, ebx
    mov esi, eax
    cmp (PATIENT PTR [esi]).status, PST_DONE
    jne logNextPatient
    INVOKE AppendLog, ebx
logNextPatient:
    inc ebx
    jmp rebuildSavedLog
writeSavedLog:
    call SaveLog

deleteSuccess:
    mov eax, 1
    ret

deleteNotFound:
    xor eax, eax
    ret

deleteActive:
    mov eax, 2
    ret
DeletePatientByID ENDP

END
