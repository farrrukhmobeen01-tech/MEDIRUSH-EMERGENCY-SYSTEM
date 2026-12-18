; MediRush console UI module: screens, drawing helpers, and scrolling alerts.
; ============================================================
; Module : ui.asm  - professional console user interface
;   * splash screen with loading bar
;   * boxed login screen with masked password
;   * boxed main menu (arrow keys / Enter / number keys)
;   * live dispatch screen: map, ambulance panel, hospital bed bars,
;     triage queue (colour by severity), scrolling alert log
; Screen layout (80 x 25):
;   row 0        title bar
;   rows 1-22    map box (x 0-41) | ambulances, hospitals, queue, alerts (x 42-79)
;   row 23       legend          row 24  key bar
; ============================================================
INCLUDE medi.inc

PUBLIC Spaces, WriteStrPad, WriteNumPad, DrawBar, GoXY, DrawBox, DrawBanner
PUBLIC SplashScreen, MenuScreen, DrawLoginScreen, ReadPassword, LoginMessage, LoginWelcome
PUBLIC DrawFrame, DrawAll, ClearAlerts, BeginAlert, EndAlert
PUBLIC AlertNew, AlertDispatch, AlertArrive, AlertDone, AlertRoad
PUBLIC sevColor, sevFg

.data
; colour attributes by severity (index 1-5): sev1 = white on red
sevColor  BYTE 0, 4Fh, 0Ch, 0Eh, 0Ah, 0Bh
sevFg     BYTE 0, 0Ch, 0Ch, 0Eh, 0Ah, 0Bh

; 2-D array of strings: 3 states x 10 bytes (row base = state*10)
stateTbl  BYTE "Idle",0,0,0,0,0,0
          BYTE "To scene",0,0
          BYTE "To hosp",0,0,0

prevCells DWORD 1024 DUP(0)            ; map cells that carried an overlay last frame
prevCnt   DWORD 0
routeCol  DWORD 14, 13, 10            ; route colour of ambulance 1, 2, 3

alertTxt  BYTE 108 DUP(0)             ; 3 lines x 36 bytes
alertCol  BYTE 7, 7, 7
alertTmp  BYTE 48 DUP(0)
savedLog  DWORD 0

; ---- big banner (5 rows) ----
ban1 BYTE " __  __ "," _____ "," ____  "," ___ "," ____  "," _   _ "," ____  "," _   _ ",0
ban2 BYTE "|  \/  |","| ____|","|  _ \ ","|_ _|","|  _ \ ","| | | |","/ ___| ","| | | |",0
ban3 BYTE "| |\/| |","|  _|  ","| | | |"," | | ","| |_) |","| | | |","\___ \ ","| |_| |",0
ban4 BYTE "| |  | |","| |___ ","| |_| |"," | | ","|  _ < ","| |_| |"," ___) |","|  _  |",0
ban5 BYTE "|_|  |_|","|_____|","|____/ ","|___|","|_| \_\"," \___/ ","|____/ ","|_| |_|",0
bannerRows DWORD OFFSET ban1, OFFSET ban2, OFFSET ban3, OFFSET ban4, OFFSET ban5

; ---- text ----
sSub1     BYTE "Hospital Emergency Triage & Ambulance Dispatch System",0
sSub2     BYTE "CEL324 COAL Lab   |   Fall 2026",0
sLoading  BYTE "Initialising dispatch engine...",0
sAnyKey   BYTE "Press any key to continue",0
sTagline  BYTE "Emergency Triage & Ambulance Dispatch System",0
sMenuTitle BYTE "MAIN MENU",0
sMenuHint BYTE "Up/Down + Enter, or press 1-9",0
sFooter   BYTE "Bahria University Islamabad   |   CEL324 COAL Lab",0
sItem1    BYTE "1   Start live simulation",0
sItem2    BYTE "2   View saved log file",0
sItem3    BYTE "3   View statistics report",0
sItem4    BYTE "4   Patient records (by severity)",0
sItem5    BYTE "5   Search patient by ID",0
sItem6    BYTE "6   Compare algorithms",0
sItem7    BYTE "7   Delete patient record",0
sItem8    BYTE "8   Logout",0
sItem9    BYTE "9   Exit",0
menuItems DWORD OFFSET sItem1, OFFSET sItem2, OFFSET sItem3, OFFSET sItem4, OFFSET sItem5, OFFSET sItem6, OFFSET sItem7, OFFSET sItem8, OFFSET sItem9

