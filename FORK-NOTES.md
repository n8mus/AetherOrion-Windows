# Fork notes

Every place this fork touches upstream AetherSDR code outside
`src/core/backends/orion/`. Keep this list short; each entry is a
possible merge conflict when pulling from `upstream`.

| File | Change | Why |
|---|---|---|
| `CLAUDE.md` | Fork rules and pointers added above the upstream text | Fork rules load first in every Claude Code session |
| `CMakeLists.txt` | One line, `include(cmake/AetherOrion.cmake)`, after the `Qt6SerialPort_FOUND` block | Every fork build rule lives in that one file |
| `CMakeLists.txt` | One `if(COMMAND aether_orion_patch_setup_page_targets)` call right after `include(tests/tests.cmake)` | `RadioSetupDialog.cpp` calls `buildOrionSetupPage()`, so every test target that compiles that dialog needs the page's definition; one call beats editing a dozen test targets |
| `src/models/RadioModel.cpp` | `#include` of `OrionBackend.h` and one `orion` branch in `makeBackend()`, both under `AETHER_BACKEND_ORION` | The factory is the only place a family string picks a backend |
| `src/models/RadioModel.cpp` | In `publishCapabilities()`: a backend with no command plane that declares `hasSelectableMicInputs` gets its mic-source list from `capabilities().extensions["micInputs"]` | The Phone applet's MIC/PC choice; upstream fills that list only from the Flex `mic list` command. No family check |
| `src/gui/RadioSetupDialog.cpp` | Under `AETHER_BACKEND_ORION`: the include of `gui/orion/OrionSetupPage.h` and an "Orion" page in the Radio category, shown while a backend declaring the `orion` namespace is connected | The Orion's phones/speaker routing (`*UC`) and CW skimmer switches need a place in AetherSDR's own settings; the page itself lives in the fork's file |
| `src/gui/MainWindow_Spots.cpp` | Under `AETHER_BACKEND_ORION`, next to the RBN wiring: a listener re-armed on each connect that turns the backend's `orion` / `skimmer.spot` extension events into `DxSpot`s (source "Skimmer", violet, 10 min) through the same `queueSpotCmd` as RBN; plus three includes | The skimmer runs on the RSP2's IQ inside the backend; its finds join the panadapter like any spot source |
| `src/models/RadioModel.cpp` | In `setPcAudioEnabled()` and `notePcAudioEnabled()`, under `AETHER_BACKEND_ORION`: a backend declaring the `orion` namespace gets `audio.pc` / `audio.pc.state` | PC Audio decides whether slice volume and mute drive the RSP2 audio or the Orion's own AF (`*UM`/`*US`); upstream passes it to the `icom` namespace only |
| `src/gui/ConnectionPanel.h` | `kFamilyOrion` constant; `connectSerialRadio()` / `isSerialRadioSerial()` | Same pattern as the other families; startup auto-connect for serial radios |
| `src/gui/ConnectionPanel.cpp` | Family normalisation (two places), the "Ten-Tec Orion (serial)" radio-type entry, the hint and placeholder text, a serial branch in `loadRecentManualIps()` that fills the device box instead of clearing it, and an `orion` branch at the top of `probeRadio()` that hands the device path to the session as `orion:<path>` and remembers it (`SerialDevice/<family>`); the serial-family table (`kSerialRadioFamilies`, Omni VII joins it at step 5) that fills the device box; `connectSerialRadio()` | The manual-connect page is how the operator picks the radio; a serial radio has nothing to probe |
| `src/gui/MainWindow.cpp` | In the startup auto-connect block, under `AETHER_BACKEND_ORION`: a saved `<family>:/dev/...` serial connects directly via `connectSerialRadio()` | "Connect to last radio on start" waits for discovery or a routed IP, which a serial radio never gives |
| `src/gui/MainWindow_Menus.cpp` | Under `AETHER_ORION_LOGBOOK`: the include of `gui/orion/OrionLogbookUi.h` and one call, `installOrionLogbook(...)`, right after the Tools menu is created; under `AETHER_BACKEND_ORION`: the include of `gui/orion/OrionSkimmerUi.h` and one call, `installOrionSkimmerWindows(...)`, adding two Tools items | The station logbook's "Logbook" menu sits between Tools and View; the skimmer's band map and waterfall open from Tools |
| `src/gui/MainWindow_Wiring.cpp` | Under `AETHER_ORION_CONTEST`: the include of `gui/orion/OrionContestUi.h` and, in the spot-marker rebuild, `orionContestSpotColour()` ahead of the other colourings | The running contest's new-mult / workable / dupe / zero-point colours on the band map; invalid while no contest is open |
| `src/gui/MainWindow_Menus.cpp` | Under `AETHER_ORION_CONTEST`: the include of `gui/orion/OrionContestUi.h` and one call, `installOrionContest(...)`, adding two Tools items | Tools -> Contest panel (Ctrl+Shift+C) and Contest log...: the console's contest deck in the bottom dock (exclusive with the CW deck) and its manager window |
| `src/gui/MainWindow_Menus.cpp` | Under `AETHER_ORION_CONTEST`: the include of `gui/orion/OrionRttyUi.h` and one call, `installOrionRttyDeck(...)`, right after `installOrionContest(...)` | Tools -> RTTY panel (Ctrl+Shift+Y): the console's RTTY deck in the bottom dock (exclusive with the CW and contest decks), reading the active slice's audio through the decoder tap; F-keys and Enter transmit through `OrionRttyTx` and the SignaLink |
| `src/core/TxCoordinator.h` | Two one-line accessors on `TxCoordinator::Context`: `fromProducer()` and `continuousMicrophone()` | The Orion backend tells a modem producer's audio (data, always to the SignaLink) from the continuous microphone's (voice, MIC or PC as selected) |
| `src/gui/MainWindow_Wiring.cpp` | Under `AETHER_ORION_LOGBOOK`: the include of `gui/orion/OrionLogbookUi.h` and, in the spot-marker rebuild, `orionWorkedSpotColour()` when the DXCC colouring gave no colour | Spots coloured by worked-before status from the station log (red new, amber new band, green worked, grey confirmed) |
| `src/gui/PhoneCwApplet.cpp` | `setSelectableMicInputs()` uses the model's mic-input list when it has one, instead of always FlexRadio's MIC/BAL/LINE/ACC/PC | Shows the Orion's MIC and PC; a Flex is unchanged (its list comes from `mic list`) |
| `src/core/backends/IRadioBackend.h` | `setPanWaterfallRate()` and `setPanWaterfallAverage()`, both default no-ops | The waterfall gets its own copy of each frame from this backend, so it needs its own row interval and its own average; every other backend ignores them |
| `src/core/backends/RadioCapabilities.h` | One field, `backendPanWaterfallAveraging` | Declares that the waterfall is averaged separately from the trace; the Display panel's WF AVG row is shown only when it is present |
| `src/models/RadioModel.cpp` | In `requestPanDisplayRates()`: the waterfall rate also goes to the backend; plus `requestPanWaterfallAverage()` | The rows are still paced in RadioModel, but a backend shaping its own waterfall copy has to know the rate and the average |
| `src/gui/SpectrumOverlayMenu.cpp/.h` | A "WF AVG:" row at the top of the WATERFALL group, `wfAverageChanged`, `setWaterfallAverageAvailable()`, `syncWaterfallAverage()` | Separate controls for the trace and the waterfall: FFT AVG smooths the trace, WF AVG the waterfall. Hidden on every radio that does not declare it |
| `src/gui/MainWindow_Wiring.cpp` | The WF AVG connection, its availability, and its per-radio/per-pan persistence (`DisplayWfAverage/...`) | Nothing echoes the setting back, so the client owns it |
| `src/gui/MainWindow_Shortcuts.cpp` | In `toggleCwKeyerPanel()`, under `AETHER_BACKEND_ORION`: on the `orion` family the CWX indicator opens the fork's CW window instead of the CWX panel (setting `OrionCw/replaceCwx`) | Fork rule 2's CW exception: the station's CW window is the console's, on AetherSDR's keying |
| `src/gui/MainWindow_Menus.cpp` | Under `AETHER_BACKEND_ORION`: the include of `gui/orion/OrionCwUi.h` and two calls, `installOrionCwWindow(...)` and `installOrionCwDeck(...)`, each adding a Tools item | Tools -> CW window... (Ctrl+Shift+W) and Tools -> CW panel (Ctrl+Shift+P): the console's CW deck, as a bottom dock of the main window under the spectrum. The deck is the fork's own widget; the dock is added from the fork's installer, so no upstream layout code moves |
| `src/models/CwRxModel.cpp` | Under `AETHER_BACKEND_ORION`: `orion-fldigi` in `availableBackends()` and `makeBackend()`, plus one include | The Orion console's two CW readers join AetherSDR's own in the reader's decoder list |
| `src/gui/AppletPanel.cpp/.h` | Under `AETHER_BACKEND_ORION`: the `ROT` applet entry (the DCU-3 rotor tile) beside `GHE`, its bar-order slot and its palette category | The operator asked for the rotor on the right-hand panel, in the same shape as the Green Heron tile |
| `src/gui/MainWindow.cpp` | Under `AETHER_BACKEND_ORION`: hands the rotor tile the radio model after the panel is built | The panel is built before any radio exists |
| `src/gui/SpectrumWidget.cpp/.h` | `setOrionDigiTones()`, `drawOrionDigiTones()` and two one-line calls beside the two `drawTnfMarkers()` calls | The console's "RY" tone-pair lines on the pan: two thin dashed lines where the RTTY modem listens and transmits. Off unless the fork's RTTY panel or an RTTY contest turns them on |
| `src/gui/SpectrumWidget.cpp/.h` | Three colour schemes appended to `WfColorScheme` (Enhanced, Classic, Thermal) with their names and theme tokens | The console's palettes, offered beside AetherSDR's own. Appended, never reordered: the scheme is stored by index |
| `resources/themes/default-dark.json`, `src/core/ThemeSeedGenerated.cpp` | Three colormaps (`enhanced`, `classic`, `thermal`) | The palettes above; regenerated with `tools/gen_theme_seed.py` |
| `src/gui/MainWindow_Wiring.cpp` | `requestZeroBeatForSlice()` extracted from the VfoWidget lambda | The CW window's 0-BEAT button and the VFO box's run one implementation |
| `src/gui/MainWindow_Menus.cpp` | Two callbacks passed to `installOrionLogbook()`: a DX-cluster spot through `m_dxCluster->sendCommand()`, and opening AetherMap | The Log QSO window's Spot and Globe buttons; both belong to the host, not the window |
| `src/core/backends/orion/OrionCat.*` | `*CT` / `*CQ` / `*CD` and the `?CT ?CQ ?CD ?CK ?CS ?CW` queries, with a `CwRigReply` | The radio's own CW settings, which apply whatever does the keying |
| `tests/tests.cmake` | `orion_cat_test`, `orion_spectrum_test`, `orion_rxaudio_test`, `orion_peripherals_test`, `orion_skimmer_test`, `orion_logbook_test`, `orion_upload_test` and `orion_backend_test` appended at the end | Upstream requires every test target to be declared there |
| `tests/backend_seam_affinity_test.cpp` | `orion` added to the constructed-families list | The seam contract test covers the new backend too |

