// SPDX-License-Identifier: GPL-2.0-or-later
// The station's own logger, which the logbook mirrors and checks against:
// HRD Logbook on Windows, cqrlog elsewhere.
#pragma once
#include "core/backends/orion/log/CqrlogSync.h"
#ifdef Q_OS_WIN
#include "core/backends/orion/log/HrdSync.h"
#endif

namespace AetherSDR::orion::logbook {
#ifdef Q_OS_WIN
using StationSync = HrdSync;
inline constexpr char kStationLog[] = "HRD Logbook";
#else
using StationSync = CqrlogSync;
inline constexpr char kStationLog[] = "cqrlog";
#endif
} // namespace AetherSDR::orion::logbook