sLoginTitle BYTE "STAFF LOGIN",0
sLoginMsg BYTE "Authorised hospital staff only",0
sPwdLbl   BYTE "Password: ",0
sAttLbl   BYTE "Attempt ",0
sOf3      BYTE " of 3",0
sDenied   BYTE "Access denied. Try again.",0
sGranted  BYTE "Access granted. Loading...",0
sWelcome  BYTE "Access granted. Welcome, ",0
sLockedMsg BYTE "Too many attempts. Closing.",0

sTtlMap   BYTE "CITY MAP",0
sTtlAmb   BYTE "AMBULANCES",0
sTtlHosp  BYTE "HOSPITALS",0
sTtlQueue BYTE "TRIAGE QUEUE",0
sTtlAlert BYTE "ALERTS",0
sBar1     BYTE " MEDIRUSH  Triage & Dispatch",0
sTickLbl  BYTE " Tick ",0
sQueueLbl BYTE " Queue ",0
sDoneLbl  BYTE " Treated ",0
sPausedTx BYTE " PAUSED ",0
sAmbLbl   BYTE " A",0
sHospLbl  BYTE " H",0
sIcuLbl   BYTE "ICU ",0
sGenLbl   BYTE "  GEN ",0
sFreeLbl  BYTE "  free ",0
sOf8      BYTE "/8",0
sHashLbl  BYTE " #",0
sSevLbl   BYTE " sev ",0
sNowLbl   BYTE " now ",0
sWaitLbl  BYTE " wait ",0
sPlus     BYTE " +",0
sMore     BYTE " more waiting",0
sLg1      BYTE "Legend: ",0
sLg2      BYTE " patient  ",0
sLg3      BYTE " ambulance  ",0
sLg4      BYTE " hospital  ",0
sLg5      BYTE " blocked road",0
sKeyBar   BYTE " P Pause  B Block  U Unblock  E Random  M Add  +/- Speed  S Save  Q Quit",0

; alert fragments
aOpen     BYTE "[",0
aClose    BYTE "] ",0
aHashOnly BYTE "#",0
aNew      BYTE "NEW #",0
aSev      BYTE " severity ",0
aAmb      BYTE "Amb ",0
aArrow    BYTE " -> #",0
aHosp     BYTE " -> Hosp ",0
aAdm      BYTE " admitted, Hosp ",0
aDis      BYTE " discharged",0
aRoadB    BYTE "Road blocked - re-routing",0
aRoadU    BYTE "All roads reopened",0
aRoadN    BYTE "No free road to block",0

.code

; ============================================================
;  Small drawing helpers
; ============================================================

; Move the cursor to column px, row py
GoXY PROC USES eax edx, px:DWORD, py:DWORD
    mov edx, py
    shl edx, 8                        ; DH = row
    mov eax, px
    mov dl, al                        ; DL = column
    call Gotoxy
    ret
GoXY ENDP

; Write n spaces
Spaces PROC USES eax ecx, n:SDWORD
    mov ecx, n
    cmp ecx, 0
    jle spDone
    mov al, ' '
spLoop:
    call WriteChar
    loop spLoop
spDone:
    ret
Spaces ENDP

; Write a string, then pad with spaces up to width w
WriteStrPad PROC USES eax ebx edx, s:PTR BYTE, w:SDWORD
    INVOKE StrLenScas, s
    mov ebx, eax
    mov edx, s
    call WriteString
    mov eax, w
    sub eax, ebx
    INVOKE Spaces, eax
    ret
WriteStrPad ENDP

; Write an unsigned number, then pad with spaces up to width w
WriteNumPad PROC USES eax ebx ecx edx, v:DWORD, w:SDWORD
    mov eax, v
    mov ebx, 10
    mov ecx, 1                        ; number of digits
digitCount:
    cmp eax, 10
    jb digitsKnown
    xor edx, edx
    div ebx
    inc ecx
    jmp digitCount
digitsKnown:
    mov eax, v
    call WriteDec
    mov eax, w
    sub eax, ecx
    INVOKE Spaces, eax
    ret
WriteNumPad ENDP

; Draw a bar of `total` characters: first `filled` solid in colOn, rest shaded in colOff
DrawBar PROC USES eax ebx, filled:DWORD, total:DWORD, colOn:DWORD, colOff:DWORD
    xor ebx, ebx
barLoop:
    cmp ebx, total
    jae barDone
    cmp ebx, filled
    jae barOff
    mov eax, colOn
    call SetTextColor
    mov al, B_FULL
    jmp barPut
barOff:
    mov eax, colOff
    call SetTextColor
    mov al, B_SHADE
barPut:
    call WriteChar
    inc ebx
    jmp barLoop
barDone:
    ret
DrawBar ENDP

