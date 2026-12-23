#pragma once

#if LAMPLIGHT

#include <string>

class GfxRenderer;

namespace lamplight {
// Draws a cover of type for the piece at this path: its source, its title and its author.
// Only the lamp when there is no piece. Use it under RenderLock, on the main loop task.
void drawTypesetCover(GfxRenderer& renderer, const std::string& path);
}  // namespace lamplight

#endif
