#pragma once
// OtaState — inline globals shared between AppRoutes (writer) and FirmwareUpdateModule (reader).
// AppRoutes updates these during POST /api/firmware; FirmwareUpdateModule reads them in loop1s().
// No synchronization: torn reads of the status string are acceptable for a display-only field.

#include "pal/Pal.h"

inline char g_otaStatus[64] = "idle";
inline int g_otaPct = 0;
inline pal::OtaHandle g_otaHandle = 0;
