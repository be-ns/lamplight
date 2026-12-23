#pragma once

#if LAMPLIGHT

#include <vector>

#include "activities/settings/SettingsSection.h"

class GfxRenderer;
class MappedInputManager;
struct SettingInfo;

namespace lamplight {
// Lamplight's rows on CrossPoint's settings screens, and the ways into what its home had:
// files, the library, sending files, plugins.
void addSettingsRows(SettingsSection section, std::vector<SettingInfo>& rows, GfxRenderer& renderer,
                     MappedInputManager& input);
}  // namespace lamplight

#endif
