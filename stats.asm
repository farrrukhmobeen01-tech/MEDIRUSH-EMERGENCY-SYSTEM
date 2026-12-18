; MediRush statistics module: report, patient sorting, and ID search.
; ============================================================
; Module : stats.asm  (integer statistics, bubble sort, binary search,
;          patient record listing)
; ============================================================
INCLUDE medi.inc

PUBLIC PrintFixed2, ShowStats, PrintPatient, SortKey, SortPatientIndexes
PUBLIC ShowSorted, FindPatientByID, SearchByID, statusTbl

.data
sortIdx     DWORD MAX_PAT DUP(0)

; 2-D array of strings: 6 statuses x 10 bytes (row base = status*10)
statusTbl BYTE "Free",0,0,0,0,0,0
          BYTE "Waiting",0,0,0
          BYTE "Assigned",0,0
          BYTE "Onboard",0,0,0
          BYTE "Treating",0,0
          BYTE "Done",0,0,0,0,0,0

sStatTitle BYTE "SHIFT REPORT",0
sStat1    BYTE "Emergencies received    : ",0
sStat2    BYTE "Patients treated        : ",0
sStat3    BYTE "Avg response (ticks)    : ",0
sStat4    BYTE "Ambulance utilisation   : ",0
sStat5    BYTE "Trips per ambulance     : ",0
sAmbWord  BYTE "  A",0
sColon    BYTE "=",0
sTblHdr   BYTE "  ID    NAME      SEV   STATUS      RESPONSE  VITALS",0Dh,0Ah
          BYTE "  ------------------------------------------------",0Dh,0Ah,0
sIndent   BYTE "  ",0
sNoRec    BYTE "No patient records yet. Run a simulation first.",0Dh,0Ah,0
sAskId    BYTE "Enter patient ID to search: ",0
sNotFound BYTE "No patient with that ID.",0Dh,0Ah,0
sSortHdr  BYTE "  PATIENT RECORDS - sorted by severity (1 = most critical)",0Dh,0Ah,0Dh,0Ah,0
sSrchHdr  BYTE "  PATIENT SEARCH (binary search by ID)",0Dh,0Ah,0Dh,0Ah,0

.code

; Print an integer that represents hundredths (for example 1234 -> 12.34).
; Uses ordinary integer division; no FPU instructions are needed.
PrintFixed2 PROC USES eax ebx edx, v:DWORD
    LOCAL fraction:DWORD
    mov eax, v
    xor edx, edx
    mov ebx, 100
    div ebx                            ; EAX = whole part, EDX = decimal part
    mov fraction, edx
    call WriteDec
    mov al, '.'
    call WriteChar
    mov eax, fraction
    cmp eax, 10
    jae printFraction
    mov al, '0'                        ; print a leading zero for values 0-9
    call WriteChar
    mov eax, fraction
printFraction:
    call WriteDec
    ret
PrintFixed2 ENDP

; ---- Shift report screen (uses the FPU) ----
ShowStats PROC USES eax ebx ecx edx
    LOCAL scaled:DWORD, sumBusy:DWORD, denom:DWORD, pct:DWORD
    call Clrscr
    INVOKE DrawBox, 14, 2, 52, 18, OFFSET sStatTitle, cyan + (black * 16)

    mov eax, lightGray + (black * 16)                      ; emergencies
    call SetTextColor
    mov dl, 17
    mov dh, 5
    call Gotoxy
    mov edx, OFFSET sStat1
    call WriteString
    mov eax, white + (black * 16)
    call SetTextColor
    mov eax, patCount
    call WriteDec

    mov eax, lightGray + (black * 16)                      ; treated + progress bar
    call SetTextColor
    mov dl, 17
    mov dh, 7
    call Gotoxy
    mov edx, OFFSET sStat2
    call WriteString
    mov eax, white + (black * 16)
    call SetTextColor
    INVOKE WriteNumPad, doneCount, 4
    mov eax, doneCount
    imul eax, 10
    xor edx, edx
    mov ecx, MAX_PAT
    div ecx
    INVOKE DrawBar, eax, 10, lightGreen + (black * 16), gray + (black * 16)

    mov eax, lightGray + (black * 16)                      ; average response = total / count
    call SetTextColor
    mov dl, 17
    mov dh, 9
    call Gotoxy
    mov edx, OFFSET sStat3
    call WriteString
    mov eax, yellow + (black * 16)
    call SetTextColor
    cmp respCount, 0
    je noResp
    mov eax, totalResp
    imul eax, 100                     ; keep two decimal places
    mov ebx, respCount
    mov edx, ebx
    shr edx, 1                        ; add half the divisor to round
    add eax, edx
    xor edx, edx
    div ebx
    mov scaled, eax
    INVOKE PrintFixed2, scaled
    jmp respDone
