# MediRush - Hospital Emergency Triage & Ambulance Dispatch

CEL324 COAL Lab - 32-bit MASM/Irvine32 backend with a Raylib C++ front end.

## Important: build the GUI version

This ZIP contains two front ends:

- `gui.cpp` + `engine.asm`: the current Raylib GUI application.
- `main.asm`: the older Irvine32 console application.

The Visual Studio project is configured for the **GUI version**. It builds `engine.asm` and the shared MASM modules, and deliberately excludes `main.asm`. Do not add `main.asm` back to the GUI link: it defines the same engine procedures and global variables as `engine.asm`.

## Required software

1. Visual Studio 2022 with **Desktop development with C++** and the **MASM build customization** installed.
2. 32-bit Irvine library files (`Irvine32.inc` and `Irvine32.lib`).
3. Raylib installed through vcpkg for the `x86-windows` triplet.

The project currently uses these paths, based on the paths in the uploaded build logs:

- Irvine32: `C:\Program Files (x86)\asmbook-main\Irvine`
- Raylib: `C:\vcpkg\installed\x86-windows`

If your installation folders differ, open `coaltest.asm.vcxproj` and edit the `IrvineDir` and `RaylibRoot` properties near the top.

## Build steps

1. Extract the entire ZIP to a normal writable folder.
2. Open `coaltest.asm.sln` in Visual Studio.
3. Select **Debug** and **Win32** in the toolbar. This project is 32-bit because Irvine32 uses the 32-bit MASM toolchain (`ml.exe`), not `ml64.exe`.
4. Choose **Build > Clean Solution**.
5. Choose **Build > Rebuild Solution**.
6. Run with **Debug > Start Without Debugging**.

The solution intentionally exposes only Win32 configurations to prevent accidentally building this Irvine32 project as x64.

## Raylib runtime DLL

The `x86-windows` vcpkg triplet is normally a dynamic-library triplet. If the program builds but Windows reports that `raylib.dll` is missing when you run it, copy:

`C:\vcpkg\installed\x86-windows\bin\raylib.dll`

next to the generated `coaltest.asm.exe` (normally under `Debug`).

## Login

The GUI login accepts either password (case-insensitive):

- `FARRUKH033`
- `ABDULLAH048`

## GUI features (version 2.0)

The interface follows one design system: navy sidebar, white cards, blue accent, semantic severity colours (critical red, high orange, normal blue, treated green), Inter typography and one family of line icons. It collapses to an icon sidebar on narrow windows (minimum 1100 x 700).

Navigation (grouped in the sidebar):

- **Live operations**: city map with roads, closed roads, routes, hospitals, ambulances and emergencies (hover for details, click a patient for the detail dialog); six live KPIs; ambulance, bed and triage-queue panels; control bar with Start / Pause / Resume (`Space` or `P`), speed -/+ (`-` `+`), New emergency (`E`), Block road (`B`), Unblock roads (`U`), Save log, End simulation and New shift.
- **Patients**: full records table with search by ID, severity and status filters, severity sort (uses the MASM `SortPatientIndexes`) or arrival order, registration through a dialog with a clickable road map, deletion (waiting/treated only, as the engine requires) and a patient detail dialog with a progress tracker.
- **Ambulances**: per-unit position, status, assigned patient, destination, route progress, ETA, trips and utilisation, plus a route map that highlights the selected unit.
- **Hospitals**: bed grid (2 ICU + 6 general) showing which patient holds each bed, free/admitted/incoming counts, and an allocation table.
- **Analytics**: emergencies, treated, waiting, remaining, average response, severity distribution, ambulance utilisation, hospital occupancy, completion breakdown and a response-time chart per patient.
- **Algorithm study**: FCFS against urgency-first with paired bars, differences and a plain-language reading. Both runs use the same random seed in the engine.
- **Saved logs**: reads `medirush_log.txt` (the existing MASM format), with search, severity filter, Refresh, Save log now, file size and last-saved time, and graceful empty / missing / unreadable-line states.
- **Patient search**: look up an ID and see its full record and assigned resources.

Top bar: breadcrumb, simulation state, local clock and shift tick, notification centre (latest engine alerts), user menu (sign out, exit). Toasts and confirmation dialogs replace console messages.

## What changed compared with version 1

- `gui.cpp` was rewritten; **no MASM file was changed**. Procedure names, calling conventions and data structures are untouched, and the GUI reads the same exported symbols as before.
- New screens: Ambulances, Hospitals, Analytics, Patient search (the old Shift report became Analytics).
- The simulation now keeps running on every screen (before, it advanced only on Live operations) and starts when you press **Start simulation**.
- New: End simulation, Exit application, notification centre, tooltips, toasts, skeleton loading on table pages, collapsible sidebar, inline form validation.
- Text now renders every glyph used by the interface (the old font load only included plain ASCII, so symbols such as the minus sign showed as `?`).
- Fonts: Inter is bundled in `assets/fonts` (SIL Open Font License) and copied next to the executable by a post-build step. If it is missing the program falls back to Segoe UI.

## Behaviour to know about

- **Algorithm study** replaces the live shift. The engine has one set of globals, so the comparison runs two fresh shifts and then the GUI starts a new empty shift. The dialog warns about this and the log can be saved first.
- **Assigned ambulance** is shown only while the patient is assigned or on board. The engine does not record which unit delivered a patient afterwards, so finished cases show a dash.
- **Saved log format** has no per-record timestamps (existing MASM format, kept as is). The screen shows response time, hospital and bed, plus the file's last-saved time.
- **Waiting time** is `now - arrival` while a patient is waiting or assigned, and the final response time once an ambulance has reached them.
- Closing a shift automatically saves the log (as before); otherwise use **Save log**.

## Verification notes

- The GUI was compiled warning-free with `-Wall -Wextra` against Raylib 5.5 and run on Linux under a virtual display, driving every screen and dialog at 1440 x 900 and 1100 x 700, with a test-only C++ stand-in for the engine.
- The MASM modules could not be assembled or linked in that environment (no Windows, `ml.exe` or Irvine32), so **the final Visual Studio build and a run against the real MASM engine still need to be done on your Windows machine**. The extern declarations in `gui.cpp` match the previous version plus `recordsSaved`, `resFcfs` and `resUrgent`, which are already `PUBLIC` in `extras.asm`.

## Zoom

The whole interface scales to your screen (default 150%, never below the 1100 x 700 layout size). Use `Ctrl +` / `Ctrl -` to change it and `Ctrl 0` to reset.
