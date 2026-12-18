; MediRush priority queue: binary min-heap; the smallest key is the next patient.
; ============================================================
; Module : heap.asm  (binary min-heap = triage priority queue)
; Key = (priority SHL 16) OR slot   (lower slot = arrived earlier)
; Smaller key = more urgent, so the root is the next patient.
; heapArr is 1-based: children of i are 2i and 2i+1.
; ============================================================
INCLUDE medi.inc

PUBLIC HeapClear, HeapInsert, HeapExtract, SiftDown

.data
heapArr  DWORD HEAP_MAX + 1 DUP(0)
hpSize DWORD 0

.code

HeapClear PROC
    mov hpSize, 0
    ret
HeapClear ENDP

; Insert key and sift it up
HeapInsert PROC USES eax ebx ecx edx, key:DWORD
    cmp hpSize, HEAP_MAX
    jae isFull
    inc hpSize
    mov ecx, hpSize                 ; hole position
    mov eax, key
siftUp:
    cmp ecx, 1
    jbe place
    mov ebx, ecx
    shr ebx, 1                        ; parent
    mov edx, heapArr[ebx*4]
    cmp edx, eax
    jbe place                         ; parent already smaller
    mov heapArr[ecx*4], edx           ; move parent down
    mov ecx, ebx
    jmp siftUp
place:
    mov heapArr[ecx*4], eax
isFull:
    ret
HeapInsert ENDP

; Remove and return the smallest key in EAX (0FFFFFFFFh if empty)
HeapExtract PROC USES ebx ecx
    cmp hpSize, 0
    je isEmpty
    mov eax, heapArr[4]               ; root
    mov ebx, hpSize
    mov ecx, heapArr[ebx*4]           ; last element moves to the root
    mov heapArr[4], ecx
    dec hpSize
    INVOKE SiftDown, 1                 ; EAX is preserved by SiftDown's USES list
    ret
isEmpty:
    mov eax, 0FFFFFFFFh
    ret
HeapExtract ENDP

; Move a value down until both children are greater than or equal to it.
; This version uses a loop, which is easier to trace than recursion.
SiftDown PROC USES eax ebx ecx edx, i:DWORD
    mov ebx, i                         ; EBX = current parent position
siftLoop:
    mov ecx, ebx
    shl ecx, 1                         ; ECX = left child position
    cmp ecx, hpSize
    ja siftDone                        ; no left child means no children

    mov edx, ecx                       ; EDX = smallest child position
    mov eax, heapArr[ecx*4]            ; EAX = left child value

    inc ecx                            ; ECX = right child position
    cmp ecx, hpSize
    ja checkParent                     ; no right child
    cmp heapArr[ecx*4], eax
    jae checkParent                    ; left child is smaller or equal
    mov edx, ecx                       ; right child is smaller
    mov eax, heapArr[ecx*4]

checkParent:
    cmp eax, heapArr[ebx*4]
    jae siftDone                       ; parent is already the smallest

    ; Swap the parent value with the smaller child.
    mov ecx, heapArr[ebx*4]
    mov heapArr[ebx*4], eax
    mov heapArr[edx*4], ecx
    mov ebx, edx                       ; continue from the child's position
    jmp siftLoop

siftDone:
    ret
SiftDown ENDP

END