noResp:
    xor eax, eax
    call WriteDec
respDone:

    xor ebx, ebx                                   ; total busy ticks of the fleet
    xor ecx, ecx
sumLoop:
    INVOKE AmbAddr, ebx
    add ecx, (AMBULANCE PTR [eax]).busyTk
    inc ebx
    cmp ebx, MAX_AMB
    jb sumLoop
    mov sumBusy, ecx

    mov eax, lightGray + (black * 16)                      ; utilisation = busy / (fleet * ticks)
    call SetTextColor
    mov dl, 17
    mov dh, 11
    call Gotoxy
    mov edx, OFFSET sStat4
    call WriteString
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov pct, 0
    cmp gTick, 0
    je noUtil
    mov eax, gTick
    imul eax, MAX_AMB
    mov denom, eax
    mov eax, sumBusy
    imul eax, 10000                   ; utilisation as hundredths of a percent
    mov ebx, denom
    mov edx, ebx
    shr edx, 1                        ; round to nearest hundredth
    add eax, edx
    xor edx, edx
    div ebx
    mov scaled, eax
    INVOKE PrintFixed2, scaled
    mov eax, scaled
    xor edx, edx
    mov ecx, 500                                   ; one block per 5 %
    div ecx
    mov pct, eax
    jmp utilDone
noUtil:
    xor eax, eax
    call WriteDec
utilDone:
    mov al, '%'
    call WriteChar
    mov dl, 43
    mov dh, 12
    call Gotoxy
    INVOKE DrawBar, pct, 20, lightCyan + (black * 16), gray + (black * 16)

    mov eax, lightGray + (black * 16)                      ; trips
    call SetTextColor
    mov dl, 17
    mov dh, 14
    call Gotoxy
    mov edx, OFFSET sStat5
    call WriteString
    mov eax, white + (black * 16)
    call SetTextColor
    xor ebx, ebx
tripLoop:
    mov edx, OFFSET sAmbWord
    call WriteString
    lea eax, [ebx + 1]
    call WriteDec
    mov edx, OFFSET sColon
    call WriteString
    INVOKE AmbAddr, ebx
    mov eax, (AMBULANCE PTR [eax]).trips
    call WriteDec
    inc ebx
    cmp ebx, MAX_AMB
    jb tripLoop

    mov eax, gray + (black * 16)
    call SetTextColor
    mov dl, 17
    mov dh, 17
    call Gotoxy
    call WaitMsg
    ret
ShowStats ENDP

; ---- Print one patient row, coloured by severity ----
PrintPatient PROC USES eax edx esi, slot:DWORD
    INVOKE PatientAddr, slot
    mov esi, eax
    ASSUME esi:PTR PATIENT
    movzx eax, [esi].severity
    movzx eax, sevFg[eax]
    call SetTextColor
    mov edx, OFFSET sIndent
    call WriteString
    INVOKE WriteNumPad, [esi].id, 6
    lea eax, [esi].pname
    INVOKE WriteStrPad, eax, 10
    movzx eax, [esi].severity
    INVOKE WriteNumPad, eax, 6
    movzx eax, [esi].status
    imul eax, 10
    add eax, OFFSET statusTbl
    INVOKE WriteStrPad, eax, 12
    INVOKE WriteNumPad, [esi].respTime, 10
    movzx eax, [esi].vit.parts[0]      ; union viewed as bytes
    and eax, 0Fh
    call WriteDec
    call Crlf
    mov eax, lightGray + (black * 16)
    call SetTextColor
    ASSUME esi:NOTHING
    ret
PrintPatient ENDP

; Sort key = severity * 256 + slot  (ties keep arrival order)
SortKey PROC USES esi, slot:DWORD
    INVOKE PatientAddr, slot
    mov esi, eax
    movzx eax, (PATIENT PTR [esi]).severity
    shl eax, 8
    or eax, slot
    ret
SortKey ENDP

