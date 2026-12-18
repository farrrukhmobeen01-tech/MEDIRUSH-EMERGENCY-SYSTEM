; MediRush map module: build the road grid, block roads, and draw map cells.
; ============================================================
; Module : map.asm  (city grid, road blockages, map drawing)
; Map cell index = row*64 + col  (64 = 1 SHL 6, so SHL is used)
; '#' = building, '.' = road, 'X' = blocked road
; ============================================================
INCLUDE medi.inc

PUBLIC BuildMap, IsRoad, CellOccupied, BlockRandom, UnblockAll, DrawMap, DrawCellBase, PutCell

.data
mapData   BYTE MAP_SIZE DUP('#')
hospIdx   DWORD 81, 577, 1121          ; (row1,col17) (row9,col1) (row17,col33)
blockList DWORD 20 DUP(0)
blockCnt  DWORD 0
; Islamabad sectors: 4 rows x 5 columns of blocks, 4 bytes per name
sectorTbl BYTE "F-11", "F-10", "F-9",0, "F-8",0, "F-7",0
          BYTE "G-11", "G-10", "G-9",0, "G-8",0, "G-7",0
          BYTE "H-11", "H-10", "H-9",0, "H-8",0, "H-7",0
          BYTE "I-11", "I-10", "I-9",0, "I-8",0, "I-7",0

.code

; Roads run on every row with (row AND 3)=1 and every col with (col AND 7)=1
BuildMap PROC USES eax ebx ecx esi edi
    mov edi, OFFSET mapData
    mov ecx, MAP_SIZE
    mov al, '#'
clearMap:
    mov BYTE PTR [edi], al
    inc edi
    loop clearMap
    xor ebx, ebx                      ; row
rowLoop:
    xor esi, esi                      ; col
colLoop:
    mov eax, ebx
    and eax, 3
    cmp eax, 1
    je isRoadCell
    mov eax, esi
    and eax, 7
    cmp eax, 1
    jne notRoad
isRoadCell:
    mov eax, ebx
    shl eax, 6
    add eax, esi
    mov mapData[eax], '.'
notRoad:
    inc esi
    cmp esi, MAP_COLS
    jb colLoop
    mov eax, ebx                      ; zero terminator after column 39
    shl eax, 6
    mov mapData[eax + MAP_COLS], 0
    inc ebx
    cmp ebx, MAP_ROWS
    jb rowLoop
    mov blockCnt, 0
    ret
BuildMap ENDP

; EAX = 1 if the cell is a free road
IsRoad PROC, idx:DWORD
    mov eax, idx
    cmp eax, MAP_SIZE
    jae notOk
    cmp mapData[eax], '.'
    jne notOk
    mov eax, 1
    ret
notOk:
    xor eax, eax
    ret
IsRoad ENDP

; EAX = 1 if an ambulance stands on the cell or an active patient needs it
CellOccupied PROC USES ebx ecx esi, idx:DWORD
    mov ecx, idx
    xor ebx, ebx
ambLoop:
    INVOKE AmbAddr, ebx
    cmp ecx, (AMBULANCE PTR [eax]).pos
    je occupied
    inc ebx
    cmp ebx, MAX_AMB
    jb ambLoop
    xor ebx, ebx
patLoop:
    cmp ebx, patCount
    jae free
    INVOKE PatientAddr, ebx
    mov esi, eax
    cmp ecx, (PATIENT PTR [esi]).locIdx
    jne nextPat
    cmp (PATIENT PTR [esi]).status, PST_WAIT
    je occupied
    cmp (PATIENT PTR [esi]).status, PST_ASSIGNED
    je occupied
nextPat:
    inc ebx
    jmp patLoop
occupied:
    mov eax, 1
    ret
free:
    xor eax, eax
    ret
CellOccupied ENDP

; Block one random road cell (not a hospital, nothing on it). EAX=1 on success
BlockRandom PROC USES ebx ecx edx
    cmp blockCnt, 20
    jae failed
    mov ecx, 400
tryAgain:
    INVOKE RandRange, MAP_SIZE
    mov edx, eax
    cmp mapData[edx], '.'
    jne retry
    cmp edx, hospIdx
    je retry
    cmp edx, hospIdx + 4
    je retry
    cmp edx, hospIdx + 8
    je retry
    INVOKE CellOccupied, edx
    test eax, eax
    jnz retry
    mov mapData[edx], 'X'
    mov ebx, blockCnt
    mov blockList[ebx*4], edx
    inc blockCnt
    mov eax, 1
    ret
