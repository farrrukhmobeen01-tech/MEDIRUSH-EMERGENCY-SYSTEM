; MediRush patient module: create records, age waiting patients, and finish treatment.
; ============================================================
; Module : patient.asm  (patient records, aging, bed release)
; ============================================================
INCLUDE medi.inc

PUBLIC PatientAddr, MakeKey, CreatePatient, AgePatients, ReleaseDone, ResetPatients
PUBLIC patients, patCount, doneCount, totalResp, respCount, schedPolicy

.data
schedPolicy DWORD 0                    ; 0 = urgent first, 1 = first come first served
patients  PATIENT MAX_PAT DUP(<>)
patCount  DWORD 0
doneCount DWORD 0
totalResp DWORD 0                      ; sum of response times (ticks)
respCount DWORD 0

; 2-D array of strings: 8 names x 8 bytes (row base = row*8)
nameTable BYTE "Ahmed",0,0,0
          BYTE "Ali",0,0,0,0,0
          BYTE "Bilal",0,0,0
          BYTE "Hina",0,0,0,0
          BYTE "Sara",0,0,0,0
          BYTE "Zainab",0,0
          BYTE "Usman",0,0,0
          BYTE "Fatima",0,0

.code

; EAX = address of patients[slot]
PatientAddr PROC, slot:DWORD
    mov eax, slot
    imul eax, SIZEOF PATIENT
    add eax, OFFSET patients
    ret
PatientAddr ENDP

; EAX = heap key for the patient in slot
MakeKey PROC USES esi, slot:DWORD
    INVOKE PatientAddr, slot
    mov esi, eax
    ASSUME esi:PTR PATIENT
    movzx eax, [esi].prio
    shl eax, 16
    or eax, slot                       ; slots are given in arrival order
    cmp schedPolicy, 1
    jne keyReady
    mov eax, slot                      ; FCFS: everyone has the same priority
    or eax, 10000h
keyReady:
    ASSUME esi:NOTHING
    ret
MakeKey ENDP

; Create a patient at map cell loc with severity sev and queue it.
; EAX = slot number, or -1 if the shift quota is used up
CreatePatient PROC USES ebx ecx edx esi edi, loc:DWORD, sev:DWORD
    LOCAL newId:DWORD
    mov ebx, patCount
    cmp ebx, MAX_PAT
    jae none
    ; Patient IDs always increase, even after an older record is deleted.
    mov newId, 1
    xor ecx, ecx
findLargestID:
    cmp ecx, patCount
    jae largestIDFound
    INVOKE PatientAddr, ecx
    mov esi, eax
    mov eax, (PATIENT PTR [esi]).id
    cmp eax, newId
    jb nextID
    inc eax
    mov newId, eax
nextID:
    inc ecx
    jmp findLargestID
largestIDFound:
    INVOKE PatientAddr, ebx
    mov esi, eax
    ASSUME esi:PTR PATIENT
    mov eax, newId
    mov [esi].id, eax
    mov eax, sev
    mov [esi].severity, al
    mov [esi].prio, al
    mov [esi].status, PST_WAIT
    mov [esi].hosp, 0
    mov [esi].bedNo, 0
    mov eax, loc
    mov [esi].locIdx, eax
    mov eax, gTick
    mov [esi].arriveTick, eax
    mov [esi].respTime, 0
    mov [esi].treatEnd, 0
    INVOKE RandRange, 8                ; pick a name row
    shl eax, 3
    add eax, OFFSET nameTable
    lea edi, [esi].pname
    INVOKE CopyBytes, eax, edi, NAME_COLS
    call NextRand
    mov [esi].vit.raw, eax             ; random "vitals" word (union)
    ASSUME esi:NOTHING
    INVOKE MakeKey, ebx
    INVOKE HeapInsert, eax
    lea eax, [ebx + 1]
    INVOKE AlertNew, eax, sev          ; show it in the alert log
    mov eax, ebx
    inc patCount
    ret
none:
    mov eax, -1
    ret
CreatePatient ENDP

; Waiting patients get more urgent: prio = severity - waited/AGE_LEVEL (min 1).
; The heap is rebuilt from scratch with the new keys.
AgePatients PROC USES eax ebx ecx edx esi
    call HeapClear
    xor ebx, ebx
ageLoop:
    cmp ebx, patCount
    jae ageDone
    INVOKE PatientAddr, ebx
    mov esi, eax
    ASSUME esi:PTR PATIENT
    cmp [esi].status, PST_WAIT
    jne ageNext
    mov eax, gTick
    sub eax, [esi].arriveTick
    xor edx, edx
    mov ecx, AGE_LEVEL
    div ecx                            ; EAX = priority levels earned
    movzx ecx, [esi].severity
    sub ecx, eax
    cmp ecx, 1
    jge priorityOk
    mov ecx, 1                         ; priority must never go below 1
priorityOk:
    mov [esi].prio, cl
    INVOKE MakeKey, ebx
    INVOKE HeapInsert, eax
ageNext:
    inc ebx
    jmp ageLoop
ageDone:
    ASSUME esi:NOTHING
    ret
AgePatients ENDP

; Finish treatment: free the bed and write the record to the log
ReleaseDone PROC USES eax ebx edx esi
    xor ebx, ebx
relLoop:
    cmp ebx, patCount
    jae relDone
    INVOKE PatientAddr, ebx
    mov esi, eax
    ASSUME esi:PTR PATIENT
    cmp [esi].status, PST_TREAT
    jne relNext
    mov eax, gTick
    cmp eax, [esi].treatEnd
    jb relNext
    mov [esi].status, PST_DONE
    movzx eax, [esi].hosp
    movzx edx, [esi].bedNo
    INVOKE ReleaseBed, eax, edx
    inc doneCount
    INVOKE AppendLog, ebx
    INVOKE AlertDone, [esi].id
relNext:
    inc ebx
    jmp relLoop
relDone:
    ASSUME esi:NOTHING
    ret
ReleaseDone ENDP

; Clear all patient data one byte at a time.
ResetPatients PROC USES eax ecx edi
    mov edi, OFFSET patients
    mov ecx, MAX_PAT * SIZEOF PATIENT
    mov al, 0
clearPatients:
    mov BYTE PTR [edi], al
    inc edi
    loop clearPatients
    mov patCount, 0
    mov doneCount, 0
    mov totalResp, 0
    mov respCount, 0
    ret
ResetPatients ENDP

END