; Single-line box with a yellow title in the top border
DrawBox PROC USES eax ebx ecx edx, px:DWORD, py:DWORD, pw:DWORD, ph:DWORD, ttl:PTR BYTE, color:DWORD
    mov eax, color
    call SetTextColor
    INVOKE GoXY, px, py
    mov al, B_TL
    call WriteChar
    mov ecx, pw
    sub ecx, 2
topLine:
    mov al, B_H
    call WriteChar
    loop topLine
    mov al, B_TR
    call WriteChar

    mov eax, px                       ; title
    add eax, 2
    INVOKE GoXY, eax, py
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov al, ' '
    call WriteChar
    mov edx, ttl
    call WriteString
    mov al, ' '
    call WriteChar
    mov eax, color
    call SetTextColor

    mov ebx, 1                        ; side borders
sideLoop:
    mov eax, ph
    dec eax
    cmp ebx, eax
    jae bottomLine
    mov eax, py
    add eax, ebx
    INVOKE GoXY, px, eax
    mov al, B_V
    call WriteChar
    mov eax, px
    add eax, pw
    dec eax
    mov edx, py
    add edx, ebx
    INVOKE GoXY, eax, edx
    mov al, B_V
    call WriteChar
    inc ebx
    jmp sideLoop

bottomLine:
    mov eax, py
    add eax, ph
    dec eax
    INVOKE GoXY, px, eax
    mov al, B_BL
    call WriteChar
    mov ecx, pw
    sub ecx, 2
botLine:
    mov al, B_H
    call WriteChar
    loop botLine
    mov al, B_BR
    call WriteChar
    ret
DrawBox ENDP

; The big MEDIRUSH letters, 5 rows starting at row py
DrawBanner PROC USES eax ebx edx, py:DWORD
    mov eax, lightRed + (black * 16)
    call SetTextColor
    xor ebx, ebx
bannerLoop:
    mov eax, py
    add eax, ebx
    INVOKE GoXY, 12, eax
    mov edx, bannerRows[ebx*4]
    call WriteString
    inc ebx
    cmp ebx, 5
    jb bannerLoop
    ret
DrawBanner ENDP

; ============================================================
;  Splash, login and menu screens
; ============================================================

SplashScreen PROC USES eax ebx edx
    call Clrscr
    INVOKE DrawBanner, 3
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov dl, 13
    mov dh, 10
    call Gotoxy
    mov edx, OFFSET sSub1
    call WriteString
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov dl, 24
    mov dh, 12
    call Gotoxy
    mov edx, OFFSET sSub2
    call WriteString
    mov eax, cyan + (black * 16)
    call SetTextColor
    mov dl, 20
    mov dh, 15
    call Gotoxy
    mov edx, OFFSET sLoading
    call WriteString
    mov dl, 20
    mov dh, 16
    call Gotoxy
    xor ebx, ebx
loadLoop:                             ; animated 40-block loading bar
    mov eax, lightGreen + (black * 16)
    call SetTextColor
    mov al, B_FULL
    call WriteChar
    mov eax, 35
    call Delay
    inc ebx
    cmp ebx, 40
    jb loadLoop
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov dl, 27
    mov dh, 20
    call Gotoxy
    mov edx, OFFSET sAnyKey
    call WriteString
    call ReadChar
    ret
SplashScreen ENDP

DrawLoginScreen PROC USES eax edx, attempt:DWORD
    mov eax, lightGray + (black * 16)
    call SetTextColor
    call Clrscr
    INVOKE DrawBanner, 1
    INVOKE DrawBox, 20, 8, 40, 9, OFFSET sLoginTitle, cyan + (black * 16)
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov dl, 23
    mov dh, 10
    call Gotoxy
    mov edx, OFFSET sLoginMsg
    call WriteString
    mov dl, 23
    mov dh, 12
    call Gotoxy
    mov edx, OFFSET sPwdLbl
    call WriteString
    mov dl, 23
    mov dh, 14
    call Gotoxy
    mov edx, OFFSET sAttLbl
    call WriteString
    mov eax, attempt
    call WriteDec
    mov edx, OFFSET sOf3
    call WriteString
    mov eax, white + (black * 16)
    call SetTextColor
    mov dl, 33                     ; cursor waits at the password field
    mov dh, 12
    call Gotoxy
    ret
DrawLoginScreen ENDP

; Read a password without showing it (echo '*'), supports Backspace.
; EAX = number of characters typed
ReadPassword PROC USES ebx ecx edx edi, buf:PTR BYTE, maxLen:DWORD
    mov edi, buf
    xor ebx, ebx