New files that upstream does not have (no merge risk):

- `FORK-NOTES.md` (this file)
- `cmake/AetherOrion.cmake`
- `docs/architecture/orion-backend-design.md`
- `src/core/backends/orion/` (`OrionBackend`, `OrionCat`, `OrionPollScheduler`,
  `OrionTxAudio`, the station peripherals `OrionWinKeyer`, `OrionRotor`
  (with `OrionRotctld`), `OrionCwDaemon`, `OrionPatMonitor`, the CW
  skimmer glue `OrionSkimmer` and `OrionSkimmerFeed`, and for the RSP2
  `Rsp2Receiver`, `OrionSpectrum`, `OrionRxAudio`, `SdrPlayApi`)
- `src/core/backends/orion/skimmer/` (`SkimmerEngine`, `CwDecoder`,
  `FldigiCwEngine`, `SkimServer`, `SkimStft`: ported from
  the Orion console, GPL-2.0-or-later, namespace and include paths only,
  plus the engine watching the LO instead of the dial and `SkimStft` on
  FFTW; built with OpenMP when found)
- `src/core/backends/orion/log/` (`LogDb`, `Adif`, `CqrlogSync`,
  `LogbookIndex`, `WsjtxListener`, `QslUploader`: ported from the Orion console,
  GPL-2.0-or-later, with AetherSDR settings and cty.dat; plus the glue
  `OrionLogbook`, and `OrionUploadSecrets` (upload secrets in the system
  keychain); needs Qt6::Sql)
