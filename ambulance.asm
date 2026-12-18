; MediRush module: ambulance movement, route planning, and dispatch.
; Key idea: BFS finds a shortest path; each tick moves an ambulance one cell.
; ============================================================
; Module : ambulance.asm  (fleet, route planning, dispatcher)
; ============================================================
INCLUDE medi.inc

PUBLIC AmbAddr, PlanPath, StepAmbulances, Dispatch, MarkReplan, ResetFleet, fleet

.data
fleet     AMBULANCE MAX_AMB DUP(<>)
deferKeys DWORD HEAP_MAX DUP(0)     ; patients who cannot be served this tick
deferCnt  DWORD 0

.code

; EAX = address of fleet[n]
AmbAddr PROC, n:DWORD
    mov eax, n
    imul eax, SIZEOF AMBULANCE
    add eax, OFFSET fleet
    ret
AmbAddr ENDP

; Plan a shortest road path from the ambulance's position to targetIdx.
; BFS runs from the target, so following parentArr from the ambulance walks
; to the target. EAX = 1 if a path exists (ready=1), 0 if roads are blocked.
PlanPath PROC USES ebx ecx edx esi edi, ambNo:DWORD, targetIdx:DWORD
    INVOKE BFS, targetIdx
    INVOKE AmbAddr, ambNo
    mov esi, eax
    ASSUME esi:PTR AMBULANCE
    mov edx, targetIdx
    mov [esi].target, edx
    mov ecx, [esi].pos
    mov eax, distArr[ecx*4]
    cmp eax, 0
    jl unreachable
    mov [esi].pathLen, eax
    mov [esi].pathPos, 0
    lea edi, [esi].path
    xor ebx, ebx
walk:
    mov [edi + ebx*4], ecx             ; path[i] = current cell
    cmp ecx, targetIdx
    je found
    mov ecx, parentArr[ecx*4]
    inc ebx
    jmp walk
found:
    mov [esi].ready, 1
    mov eax, 1
    ret
unreachable:
    mov [esi].ready, 0
    xor eax, eax
    ret
    ASSUME esi:NOTHING
PlanPath ENDP

; One simulation tick for every ambulance
StepAmbulances PROC USES eax ebx ecx edx esi edi
    xor ebx, ebx
ambLoop:
    INVOKE AmbAddr, ebx
    mov esi, eax
    ASSUME esi:PTR AMBULANCE
    cmp [esi].state, AMB_IDLE
    je ambNext
    inc [esi].busyTk
    cmp [esi].ready, 0
    jne moving
    mov eax, [esi].target              ; blocked earlier: try again
    INVOKE PlanPath, ebx, eax
    jmp ambNext
moving:
    mov ecx, [esi].pathPos
    cmp ecx, [esi].pathLen
    jae arrived
    inc ecx                            ; drive one cell
    mov [esi].pathPos, ecx
    lea edi, [esi].path
    mov eax, [edi + ecx*4]
    mov [esi].pos, eax
    jmp ambNext
arrived:
    movzx eax, [esi].patSlot
    INVOKE PatientAddr, eax
    mov edi, eax
    ASSUME edi:PTR PATIENT
    cmp [esi].state, AMB_TO_SCENE
    jne atHospital
    ; ---- reached the patient: record response time, head to hospital ----
    mov eax, gTick
    sub eax, [edi].arriveTick
    mov [edi].respTime, eax
    add totalResp, eax
    inc respCount
    mov [edi].status, PST_ONBOARD
    mov [esi].state, AMB_TO_HOSP
    movzx eax, [esi].hospNo
    mov eax, hospIdx[eax*4]
    INVOKE PlanPath, ebx, eax
    jmp ambNext
atHospital:
    ; ---- reached the hospital: patient starts treatment ----
    mov [edi].status, PST_TREAT
    mov eax, gTick
    add eax, TREAT_TIME
    mov [edi].treatEnd, eax
    mov [esi].state, AMB_IDLE
    inc [esi].trips
    movzx eax, [esi].hospNo
    INVOKE AlertArrive, [edi].id, eax
ambNext:
    inc ebx
    cmp ebx, MAX_AMB
    jb ambLoop
    ASSUME esi:NOTHING
    ASSUME edi:NOTHING
    ret
StepAmbulances ENDP

