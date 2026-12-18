; ============================================================
; medi.inc - master include: structures, shared data, prototypes
; (Irvine32.inc already declares .386 and .model flat,stdcall)
; ============================================================
INCLUDE Irvine32.inc
INCLUDE consts.inc

; ---------------- structures and unions ----------------
VITALS UNION                      ; same 4 bytes seen as one DWORD or 4 bytes
    raw    DWORD ?
    parts  BYTE 4 DUP(?)
VITALS ENDS

PATIENT STRUCT
    id          DWORD ?
    severity    BYTE ?            ; 1 = critical ... 5 = minor
    prio        BYTE ?            ; severity after "aging"
    status      BYTE ?
    hosp        BYTE ?
    bedNo       BYTE ?
    locIdx      DWORD ?           ; map index where the patient is
    arriveTick  DWORD ?
    respTime    DWORD ?
    treatEnd    DWORD ?
    pname       BYTE 8 DUP(0)
    vit         VITALS <>
PATIENT ENDS

AMBULANCE STRUCT
    pos      DWORD ?
    state    BYTE ?
    patSlot  BYTE ?
    hospNo   BYTE ?
    ready    BYTE ?               ; 1 = has a valid path
    target   DWORD ?
    pathLen  DWORD ?
    pathPos  DWORD ?
    trips    DWORD ?
    busyTk   DWORD ?
    path     DWORD MAX_ROUTE DUP(0)
AMBULANCE ENDS

; ---------------- data shared between modules ----------------
; (EXTERNDEF = PUBLIC in the defining module + EXTERN everywhere else)
EXTERNDEF mapData:BYTE
EXTERNDEF hospIdx:DWORD
EXTERNDEF blockList:DWORD
EXTERNDEF blockCnt:DWORD
EXTERNDEF patients:PATIENT
EXTERNDEF patCount:DWORD
EXTERNDEF doneCount:DWORD
EXTERNDEF totalResp:DWORD
EXTERNDEF respCount:DWORD
EXTERNDEF fleet:AMBULANCE
EXTERNDEF heapArr:DWORD
EXTERNDEF hpSize:DWORD
EXTERNDEF hospBeds:DWORD
EXTERNDEF distArr:SDWORD
EXTERNDEF parentArr:SDWORD
EXTERNDEF logBuf:BYTE
EXTERNDEF logPtr:DWORD
EXTERNDEF gTick:DWORD
EXTERNDEF paused:DWORD
EXTERNDEF delayMs:DWORD
EXTERNDEF statusTbl:BYTE
EXTERNDEF sevColor:BYTE
EXTERNDEF sevFg:BYTE
EXTERNDEF schedPolicy:DWORD
EXTERNDEF recordsSaved:DWORD
EXTERNDEF alertTxt:BYTE
EXTERNDEF alertCol:BYTE
EXTERNDEF sortIdx:DWORD

; ---------------- prototypes ----------------
; utils.asm
SeedLCG        PROTO
NextRand       PROTO
RandRange      PROTO, limit:DWORD
CopyBytes      PROTO, src:PTR BYTE, dst:PTR BYTE, cnt:DWORD
BytesEqual     PROTO, p1:PTR BYTE, p2:PTR BYTE, cnt:DWORD
StrLenScas     PROTO, s:PTR BYTE
SetSeed        PROTO, newSeed:DWORD
; main.asm
ResetAll       PROTO
SimTick        PROTO
; extras.asm
AddManualPatient  PROTO
CompareAlgorithms PROTO
DeletePatient     PROTO
PrintTableHeader  PROTO
; map.asm
BuildMap       PROTO
IsRoad         PROTO, idx:DWORD
CellOccupied   PROTO, idx:DWORD
BlockRandom    PROTO
UnblockAll     PROTO
DrawMap        PROTO
DrawCellBase   PROTO, idx:DWORD
PutCell        PROTO, idx:DWORD, symb:BYTE, color:DWORD
; heap.asm
HeapClear      PROTO
HeapInsert     PROTO, key:DWORD
HeapExtract    PROTO
SiftDown       PROTO, i:DWORD
; graph.asm
BFS            PROTO, startIdx:DWORD
; patient.asm
PatientAddr    PROTO, slot:DWORD
MakeKey        PROTO, slot:DWORD
CreatePatient  PROTO, loc:DWORD, sev:DWORD
AgePatients    PROTO
ReleaseDone    PROTO
ResetPatients  PROTO
; hospital.asm
FindHospital   PROTO, sev:DWORD
ReserveBed     PROTO, h:DWORD, sev:DWORD
ReleaseBed     PROTO, h:DWORD, bed:DWORD
CountFree      PROTO, h:DWORD, bitsMask:DWORD
; ambulance.asm
AmbAddr        PROTO, n:DWORD
PlanPath       PROTO, ambNo:DWORD, targetIdx:DWORD
StepAmbulances PROTO
Dispatch       PROTO
MarkReplan     PROTO
ResetFleet     PROTO
; fileio.asm
LogStr         PROTO, s:PTR BYTE
LogNum         PROTO, n:DWORD
AppendLog      PROTO, slot:DWORD
SaveLog        PROTO
ShowSavedLog   PROTO
; stats.asm
PrintFixed2    PROTO, v:DWORD
ShowStats      PROTO
PrintPatient   PROTO, slot:DWORD
SortKey        PROTO, slot:DWORD
SortPatientIndexes PROTO
ShowSorted     PROTO
FindPatientByID PROTO, wanted:DWORD
DeletePatientByID PROTO, wanted:DWORD
CompareAlgorithmsData PROTO
SearchByID     PROTO
; ui.asm
Spaces         PROTO, n:SDWORD
WriteStrPad    PROTO, s:PTR BYTE, w:SDWORD
WriteNumPad    PROTO, v:DWORD, w:SDWORD
DrawBar        PROTO, filled:DWORD, total:DWORD, colOn:DWORD, colOff:DWORD
GoXY           PROTO, px:DWORD, py:DWORD
DrawBox        PROTO, px:DWORD, py:DWORD, pw:DWORD, ph:DWORD, ttl:PTR BYTE, color:DWORD
DrawBanner     PROTO, py:DWORD
SplashScreen   PROTO
MenuScreen     PROTO
DrawLoginScreen PROTO, attempt:DWORD
ReadPassword   PROTO, buf:PTR BYTE, maxLen:DWORD
LoginMessage   PROTO, kind:DWORD
LoginWelcome   PROTO, who:PTR BYTE
DrawFrame      PROTO
DrawAll        PROTO
ClearAlerts    PROTO
BeginAlert     PROTO
EndAlert       PROTO, color:DWORD
AlertNew       PROTO, pid:DWORD, sev:DWORD
AlertDispatch  PROTO, ambNo:DWORD, pid:DWORD, sev:DWORD, hn:DWORD
AlertArrive    PROTO, pid:DWORD, hn:DWORD
AlertDone      PROTO, pid:DWORD
AlertRoad      PROTO, mode:DWORD