retry:
    loop tryAgain
failed:
    xor eax, eax
    ret
BlockRandom ENDP

; Re-open every blocked road
UnblockAll PROC USES eax ebx ecx
    mov ecx, blockCnt
    jecxz nothing
    xor ebx, ebx
openLoop:
    mov eax, blockList[ebx*4]
    mov mapData[eax], '.'
    inc ebx
    loop openLoop
nothing:
    mov blockCnt, 0
    ret
UnblockAll ENDP

; Draw the whole static map once: buildings in blue, roads as grey dots.
; The colour only changes when the cell type changes (fast).
DrawMap PROC USES eax ebx ecx edx esi
    xor ebx, ebx                      ; row
mapRow:
    mov dl, MAP_LEFT
    mov dh, bl
    add dh, MAP_TOP
    call Gotoxy
    xor esi, esi                      ; column
    mov ecx, -1                       ; last colour class
mapCol:
    mov eax, ebx
    shl eax, 6
    add eax, esi
    cmp mapData[eax], '#'
    jne roadCell
    cmp ecx, 1
    je sameWall
    mov ecx, 1
    mov eax, blue + (black * 16)
    call SetTextColor
sameWall:
    mov al, B_WALL
    jmp putIt
roadCell:
    cmp ecx, 0
    je sameRoad
    mov ecx, 0
    mov eax, gray + (black * 16)
    call SetTextColor
sameRoad:
    mov al, B_ROAD
putIt:
    call WriteChar
    inc esi
    cmp esi, MAP_COLS
    jb mapCol
    inc ebx
    cmp ebx, MAP_ROWS
    jb mapRow
    mov esi, 3 * MAP_STRIDE            ; write the sector names on rows 3,7,11,15
nameLoop:
    INVOKE DrawCellBase, esi
    inc esi
    mov eax, esi
    and eax, MAP_STRIDE - 1
    cmp eax, MAP_COLS
    jb nameLoop
    add esi, 4 * MAP_STRIDE - MAP_COLS ; same start, four rows down
    cmp esi, 16 * MAP_STRIDE
    jb nameLoop
    ret
DrawMap ENDP

; Redraw one map cell in its normal (non-overlay) look
DrawCellBase PROC USES eax ebx ecx, idx:DWORD
    mov eax, idx
    cmp mapData[eax], '#'
    jne baseRoad
    ; a sector name sits on the middle row of each block (rows 3,7,11,15)
    mov ebx, eax
    shr ebx, 6                         ; EBX = row
    mov ecx, ebx
    and ecx, 3
    cmp ecx, 3
    jne baseWall
    cmp ebx, 15
    ja baseWall
    and eax, 63                        ; EAX = column
    sub eax, 3                         ; names start at columns 3,11,19,27,35
    js baseWall
    mov ecx, eax
    and ecx, 7                         ; ECX = letter inside the name
    cmp ecx, 4
    jae baseWall
    shr eax, 3                         ; EAX = block column 0..4
    shr ebx, 2                         ; EBX = block row 0..3
    imul ebx, 5
    add ebx, eax
    mov al, sectorTbl[ebx*4 + ecx]     ; 2-D table: name, then letter
    test al, al
    jz baseWall
    INVOKE PutCell, idx, al, lightCyan + (black * 16)
    ret
baseWall:
    INVOKE PutCell, idx, B_WALL, blue + (black * 16)
    ret
baseRoad:
    INVOKE PutCell, idx, B_ROAD, gray + (black * 16)
    ret
DrawCellBase ENDP

; Draw one coloured character on the map cell idx
PutCell PROC USES eax edx, idx:DWORD, symb:BYTE, color:DWORD
    mov eax, color
    call SetTextColor
    mov eax, idx
    mov edx, eax
    and edx, 63                       ; column -> DL
    add dl, MAP_LEFT                  ; map sits inside a border
    shr eax, 6                        ; row
    add al, MAP_TOP
    mov dh, al
    call Gotoxy
    mov al, symb
    call WriteChar
    ret
PutCell ENDP

END