; Assign waiting patients (most urgent first) to the nearest idle ambulance
; and the nearest hospital with a suitable free bed. A patient who cannot be
; served now is set aside, so the patients behind are still checked.
Dispatch PROC USES eax ebx ecx edx esi edi
    LOCAL slot:DWORD, hno:DWORD, bestAmb:SDWORD, bestDist:SDWORD, curKey:DWORD
    mov deferCnt, 0
nextPatient:
    cmp hpSize, 0
    je restore
    call HeapExtract                   ; take the most urgent patient
    mov curKey, eax
    and eax, 0FFh                      ; slot number is the low byte of the key
    mov slot, eax
    INVOKE PatientAddr, slot
    mov esi, eax
    ASSUME esi:PTR PATIENT
    INVOKE BFS, [esi].locIdx           ; distances from the patient
    movzx eax, [esi].severity
    INVOKE FindHospital, eax
    cmp eax, -1
    je deferIt                         ; no suitable reachable bed
    mov hno, eax
    mov bestAmb, -1
    mov bestDist, 7FFFFFFFh
    xor ebx, ebx
scanAmb:
    INVOKE AmbAddr, ebx
    mov edi, eax
    cmp (AMBULANCE PTR [edi]).state, AMB_IDLE
    jne scanNext
    mov ecx, (AMBULANCE PTR [edi]).pos
    mov eax, distArr[ecx*4]
    cmp eax, 0
    jl scanNext
    cmp eax, bestDist
    jge scanNext
    mov bestDist, eax
    mov bestAmb, ebx
scanNext:
    inc ebx
    cmp ebx, MAX_AMB
    jb scanAmb
    cmp bestAmb, -1
    je deferIt                         ; no free ambulance can reach
    ; ---- commit the assignment ----
    movzx eax, [esi].severity
    INVOKE ReserveBed, hno, eax
    mov [esi].bedNo, al
    mov eax, hno
    mov [esi].hosp, al
    mov [esi].status, PST_ASSIGNED
    INVOKE AmbAddr, bestAmb
    mov edi, eax
    mov eax, slot
    mov (AMBULANCE PTR [edi]).patSlot, al
    mov eax, hno
    mov (AMBULANCE PTR [edi]).hospNo, al
    mov (AMBULANCE PTR [edi]).state, AMB_TO_SCENE
    mov eax, [esi].locIdx
    INVOKE PlanPath, bestAmb, eax
    movzx eax, [esi].severity
    INVOKE AlertDispatch, bestAmb, [esi].id, eax, hno
    jmp nextPatient
deferIt:                               ; remember the key, check the next one
    mov ebx, deferCnt
    mov eax, curKey
    mov deferKeys[ebx*4], eax
    inc deferCnt
    jmp nextPatient
restore:                               ; put the set-aside patients back
    xor ebx, ebx
restoreLoop:
    cmp ebx, deferCnt
    jae finished
    INVOKE HeapInsert, deferKeys[ebx*4]
    inc ebx
    jmp restoreLoop
finished:
    ASSUME esi:NOTHING
    ret
Dispatch ENDP

; A road changed: every moving ambulance re-plans on its next tick
MarkReplan PROC USES eax ebx
    xor ebx, ebx
mrLoop:
    INVOKE AmbAddr, ebx
    cmp (AMBULANCE PTR [eax]).state, AMB_IDLE
    je mrNext
    mov (AMBULANCE PTR [eax]).ready, 0
mrNext:
    inc ebx
    cmp ebx, MAX_AMB
    jb mrLoop
    ret
MarkReplan ENDP

; Zero the fleet and park each ambulance at its own hospital
ResetFleet PROC USES eax ebx ecx edi
    mov edi, OFFSET fleet
    mov ecx, MAX_AMB * SIZEOF AMBULANCE
    mov al, 0
clearFleet:
    mov BYTE PTR [edi], al
    inc edi
    loop clearFleet
    xor ebx, ebx
rfLoop:
    INVOKE AmbAddr, ebx
    mov ecx, hospIdx[ebx*4]
    mov (AMBULANCE PTR [eax]).pos, ecx
    mov (AMBULANCE PTR [eax]).ready, 1
    inc ebx
    cmp ebx, MAX_AMB
    jb rfLoop
    ret
ResetFleet ENDP

END
