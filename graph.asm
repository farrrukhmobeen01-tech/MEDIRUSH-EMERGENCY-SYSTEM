; MediRush graph module: Breadth-First Search (BFS) for shortest road paths.
; ============================================================
; Module : graph.asm  (BFS with an explicit queue)
; BFS(start) fills distArr[] (steps from start, -1 = unreachable)
; and parentArr[] (previous cell on the way back to start).
; Because the search starts at the TARGET, following parentArr from
; any cell walks straight to the target along a shortest road.
; ============================================================
INCLUDE medi.inc

PUBLIC BFS, distArr, parentArr

.data
distArr   SDWORD MAP_SIZE DUP(-1)
parentArr SDWORD MAP_SIZE DUP(-1)
queueArr  DWORD  MAP_SIZE DUP(0)
dirOffs   SDWORD -64, 64, -1, 1        ; up, down, left, right

.code

BFS PROC USES eax ebx ecx edx esi edi, startIdx:DWORD
    mov edi, OFFSET distArr            ; set every distance to -1
    mov ecx, MAP_SIZE
    mov eax, -1
clearDistances:
    mov [edi], eax
    add edi, 4
    loop clearDistances

    mov edi, OFFSET parentArr          ; set every parent to -1
    mov ecx, MAP_SIZE
    mov eax, -1
clearParents:
    mov [edi], eax
    add edi, 4
    loop clearParents

    xor esi, esi                       ; queue head
    xor edi, edi                       ; queue tail
    mov eax, startIdx
    mov queueArr[edi*4], eax
    inc edi
    mov distArr[eax*4], 0

bfsLoop:
    cmp esi, edi                       ; queue empty?
    jae finished
    mov eax, queueArr[esi*4]           ; current cell
    inc esi
    xor ebx, ebx                       ; direction counter
dirLoop:
    mov ecx, eax
    add ecx, dirOffs[ebx*4]            ; neighbour
    cmp ecx, MAP_SIZE                  ; unsigned: also rejects negatives
    jae nextDir
    cmp mapData[ecx], '.'              ; only free road
    jne nextDir
    cmp distArr[ecx*4], -1             ; already visited?
    jne nextDir
    mov edx, distArr[eax*4]
    inc edx
    mov distArr[ecx*4], edx
    mov parentArr[ecx*4], eax
    mov queueArr[edi*4], ecx           ; enqueue
    inc edi
nextDir:
    inc ebx
    cmp ebx, 4
    jb dirLoop
    jmp bfsLoop
finished:
    ret
BFS ENDP

END
