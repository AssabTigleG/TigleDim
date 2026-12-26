#pragma once
#include <windows.h>
#include "config.hpp"

namespace TigleDim {

void ComputeSunTimesMinutes(const SYSTEMTIME& st, int latX100, int lonX100,
                            int* outSunriseMin, int* outSunsetMin);

void ShowLocationDialog(HWND hwndOwner, AppConfig* cfg, void (*onSaved)(HWND));
HWND GetLocationDialogHwnd();

} // namespace TigleDim
