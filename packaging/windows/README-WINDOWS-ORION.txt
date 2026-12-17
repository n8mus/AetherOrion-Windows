AetherSDR-Orion for Windows (alpha)
==================================

AetherSDR with a backend for the Ten-Tec Orion (565/566) on serial CAT and
an SDRplay RSP2 as the panadapter. N8EM's own build. Not affiliated with
Ten-Tec, SDRplay or the AetherSDR project.

INSTALL (Windows 10/11, 64-bit)

 1. Install the SDRplay API/HW driver from https://www.sdrplay.com/api/
    It is proprietary and is not included. Without it the radio still works;
    the panadapter is just empty.
 2. Extract this zip to a folder of its own and run AetherSDR-Orion-Windows.exe there.
    Do not run it from inside the zip.
 3. Windows may say "Windows protected your PC" because the program is not
    signed: click More info, then Run anyway.

FIRST CONNECT

 1. Close any other program using the radio (including Orion Control).
 2. On the manual-connect page choose radio type "Ten-Tec Orion (serial)",
    type the radio's COM port (for example COM11) in the device box, Connect.
    The Orion can need a second try; the program does that by itself.

SETTINGS

 - Volume: with "PC Audio" (top title bar) ON, the sliders set the RSP2 sound
   on the PC speakers. OFF, they set the Orion's own audio.
 - Rotor (DCU-3) and WinKeyer: Radio Setup, Orion page, "Station ports".
   Type the COM ports; they apply at the next connect. Blank means off.
 - LP-100A wattmeter: Radio Setup, Peripherals, "LP-100A Meter", serial, pick
   the COM port. Its panel button is labelled LP100.
 - Call list for skimmer and contest: put MASTER.SCP beside AetherSDR-Orion-Windows.exe or
   in %LOCALAPPDATA%\AetherSDR.
 - Ham Radio Deluxe: if HRD Logbook is on this PC, its contacts are copied
   into this log (Logbook menu switches that off). Logbook window, "Check
   against HRD Logbook", sends HRD what it is missing; HRD Logbook must be
   open. Its port is 7826 (Online logs, HRD Logbook).

NOT YET TESTED ON WINDOWS

 Transmit audio through the SignaLink, the RTTY panel, the contest deck,
 CW sending, and the Omni VII (not supported in this build).

SOURCE AND LICENSE

 GPL-3. Source: the AetherSDR-Orion-Windows repository on GitHub (n8mus).
 Licenses of bundled components are in the licenses folder.