- `src/core/backends/orion/OrionCwRxBackend.cpp/.h` (the console's CW
  readers as AetherSDR `CwRxBackend`s, over the skimmer's `skim::CwDecoder`)
- `src/gui/orion/OrionRotorApplet.cpp/.h` (the DCU-3 rotor tile)
- `src/gui/orion/OrionBrowserGlobe.cpp/.h` and `resources/orion-globe/`
  (the console's browser globe, ported whole, with its own assets so the
  page needs no network; see THIRD_PARTY_LICENSES 32 and 33)
- `src/core/backends/orion/CwMacros.cpp/.h` (the console's plain-language CW
  macro vocabulary, ported: namespace and include paths only)
- `src/core/backends/orion/log/QsoContext.h` (the console's shared
  current-QSO record, ported: the Log QSO window and the CW window are
  about one station)
- `src/gui/orion/OrionCwWindow.cpp/.h` and `src/gui/orion/OrionCwUi.cpp/.h`
  (the CW window and its Tools entry; the CW deck's installer)
- `src/core/backends/orion/contest/` (the console's contest core, src/contest
  and src/net/SntpCheck and src/util/CtyLookup: the rules table, the contest
  log in its own SQLite file, scoring, Cabrillo with its self-check, the call
  history, the practice caller, the online-score post and the SNTP clock
  check; namespace and include paths only, settings under OrionContest/)
- `src/gui/orion/OrionContestDeck`, `OrionContestWindow`, `OrionQtcDialog`,
  `OrionMultWindow` (the console's contest deck, manager window, WAE QTC
  dialog and multiplier grid, ported with the fork's stand-ins in
  `OrionContestHost` for the console's rotor link and QRZ lookup, the CW
  window as the keyer front, and `OrionContestSettings.h` mapping its
  QSettings keys onto AppSettings), and `OrionContestUi` (the Tools items,
  the bottom dock, the spot walk, the call frame, the spot colours, SO2V's
  ears and the pounce through the backend's `so2v.tx.set` verb, phone MOX
  through the transmit model, an abandoned call parked as a local spot).
  Not here yet: a second CW reader on VFO B for SO2V (one reader, on the
  active slice).
  **Sync marker (2026-11-27):** the contest core, the cty lookup, the SNTP
  check, the QTC dialog, the contest deck, the manager and multiplier
  windows and the tests are merged up to console commit `6572735`
  (previous port points: `1ed7ebe` core, `710c416` QTC dialog,
  `fbf9c34` deck). The dialogs wear the console's dark sheet
  (`OrionDarkDialog.h`, contest screens only). RTTY contests: the deck
  keys through `orionRttySend()` and reads `RttyEngine::textDecoded`
  (`OrionRttyUi`'s seam; `OrionContestUi` arms contest tuning once a
  second while an RTTY contest is up). The RTTY panel's deck is merged
  too (`OrionRttyTuneWidget.h` is the bars widget the console moved out
  of the deck). The RTTY skimmer is in too (`rtty/RttySkimmer`, on a third
  `OrionSkimmerFeed`; Radio Setup -> Orion "Skim RTTY", off by default,
  spots as "RTTY", also on the :7300 feed via `SkimServer::announceRtty`),
  with the console's live CW channel count, and the RY tone lines on the
  pan. The RTTY panel and an RTTY contest put the slice on LSB (USB stays USB) and
  put the old mode back when both are closed (`OrionRttyUi`; the Orion has
  no RTTY mode of its own). Not yet: the console's TX-filter floor, the SKIM
  menu's reach readout, the RTTY spot filters of the console's spot table. Method: three-way `git merge-file` of
  console base -> console HEAD onto the fork's file, then
  include/namespace/settings fix-ups (QSettings -> AppSettings under
  `OrionContest/`).
- `src/core/backends/orion/rtty/` (the console's RTTY modem, src/rtty:
  ITA2, the mark/space demodulator with its pair AFC, the AFSK modulator
  and `RttyEngine`, settings under `OrionRtty/`), `src/gui/orion/OrionRttyDeck`
  (the console's RTTY deck on the fork's stand-ins, as the contest deck)
  `src/gui/orion/OrionRttyUi` (the Tools item, the bottom dock, the
  decoder tap at 24 kHz into the modem, heard calls as "RTTY" spots, the
  spot walk, NARROW through the slice filter) and `src/gui/orion/OrionRttyTx`
  (the over on the host's own transmit path: PTT through the producer API
  under a TxCoordinator request, the modulator pulled in 20 ms blocks onto
  `AudioEngine::sendModemTxAudio`, PTT dropped only after the backend's
  drain, the shape of `RxPlaybackTransmitter`; the console's pacat path is
  gone from the engine). The SignaLink carries every modem producer's
  audio whatever the MIC/PC voice selection: the backend tells data from
  voice by the producer (`TxCoordinator::Context::continuousMicrophone()`),
  raises the aux profile for a data over keyed on the mic selection and
  gives the mic back on unkey. Not here yet: RY tone lines on the pan, a
  SignaLink audio tap as the alternative RX source.
- `src/gui/orion/OrionCwDeck.cpp/.h` and `src/gui/orion/OrionDeckStyle.h` (the
  console's CW deck, src/cw/CwDeck and src/ui/DeckStyle.h, on the fork's
  pieces: the CW window is the single keyer front, the logbook's index and
  cty.dat give worked-before and bearings, AetherSDR's callbook fills
  name/QTH/grid, the rotor tile turns the beam. `orionLogFromContext()` in
  `OrionLogbookUi` is the LOG path both the window and the deck use)
- `src/gui/orion/OrionSetupPage.cpp/.h` (Radio Setup -> Orion),
  `src/gui/orion/OrionLogbookUi.cpp/.h` (the Logbook menu, Log QSO window
  and logbook browser) and `src/gui/orion/OrionSkimmerUi.cpp/.h` (the
  skimmer band map and waterfall); all built into the AetherSDR target from
  `cmake/AetherOrion.cmake`
- `tests/orion_cat_test.cpp`, `tests/orion_backend_test.cpp`,
  `tests/orion_spectrum_test.cpp`, `tests/orion_rxaudio_test.cpp`,
  `tests/orion_peripherals_test.cpp`, `tests/orion_skimmer_test.cpp`,
  `tests/orion_logbook_test.cpp`, `tests/orion_upload_test.cpp`,
  `tests/orion_rtty_test.cpp`, `tests/orion_rttydeck_test.cpp`
- `tests/orion/fake_orion.py`

## Running against the fake radio

```bash
python3 tests/orion/fake_orion.py /tmp/fake-orion
```

Then, in AetherSDR's connection panel, choose **Ten-Tec Orion (serial)**
as the radio type, enter `/tmp/fake-orion` and connect. For the real radio
enter `/dev/orion`, with the Orion console closed (fork rule 7).

## The SDRplay library is never bundled (fork rule 5)

The RSP2 code needs the SDRplay API **headers** at build time (from the
operator's API install, never vendored) and loads `libsdrplay_api` with
`dlopen()` at run time. Nothing links it, so no AppImage or installer can
pick it up. Check after packaging changes:

```bash
ldd build/AetherSDR | grep -i sdrplay
```

It must print nothing.

## Station peripherals start with the Orion session

Connecting the Orion also opens the WinKeyer (FTDI `A904QF5Z`), the DCU-3
(`/dev/portS4`), rotctld on `localhost:4533` and cwdaemon on
`localhost:6789`, and watches Pat. Disconnecting releases all of them. The
Orion console must not be running (fork rule 7), and `rotctld.service`
stays retired. Each can be switched off for a session with a connect option
(`orion.winkeyer.device`, `orion.rotor.device`, `orion.cwdaemon.port`,
`orion.pat.url` = `none`); the tests use these to stay off the hardware.
| `src/models/RadioModel.cpp/.h` | `setPanBackendAverageOverride()`, and `requestPanAverage()` sends the override to the backend where one is set | The Orion Console mode averages its own trace, so the backend hands it raw frames; the pan model keeps FFT AVG, which returns when the override clears. 2D and 3D are fed as upstream feeds them |
| `src/gui/MainWindow_Wiring.cpp`, `src/gui/MainWindow_Session.cpp` | `syncBackendAverageToRenderMode()`, called on the Display panel's mode change, on pan display restore, on pan clone and on the startup mode restore | Same reason |
| `src/gui/SpectrumWidget.cpp/.h` | `SpectrumRenderMode::ModeOrion` (appended), the `m_orionPan` renderer built on first pick, `syncOrionPanSettings()`, the frame tap in `updateSpectrum()`, the gated spectrum/waterfall draws on both paint paths (two textures beside the 3DSS fallback on the GPU path), the overlay grid skipped in that mode, and the left-edge strips in the mouse handlers | Fork rule 2: the Orion console's panadapter as a third Display mode, drawn by `gui/orion/OrionPanRenderer` from this widget's own window, scheme, FFT AVG and waterfall rate; the waterfall's reference (`OrionPanWfRefDb`) is the one setting of its own |
| `src/gui/SpectrumOverlayMenu.cpp` | A third item, "Orion Console", in the Spectrum combo | The mode is picked where 2D and 3D are |
| `cmake/AetherOrion.cmake` | `src/gui/orion/OrionPanRenderer.cpp/.h` | The renderer, fork-only |
| `src/gui/MainWindow_Wiring.cpp`, `src/gui/SpectrumOverlayMenu.cpp/.h` | On the Spectrum combo's change to 3D: `setDssFloorDepth(6)`, `resetDisplay3DSettings()`, the menu's `syncDisplay3D(6, 70, 100)`, and FFT AVG set to 0 through the normal path | Picking 3D opens it as a fresh install would, whatever the sliders drifted to |

- RTTY TX filter floor (2026-11-27): `OrionCat` gained `*TF`/`?TF`/`@TF`; `OrionBackend::setRttyTxFloor` raises the TX width to 2800 Hz for RTTY (panel or contest) and restores it. No Phone applet rows (`hasTxFilterControls` stays false). No upstream file touched.

- Build fix (2026-12-14): `src/gui/map/WeatherRadarSource.cpp` four `append({time, time, {}})` calls name `WeatherRadarObservation` explicitly; Qt 6.12 found them ambiguous. Behaviour unchanged.

- Tuning indicator (2026-12-14): the CW zero-beat bar and RTTY two-tone bar from AetherSDR #1494 (v26.12.2, v26.12.3) in the VFO flag, left of the frequency readout. Their code is the fork's own: `src/core/backends/orion/OrionTuningEstimator.*`, `src/gui/orion/OrionTuningIndicator{Model,Bar,Ui}.*` (namespace `AetherSDR::orion`). Changes from upstream: no DAX route hints, no retune projection (the route restarts and the reading is learned again after a dial change), CWL as the reversed CW mode, and the RTTY context comes from the RTTY panel (`orionTuningIndicatorRtty()` called from `pushTones` in `OrionRttyUi.cpp`) since the Orion has no RTTY mode of its own. Hook-up points into upstream files: `src/gui/VfoWidget.h/.cpp` (`insertTuningIndicator(QWidget*)`, one layout pointer, no dependency on the fork) and `src/gui/MainWindow_Menus.cpp` (one `installOrionTuningIndicator(...)` call and its include). Test: `orion_tuning_test`.