; Sort sortIdx by severity, from most critical (1) to least critical (5).
; Bubble sort is used because there are at most 40 patient records.
; SortKey combines severity and arrival slot, so equal severities keep order.
SortPatientIndexes PROC USES eax ebx ecx edx esi
    LOCAL leftKey:DWORD
    cmp patCount, 1
    jbe sortDone                       ; zero or one record is already sorted
    mov ebx, 0                         ; EBX = completed passes
outerPass:
    mov ecx, patCount
    dec ecx
    sub ecx, ebx                       ; comparisons remaining this pass
    jbe sortDone
    mov esi, 0                         ; ESI = left item index
innerPass:
    INVOKE SortKey, sortIdx[esi*4]
    mov leftKey, eax
    mov edx, esi
    inc edx
    INVOKE SortKey, sortIdx[edx*4]
    cmp leftKey, eax
    jbe keepOrder                      ; already in correct order

    ; Swap the two adjacent patient indexes.
    mov eax, sortIdx[esi*4]
    mov edx, sortIdx[esi*4 + 4]
    mov sortIdx[esi*4], edx
    mov sortIdx[esi*4 + 4], eax
keepOrder:
    inc esi
    loop innerPass
    inc ebx
    jmp outerPass
sortDone:
    ret
SortPatientIndexes ENDP

PrintTableHeader PROC
    mov eax, lightCyan + (black * 16)
    call SetTextColor
    mov edx, OFFSET sTblHdr
    call WriteString
    ret
PrintTableHeader ENDP

; Menu option: list all patients sorted by severity
ShowSorted PROC USES eax ebx ecx edx
    call Clrscr
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov edx, OFFSET sSortHdr
    call WriteString
    mov ecx, patCount
    jecxz noRecords
    xor ebx, ebx
fillIdx:
    mov sortIdx[ebx*4], ebx
    inc ebx
    loop fillIdx
    mov eax, patCount
    dec eax
    call SortPatientIndexes
    call PrintTableHeader
    xor ebx, ebx
    xor ecx, ecx                       ; rows on this page
printLoop:
    cmp ecx, 17
    jb sameScreen
    call WaitMsg                       ; next page
    call Clrscr
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov edx, OFFSET sSortHdr
    call WriteString
    call PrintTableHeader
    xor ecx, ecx
sameScreen:
    INVOKE PrintPatient, sortIdx[ebx*4]
    inc ecx
    inc ebx
    cmp ebx, patCount
    jb printLoop
    jmp showEnd
noRecords:
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sNoRec
    call WriteString
showEnd:
    mov eax, lightGray + (black * 16)
    call SetTextColor
    call Crlf
    call WaitMsg
    ret
ShowSorted ENDP

; Binary search over patients[] (IDs ascend with the array index).
; EAX = slot, or -1
FindPatientByID PROC USES ebx ecx edx esi, wanted:DWORD
    xor ebx, ebx                       ; low
    mov ecx, patCount
    dec ecx                            ; high
bsLoop:
    cmp ebx, ecx
    jg notFound
    lea edx, [ebx + ecx]
    shr edx, 1                         ; mid
    INVOKE PatientAddr, edx
    mov esi, eax
    mov eax, (PATIENT PTR [esi]).id
    cmp eax, wanted
    je found
    jb goRight
    lea ecx, [edx - 1]
    jmp bsLoop
goRight:
    lea ebx, [edx + 1]
    jmp bsLoop
found:
    mov eax, edx
    ret
notFound:
    mov eax, -1
    ret
FindPatientByID ENDP

; Menu option: search a patient by ID
SearchByID PROC USES eax edx
    call Clrscr
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov edx, OFFSET sSrchHdr
    call WriteString
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sAskId
    call WriteString
    mov eax, white + (black * 16)
    call SetTextColor
    call ReadDec
    INVOKE FindPatientByID, eax
    cmp eax, -1
    je nobody
    push eax
    mov eax, lightCyan + (black * 16)
    call SetTextColor
    call Crlf
    mov edx, OFFSET sTblHdr
    call WriteString
    pop eax
    INVOKE PrintPatient, eax
    jmp searchEnd
nobody:
    mov eax, lightRed + (black * 16)
    call SetTextColor
    call Crlf
    mov edx, OFFSET sNotFound
    call WriteString
searchEnd:
    mov eax, lightGray + (black * 16)
    call SetTextColor
    call Crlf
    call WaitMsg
    ret
SearchByID ENDP

END
