#pragma once
#include <vector>

#include "../capture/display_info.h"
#include "settings_panel.h"

// Construye las tarjetas del panel. Con capture=true toma una miniatura de cada
// pantalla (cuesta ~200 ms); si no, solo rellena nombres y resoluciones.
std::vector<SettingsPanel::Card> BuildThumbnails(const std::vector<DisplayInfo>& displays,
                                                 int selectedMonitor, bool capture);
