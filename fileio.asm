; MediRush file module: build patient log text and save/read medirush_log.txt.
; ============================================================
; Module : fileio.asm  (patient log text buffer + file I/O)
; Records are built in logBuf with simple byte loops, then written with
; Irvine32's CreateOutputFile / WriteToFile (wrappers over Win32
; CreateFile / WriteFile) and read back with OpenInputFile /
; ReadFromFile.
; ============================================================
INCLUDE medi.inc

PUBLIC LogStr, LogNum, AppendLog, SaveLog, ShowSavedLog, logBuf, logPtr

.data
logBuf   BYTE 4096 DUP(0)
logPtr   DWORD OFFSET logBuf
readBuf  BYTE 4100 DUP(0)
hFile    DWORD 0
fileName BYTE "medirush_log.txt",0

sLogTop  BYTE "  ID    NAME      SEV   RESPONSE  HOSPITAL  BED",0Dh,0Ah
         BYTE "  -----------------------------------------------",0Dh,0Ah
LOG_TOP_LEN = $ - sLogTop
sGap     BYTE "  ",0
sH       BYTE "H",0
sCRLF    BYTE 0Dh,0Ah,0
msgSaved  BYTE "Log saved to medirush_log.txt",0Dh,0Ah,0
msgNoFile BYTE "No saved log found yet. Run a simulation first.",0Dh,0Ah,0
msgErr    BYTE "File error.",0Dh,0Ah,0

.code

; Append a zero-terminated string to the log using a simple copy loop.
LogStr PROC USES eax esi edi, s:PTR BYTE
    mov esi, s
    mov edi, logPtr
copyLoop:
    mov al, [esi]
    cmp al, 0
    je copied
    mov [edi], al
    inc esi
    inc edi
    jmp copyLoop
copied:
    mov logPtr, edi
    ret
LogStr ENDP

; Append an unsigned number in decimal (DIV by 10, digits via the stack)
LogNum PROC USES eax ebx ecx edx edi, n:DWORD
    cld
    mov eax, n
    mov ebx, 10
    xor ecx, ecx
divLoop:
    xor edx, edx
    div ebx
    push edx                           ; remainder = next digit (reverse order)
    inc ecx
    test eax, eax
    jnz divLoop
    mov edi, logPtr
writeLoop:
    pop eax
    add al, '0'
    mov [edi], al
    inc edi
    loop writeLoop
    mov logPtr, edi
    ret
LogNum ENDP

; Add spaces until the column that began at startAt is w characters wide
LogPad PROC USES ecx edi, startAt:DWORD, w:DWORD
    mov edi, logPtr
    mov ecx, startAt
    add ecx, w
padLoop:
    cmp edi, ecx
    jae padded
    mov BYTE PTR [edi], ' '
    inc edi
    jmp padLoop
padded:
    mov logPtr, edi
    ret
LogPad ENDP

; Append one finished patient as a table row
AppendLog PROC USES eax ebx esi, slot:DWORD
    INVOKE PatientAddr, slot
    mov esi, eax
    ASSUME esi:PTR PATIENT
    INVOKE LogStr, OFFSET sGap
    mov ebx, logPtr                    ; EBX = start of the current column
    INVOKE LogNum, [esi].id
    INVOKE LogPad, ebx, 6
    mov ebx, logPtr
    lea eax, [esi].pname
    INVOKE LogStr, eax
    INVOKE LogPad, ebx, 10
    mov ebx, logPtr
    movzx eax, [esi].severity
    INVOKE LogNum, eax
    INVOKE LogPad, ebx, 6
    mov ebx, logPtr
    INVOKE LogNum, [esi].respTime
    INVOKE LogPad, ebx, 10
    mov ebx, logPtr
    INVOKE LogStr, OFFSET sH
    movzx eax, [esi].hosp
    inc eax
    INVOKE LogNum, eax
    INVOKE LogPad, ebx, 10
    movzx eax, [esi].bedNo
    inc eax
    INVOKE LogNum, eax
    INVOKE LogStr, OFFSET sCRLF
    ASSUME esi:NOTHING
    ret
AppendLog ENDP

; Write the whole log buffer to medirush_log.txt
SaveLog PROC USES eax ecx edx
    mov edx, OFFSET fileName
    call CreateOutputFile
    cmp eax, INVALID_HANDLE_VALUE
    je saveError
    mov hFile, eax
    mov edx, OFFSET sLogTop            ; table heading first
    mov ecx, LOG_TOP_LEN
    call WriteToFile
    mov eax, hFile
    mov ecx, logPtr
    sub ecx, OFFSET logBuf             ; bytes to write
    mov edx, OFFSET logBuf
    call WriteToFile
    mov eax, hFile
    call CloseFile
    mov recordsSaved, 1
    ret
saveError:
    mov edx, OFFSET msgErr
    call WriteString
    ret
SaveLog ENDP

; Read medirush_log.txt and print it
ShowSavedLog PROC USES eax ecx edx esi
    mov edx, OFFSET fileName
    call OpenInputFile
    cmp eax, INVALID_HANDLE_VALUE
    je noFile
    mov hFile, eax
    mov edx, OFFSET readBuf
    mov ecx, 4000
    call ReadFromFile
    jc readFailed
    mov readBuf[eax], 0                ; terminate the text
    mov esi, OFFSET readBuf            ; print, pausing every 20 lines
    xor ecx, ecx
showLoop:
    mov al, [esi]
    test al, al
    jz readFailed
    call WriteChar
    inc esi
    cmp al, 0Ah
    jne showLoop
    inc ecx
    cmp ecx, 20
    jb showLoop
    call WaitMsg
    call Clrscr
    xor ecx, ecx
    jmp showLoop
readFailed:
    mov eax, hFile
    call CloseFile
    ret
noFile:
    mov edx, OFFSET msgNoFile
    call WriteString
    ret
ShowSavedLog ENDP

END