pwLoop:
    call ReadChar
    cmp al, 0Dh                       ; Enter
    je pwDone
    cmp al, 8                         ; Backspace
    je pwBack
    cmp al, 20h                       ; ignore control / arrow keys
    jb pwLoop
    cmp ebx, maxLen
    jae pwLoop
    mov [edi + ebx], al
    inc ebx
    mov al, '*'
    call WriteChar
    jmp pwLoop
pwBack:
    test ebx, ebx
    jz pwLoop
    dec ebx
    mov al, 8
    call WriteChar
    mov al, ' '
    call WriteChar
    mov al, 8
    call WriteChar
    jmp pwLoop
pwDone:
    mov BYTE PTR [edi + ebx], 0
    mov eax, ebx
    ret
ReadPassword ENDP

; kind 0 = denied, 1 = granted, 2 = locked out
LoginMessage PROC USES eax edx, kind:DWORD
    mov dl, 23
    mov dh, 15
    call Gotoxy
    cmp kind, 1
    je granted
    cmp kind, 2
    je lockedOut
    mov eax, lightRed + (black * 16)
    call SetTextColor
    INVOKE WriteStrPad, OFFSET sDenied, 34
    ret
granted:
    mov eax, lightGreen + (black * 16)
    call SetTextColor
    INVOKE WriteStrPad, OFFSET sGranted, 34
    ret
lockedOut:
    mov eax, lightRed + (black * 16)
    call SetTextColor
    INVOKE WriteStrPad, OFFSET sLockedMsg, 34
    ret
LoginMessage ENDP

; Green welcome line with the user's name
LoginWelcome PROC USES eax edx, who:PTR BYTE
    mov dl, 23
    mov dh, 15
    call Gotoxy
    mov eax, lightGreen + (black * 16)
    call SetTextColor
    mov edx, OFFSET sWelcome
    call WriteString
    INVOKE WriteStrPad, who, 8
    ret
LoginWelcome ENDP

; Boxed main menu. EAX = chosen item 0-5
MenuScreen PROC USES ebx ecx edx
    LOCAL sel:DWORD
    mov sel, 0
    mov eax, lightGray + (black * 16)
    call SetTextColor
    call Clrscr
    INVOKE DrawBanner, 1
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov dl, 17
    mov dh, 7
    call Gotoxy
    mov edx, OFFSET sTagline
    call WriteString
    INVOKE DrawBox, 20, 9, 40, 14, OFFSET sMenuTitle, cyan + (black * 16)
    mov eax, gray + (black * 16)
    call SetTextColor
    mov dl, 22
    mov dh, 21
    call Gotoxy
    mov edx, OFFSET sMenuHint
    call WriteString
    mov dl, 14
    mov dh, 23
    call Gotoxy
    mov edx, OFFSET sFooter
    call WriteString
redraw:
    xor ebx, ebx
itemLoop:
    lea eax, [ebx + 11]
    INVOKE GoXY, 22, eax
    cmp ebx, sel
    jne normalItem
    mov eax, black + (lightCyan * 16)         ; highlighted row
    call SetTextColor
    mov al, '>'
    jmp drawMarker
normalItem:
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov al, ' '
drawMarker:
    call WriteChar
    mov al, ' '
    call WriteChar
    mov eax, menuItems[ebx*4]
    INVOKE WriteStrPad, eax, 34
    inc ebx
    cmp ebx, 9
    jb itemLoop
waitKey:
    call ReadKey                      ; ZF = 1 when no key
    jnz haveKey
    mov eax, 25
    call Delay
    jmp waitKey
haveKey:
    cmp dx, 26h                       ; VK_UP
    je goUp
    cmp dx, 28h                       ; VK_DOWN
    je goDown
    cmp al, 0Dh                       ; Enter
    je chosen
    cmp al, '1'
    jb letters
    cmp al, '9'
    ja letters
    sub al, '1'
    movzx eax, al
    mov sel, eax
    jmp chosen
letters:
    or al, 20h
    cmp al, 'w'
    je goUp
    cmp al, 's'
    je goDown
    jmp waitKey
goUp:
    cmp sel, 0
    je wrapUp
    dec sel
    jmp redraw
wrapUp:
    mov sel, 8
    jmp redraw
goDown:
    cmp sel, 8
    je wrapDown
    inc sel
    jmp redraw
wrapDown:
    mov sel, 0
    jmp redraw
chosen:
    mov eax, sel
    ret
MenuScreen ENDP

; ============================================================
;  Alert log (3 scrolling lines, built with the LogStr / LogNum helpers)
; ============================================================

ClearAlerts PROC USES eax ecx edi
    mov edi, OFFSET alertTxt
    mov ecx, 108
    mov al, 0
