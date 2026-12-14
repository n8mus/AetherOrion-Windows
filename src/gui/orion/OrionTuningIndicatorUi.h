#pragma once

// N8EM fork: hooks the tuning indicator (CW zero-beat and RTTY tones, brought
// over from AetherSDR's #1494) into the active slice's VFO flag. The model
// and bar live in this folder; the flag only owns a bar widget (VfoWidget).
// See FORK-NOTES.md.

#include <functional>

class QMainWindow;

namespace AetherSDR {

class RadioModel;
class SliceModel;

// Once, from the main window: builds the model and follows the active slice.
void installOrionTuningIndicator(QMainWindow* window, RadioModel* model,
                                 std::function<SliceModel*()> activeSlice);

// The RTTY panel's word: up (or an RTTY contest listening) with the engine's
// mark (audio Hz), shift and the sideband it reads on. No-op until installed.
void orionTuningIndicatorRtty(bool on, int markHz, int shiftHz, bool lsb);

}  // namespace AetherSDR
