# AetherSDR-Orion for Windows (alpha)

**A Windows console for the Ten-Tec Orion (565 / 566) with an SDRplay RSP2
panadapter.** It is N8EM's own build of the open-source
[AetherSDR](https://github.com/aethersdr/AetherSDR) client, with a backend
that talks to the Orion over serial CAT and draws the spectrum and waterfall
from an SDRplay receiver. The Orion is the radio; the SDRplay is the
panadapter. You need both for the full experience.

Not affiliated with Ten-Tec, SDRplay or the AetherSDR project.

> Looking for the other Windows program for the same radio? That is
> **[Orion Control for Windows](https://github.com/n8mus/Orion-Control-Windows)**,
> a separate, independent console. This one is the AetherSDR-style
> interface. Pick one: they cannot run at the same time because both want
> the radio's serial port.

## Download

**[Latest Windows zip](https://github.com/n8mus/AetherSDR-Orion-Windows/releases/latest)**
(all builds are on the
[Releases page](https://github.com/n8mus/AetherSDR-Orion-Windows/releases)).
Extract it to a folder of its own and run `AetherSDR-Orion-Windows.exe`. Do not run it from
inside the zip. Windows may say "Windows protected your PC" because the
program is not code-signed: click **More info**, then **Run anyway**.

Step-by-step setup is in
[`README-WINDOWS-ORION.txt`](packaging/windows/README-WINDOWS-ORION.txt).

## What you need

**Hardware**

- **Ten-Tec Orion 565 or Orion II 566**, connected to the PC by its RS-232
  CAT port: native serial, or a quality USB-serial adapter (FTDI advised).
  The Omni VII is **not** supported in this build.
- **SDRplay RSP2** for the panadapter and waterfall, fed from the Orion's
  spare RX antenna jack or an antenna tap. **The SDR feed must be
  TX-protected.** If your tap does not isolate the SDR while you transmit,
  100 W can destroy it. Without an SDRplay the radio still works; the
  panadapter is just empty.
- A PC with a 1080p (1920 x 1080) or larger display.
- Optional, each unlocking one feature: a **WinKeyer USB** (CW keying), a
  **SignaLink / USB audio codec** for the radio's audio (digital modes), a
  **Hy-Gain DCU-3** rotor controller, a **TelePost LP-100A** wattmeter.

**Software**

- Windows 10 or 11, 64-bit.
- The **[SDRplay API](https://www.sdrplay.com/api/)** v3.x, installed first.
  It is proprietary, so it is never bundled here. Its `sdrplay_apiService`
  must be running; the installer sets that up.
- Everything else (Qt, the speech model for Copy Assist, the VOACAP engine
  and so on) is in the zip.

## First connect

1. Close any other program that uses the radio, including Orion Control.
2. On the manual-connect page choose radio type **Ten-Tec Orion (serial)**,
   type the radio's COM port (for example `COM11`) in the device box and
   press **Connect**. The Orion can need a second try; the program does that
   by itself.
3. Rotor (DCU-3) and WinKeyer ports are on *Radio Setup, Orion page,
   Station ports*. The LP-100A is under *Radio Setup, Peripherals*. A blank
   port means that device is off.

## What works

Working on the author's station: Orion serial CAT, the RSP2 panadapter,
DCU-3 rotor, WinKeyer connection, LP-100A wattmeter, and a logbook with QRZ
lookup and Ham Radio Deluxe Logbook sync.

**Not yet tested on Windows:** transmit audio through a SignaLink, CW
sending, RTTY, the contest deck, and most online-log uploads. ClubLog needs
an application key and does not upload.

## How this relates to AetherSDR

AetherSDR is a cross-platform open-source client for FlexRadio transceivers.
This repository is a fork of it, adapted to the Ten-Tec Orion: the Orion CAT
backend, the SDRplay panadapter source and the Orion-specific CW, logbook,
contest and rotor panels live in the `Orion*` files under `src/gui/orion/`
and beside the radio backends. The FlexRadio features of the upstream program are still in the
code, but they are not what this build is for and are not tested here. For
the upstream project, its documentation and its FlexRadio releases, go to
[github.com/aethersdr/AetherSDR](https://github.com/aethersdr/AetherSDR).
The original upstream README is kept in the git history.

Build instructions are in [`docs/BUILDING.md`](docs/BUILDING.md).

## License

GPL-3, as AetherSDR is: see [`LICENSE`](LICENSE). The SDRplay API is
proprietary and is **not** part of this distribution; every user installs it
from SDRplay. Bundled third-party libraries keep their own licenses (see
[`THIRD_PARTY_LICENSES`](THIRD_PARTY_LICENSES) and each
`third_party/<lib>/LICENSE`).

*AetherSDR is an independent project and is not affiliated with or endorsed
by FlexRadio Systems. This build is not affiliated with or endorsed by
Ten-Tec or SDRplay.*