clearAlertText:
    mov BYTE PTR [edi], al
    inc edi
    loop clearAlertText
    mov alertCol[0], 7
    mov alertCol[1], 7
    mov alertCol[2], 7
    ret
ClearAlerts ENDP

; Start composing an alert: redirect the log writer to alertTmp and add "[tick] "
BeginAlert PROC USES eax
    mov eax, logPtr
    mov savedLog, eax
    mov logPtr, OFFSET alertTmp
    INVOKE LogStr, OFFSET aOpen
    INVOKE LogNum, gTick
    INVOKE LogStr, OFFSET aClose
    ret
BeginAlert ENDP

; Finish the alert, restore the log writer and scroll the new line in
EndAlert PROC USES eax ecx edi, color:DWORD
    mov edi, logPtr
    mov BYTE PTR [edi], 0
    mov eax, savedLog
    mov logPtr, eax
    INVOKE CopyBytes, OFFSET alertTxt + 36, OFFSET alertTxt, 72   ; scroll up
    mov edi, OFFSET alertTxt + 72                                 ; clear last line
    mov ecx, 36
    mov al, 0
clearLastAlertLine:
    mov BYTE PTR [edi], al
    inc edi
    loop clearLastAlertLine
    INVOKE StrLenScas, OFFSET alertTmp
    cmp eax, 34
    jbe lenOk
    mov eax, 34
lenOk:
    INVOKE CopyBytes, OFFSET alertTmp, OFFSET alertTxt + 72, eax
    mov al, alertCol[1]
    mov alertCol[0], al
    mov al, alertCol[2]
    mov alertCol[1], al
    mov eax, color
    mov alertCol[2], al
    ret
EndAlert ENDP

AlertNew PROC USES eax, pid:DWORD, sev:DWORD
    call BeginAlert
    INVOKE LogStr, OFFSET aNew
    INVOKE LogNum, pid
    INVOKE LogStr, OFFSET aSev
    INVOKE LogNum, sev
    mov eax, sev
    movzx eax, sevFg[eax]
    INVOKE EndAlert, eax
    ret
AlertNew ENDP

AlertDispatch PROC USES eax, ambNo:DWORD, pid:DWORD, sev:DWORD, hn:DWORD
    call BeginAlert
    INVOKE LogStr, OFFSET aAmb
    mov eax, ambNo
    inc eax
    INVOKE LogNum, eax
    INVOKE LogStr, OFFSET aArrow
    INVOKE LogNum, pid
    INVOKE LogStr, OFFSET aHosp
    mov eax, hn
    inc eax
    INVOKE LogNum, eax
    mov eax, sev
    movzx eax, sevFg[eax]             ; colour the alert by severity
    INVOKE EndAlert, eax
    ret
AlertDispatch ENDP

AlertArrive PROC USES eax, pid:DWORD, hn:DWORD
    call BeginAlert
    INVOKE LogStr, OFFSET aHashOnly
    INVOKE LogNum, pid
    INVOKE LogStr, OFFSET aAdm
    mov eax, hn
    inc eax
    INVOKE LogNum, eax
    INVOKE EndAlert, lightGreen
    ret
AlertArrive ENDP

AlertDone PROC USES eax, pid:DWORD
    call BeginAlert
    INVOKE LogStr, OFFSET aHashOnly
    INVOKE LogNum, pid
    INVOKE LogStr, OFFSET aDis
    INVOKE EndAlert, lightGray
    ret
AlertDone ENDP

; mode 1 = road blocked, 2 = roads reopened, 0 = nothing could be blocked
AlertRoad PROC USES eax, mode:DWORD
    call BeginAlert
    cmp mode, 1
    je roadBlocked
    cmp mode, 2
    je roadOpened
    INVOKE LogStr, OFFSET aRoadN
    INVOKE EndAlert, gray
    ret
roadBlocked:
    INVOKE LogStr, OFFSET aRoadB
    INVOKE EndAlert, lightRed
    ret
roadOpened:
    INVOKE LogStr, OFFSET aRoadU
    INVOKE EndAlert, lightGreen
    ret
AlertRoad ENDP

; ============================================================
;  Live dispatch screen
; ============================================================

; Static frame, drawn once when the simulation starts
DrawFrame PROC USES eax
    mov eax, lightGray + (black * 16)           ; Clrscr paints with the current colour
    call SetTextColor
    call Clrscr
    mov prevCnt, 0
    INVOKE DrawBox, 0, 1, 42, 22, OFFSET sTtlMap, cyan + (black * 16)
    INVOKE DrawBox, 42, 1, 38, 5, OFFSET sTtlAmb, cyan + (black * 16)
    INVOKE DrawBox, 42, 6, 38, 5, OFFSET sTtlHosp, cyan + (black * 16)
    INVOKE DrawBox, 42, 11, 38, 7, OFFSET sTtlQueue, cyan + (black * 16)
    INVOKE DrawBox, 42, 18, 38, 5, OFFSET sTtlAlert, cyan + (black * 16)
    call DrawMap

    mov dl, 1                      ; legend
    mov dh, 23
    call Gotoxy
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sLg1
    call WriteString
    mov eax, yellow + (black * 16)
    call SetTextColor
    mov al, 'P'
    call WriteChar
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sLg2
    call WriteString
    mov eax, lightGreen + (black * 16)
    call SetTextColor
    mov al, 'A'
    call WriteChar
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sLg3
    call WriteString
    mov eax, white + (red * 16)
    call SetTextColor
    mov al, 'H'
    call WriteChar
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sLg4
    call WriteString
    mov eax, lightRed + (black * 16)
    call SetTextColor
    mov al, 'X'
    call WriteChar
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sLg5
    call WriteString

    mov dl, 0                      ; key bar
    mov dh, 24
    call Gotoxy
    mov eax, black + (lightGray * 16)
    call SetTextColor
    INVOKE WriteStrPad, OFFSET sKeyBar, 78
    ret
DrawFrame ENDP

; Top status bar (white on blue), exactly 79 characters wide
DrawTitleBar PROC USES eax edx
    mov eax, white + (blue * 16)
    call SetTextColor
    mov dl, 0
    mov dh, 0
    call Gotoxy
    INVOKE WriteStrPad, OFFSET sBar1, 30
    mov edx, OFFSET sTickLbl
    call WriteString
    INVOKE WriteNumPad, gTick, 5
    mov edx, OFFSET sQueueLbl
    call WriteString
    INVOKE WriteNumPad, hpSize, 3
    mov edx, OFFSET sDoneLbl
    call WriteString
    INVOKE WriteNumPad, doneCount, 3
    mov al, '/'
    call WriteChar
    INVOKE WriteNumPad, MAX_PAT, 3
    cmp paused, 0
    je notPaused
    mov eax, yellow + (blue * 16)
    call SetTextColor
    mov edx, OFFSET sPausedTx
    call WriteString
    jmp barEnd
notPaused:
    INVOKE Spaces, 8
barEnd:
    mov eax, white + (blue * 16)
    call SetTextColor
    INVOKE Spaces, 4
    ret
DrawTitleBar ENDP

; Put back the normal look of every cell that carried an overlay last frame
RestoreOverlays PROC USES eax ebx
    xor ebx, ebx
restoreLoop:
    cmp ebx, prevCnt
    jae restoreDone
    INVOKE DrawCellBase, prevCells[ebx*4]
    inc ebx
    jmp restoreLoop
restoreDone:
    mov prevCnt, 0
    ret
RestoreOverlays ENDP

; Draw a symbol on a map cell and remember the cell for the next restore
Overlay PROC USES eax ebx, idx:DWORD, symb:BYTE, color:DWORD
    INVOKE PutCell, idx, symb, color
    mov ebx, prevCnt
    cmp ebx, 1024
    jae noRoom
    mov eax, idx
    mov prevCells[ebx*4], eax
    inc prevCnt
noRoom:
    ret
Overlay ENDP

; The road each busy ambulance still has to drive, shown with '*'
DrawRoutes PROC USES eax ebx ecx esi edi
    xor ebx, ebx
routeAmb:
    INVOKE AmbAddr, ebx
    mov esi, eax
    cmp (AMBULANCE PTR [esi]).state, AMB_IDLE
    je routeNext
    cmp (AMBULANCE PTR [esi]).ready, 0
    je routeNext
    lea edi, (AMBULANCE PTR [esi]).path
    mov ecx, (AMBULANCE PTR [esi]).pathPos
    inc ecx
routeCell:
    cmp ecx, (AMBULANCE PTR [esi]).pathLen
    jae routeNext                               ; the last cell keeps its own mark
    mov eax, [edi + ecx*4]
    INVOKE Overlay, eax, '*', routeCol[ebx*4]
    inc ecx
    jmp routeCell
routeNext:
    inc ebx
    cmp ebx, MAX_AMB
    jb routeAmb
    ret
DrawRoutes ENDP

; Ambulance panel: one line per ambulance (36 characters wide)
DrawAmbPanel PROC USES eax ebx ecx edx esi edi
    xor ebx, ebx
ambRows:
    lea eax, [ebx + 2]
    INVOKE GoXY, 43, eax
    INVOKE AmbAddr, ebx
    mov esi, eax
    mov edi, lightGreen + (black * 16)          ; colour by state
    movzx ecx, (AMBULANCE PTR [esi]).state
    cmp ecx, AMB_TO_SCENE
    jne notScene
    mov edi, yellow + (black * 16)
    jmp haveColour
notScene:
    cmp ecx, AMB_TO_HOSP
    jne haveColour
    mov edi, lightCyan + (black * 16)
haveColour:
    mov eax, edi
    call SetTextColor
    mov edx, OFFSET sAmbLbl
    call WriteString
    lea eax, [ebx + 1]
    call WriteDec
    mov al, ' '
    call WriteChar
    movzx eax, (AMBULANCE PTR [esi]).state
    imul eax, 10
    add eax, OFFSET stateTbl
    INVOKE WriteStrPad, eax, 9
    mov al, '('
    call WriteChar
    mov eax, (AMBULANCE PTR [esi]).pos
    shr eax, 6                                  ; row
    INVOKE WriteNumPad, eax, 2
    mov al, ','
    call WriteChar
    mov eax, (AMBULANCE PTR [esi]).pos
    and eax, 63                                 ; column
    INVOKE WriteNumPad, eax, 2
    mov al, ')'
    call WriteChar
    mov al, ' '
    call WriteChar
    cmp (AMBULANCE PTR [esi]).state, AMB_IDLE
    jne driving
    INVOKE DrawBar, 0, 8, edi, gray + (black * 16)
    INVOKE Spaces, 7
    jmp ambNext
driving:                                        ; route progress bar
    mov eax, (AMBULANCE PTR [esi]).pathPos
    shl eax, 3
    xor edx, edx
    mov ecx, (AMBULANCE PTR [esi]).pathLen
    test ecx, ecx
    jnz lenOk
    mov ecx, 1
lenOk:
    div ecx
    INVOKE DrawBar, eax, 8, edi, gray + (black * 16)
    mov eax, edi
    call SetTextColor
    mov edx, OFFSET sHashLbl
    call WriteString
    movzx eax, (AMBULANCE PTR [esi]).patSlot
    inc eax
    INVOKE WriteNumPad, eax, 3
    INVOKE Spaces, 2
ambNext:
    inc ebx
    cmp ebx, MAX_AMB
    jb ambRows
    ret
DrawAmbPanel ENDP

; Hospital panel: free-bed bars (green = free, shaded red = occupied)
DrawHospPanel PROC USES eax ebx ecx edx esi edi
    xor ebx, ebx
hospRows:
    lea eax, [ebx + 7]
    INVOKE GoXY, 43, eax
    mov eax, white + (black * 16)
    call SetTextColor
    mov edx, OFFSET sHospLbl
    call WriteString
    lea eax, [ebx + 1]
    call WriteDec
    mov al, ' '
    call WriteChar
    mov edx, OFFSET sIcuLbl
    call WriteString
    INVOKE CountFree, ebx, ICU_MASK
    mov esi, eax
    INVOKE DrawBar, esi, 2, lightGreen + (black * 16), red + (black * 16)
    mov eax, white + (black * 16)
    call SetTextColor
    mov edx, OFFSET sGenLbl
    call WriteString
    INVOKE CountFree, ebx, GEN_MASK
    mov edi, eax
    INVOKE DrawBar, edi, 6, lightGreen + (black * 16), red + (black * 16)
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sFreeLbl
    call WriteString
    lea eax, [esi + edi]
    INVOKE WriteNumPad, eax, 2
    mov edx, OFFSET sOf8
    call WriteString
    INVOKE Spaces, 3
    inc ebx
    cmp ebx, MAX_HOSP
    jb hospRows
    ret
DrawHospPanel ENDP

; Triage queue: the most urgent waiting patients first
DrawQueuePanel PROC USES eax ebx ecx edx esi edi
    LOCAL lastKey:DWORD, bestKey:DWORD, rowsMax:DWORD, row:DWORD
    mov lastKey, 0
    mov rowsMax, 5
    cmp hpSize, 5
    jbe rowsSet
    mov rowsMax, 4                              ; last line becomes "+N more"
rowsSet:
    mov row, 0
nextRow:
    mov eax, row
    cmp eax, rowsMax
    jae afterRows
    mov bestKey, 0FFFFFFFFh                     ; smallest key greater than lastKey
    xor ebx, ebx
scanPat:
    cmp ebx, patCount
    jae scanned
    INVOKE PatientAddr, ebx
    mov esi, eax
    cmp (PATIENT PTR [esi]).status, PST_WAIT
    jne scanNext
    INVOKE MakeKey, ebx
    cmp eax, lastKey
    jbe scanNext
    cmp eax, bestKey
    jae scanNext
    mov bestKey, eax
scanNext:
    inc ebx
    jmp scanPat
scanned:
    mov eax, row
    add eax, 12
    INVOKE GoXY, 43, eax
    cmp bestKey, 0FFFFFFFFh
    je blankRow
    mov eax, bestKey
    mov lastKey, eax
    and eax, 0FFh                               ; slot number
    INVOKE PatientAddr, eax
    mov esi, eax
    movzx eax, (PATIENT PTR [esi]).prio
    movzx eax, sevColor[eax]
    call SetTextColor
    mov edx, OFFSET sHashLbl
    call WriteString
    INVOKE WriteNumPad, (PATIENT PTR [esi]).id, 3
    mov al, ' '
    call WriteChar
    lea eax, (PATIENT PTR [esi]).pname
    INVOKE WriteStrPad, eax, 8
    mov edx, OFFSET sSevLbl
    call WriteString
    movzx eax, (PATIENT PTR [esi]).severity
    call WriteDec
    mov edx, OFFSET sNowLbl
    call WriteString
    movzx eax, (PATIENT PTR [esi]).prio
    call WriteDec
    mov edx, OFFSET sWaitLbl
    call WriteString
    mov eax, gTick
    sub eax, (PATIENT PTR [esi]).arriveTick
    INVOKE WriteNumPad, eax, 4
    jmp rowDone
blankRow:
    mov eax, lightGray + (black * 16)
    call SetTextColor
    INVOKE Spaces, 36
rowDone:
    inc row
    jmp nextRow
afterRows:
    cmp hpSize, 5
    jbe queueEnd
    mov eax, 16
    INVOKE GoXY, 43, eax
    mov eax, lightGray + (black * 16)
    call SetTextColor
    mov edx, OFFSET sPlus
    call WriteString
    mov eax, hpSize
    sub eax, 4
    INVOKE WriteNumPad, eax, 3
    INVOKE WriteStrPad, OFFSET sMore, 31
queueEnd:
    ret
DrawQueuePanel ENDP

; Alert panel: three lines, newest at the bottom
DrawAlertPanel PROC USES eax ebx
    xor ebx, ebx
alertRows:
    lea eax, [ebx + 19]
    INVOKE GoXY, 43, eax
    movzx eax, alertCol[ebx]
    call SetTextColor
    mov eax, ebx
    imul eax, 36
    add eax, OFFSET alertTxt
    INVOKE WriteStrPad, eax, 36
    inc ebx
    cmp ebx, 3
    jb alertRows
    ret
DrawAlertPanel ENDP

; Everything that changes from tick to tick
DrawAll PROC USES eax ebx esi
    call DrawTitleBar
    call RestoreOverlays
    call DrawRoutes                             ; first, so marks stay on top

    xor ebx, ebx                                ; blocked roads
blockRows:
    cmp ebx, blockCnt
    jae blockEnd
    INVOKE Overlay, blockList[ebx*4], 'X', lightRed + (black * 16)
    inc ebx
    jmp blockRows
blockEnd:

    xor ebx, ebx                                ; hospitals
hospMarks:
    INVOKE Overlay, hospIdx[ebx*4], 'H', white + (red * 16)
    inc ebx
    cmp ebx, MAX_HOSP
    jb hospMarks

    xor ebx, ebx                                ; patients (colour = severity)
patMarks:
    cmp ebx, patCount
    jae patEnd
    INVOKE PatientAddr, ebx
    mov esi, eax
    cmp (PATIENT PTR [esi]).status, PST_WAIT
    je drawPatient
    cmp (PATIENT PTR [esi]).status, PST_ASSIGNED
    jne patNext
drawPatient:
    movzx eax, (PATIENT PTR [esi]).severity
    movzx eax, sevColor[eax]
    INVOKE Overlay, (PATIENT PTR [esi]).locIdx, 'P', eax
patNext:
    inc ebx
    jmp patMarks
patEnd:

    xor ebx, ebx                                ; ambulances on top
ambMarks:
    INVOKE AmbAddr, ebx
    mov esi, eax
    mov eax, lightGreen + (black * 16)
    cmp (AMBULANCE PTR [esi]).state, AMB_IDLE
    je ambColour
    mov eax, lightCyan + (black * 16)
ambColour:
    INVOKE Overlay, (AMBULANCE PTR [esi]).pos, 'A', eax
    inc ebx
    cmp ebx, MAX_AMB
    jb ambMarks

    call DrawAmbPanel
    call DrawHospPanel
    call DrawQueuePanel
    call DrawAlertPanel
    mov dl, 79                                ; park the cursor out of the way
    mov dh, 0
    call Gotoxy
    ret
DrawAll ENDP

END
