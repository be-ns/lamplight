#include <Epub/LampLayout.h>

// Linked into a suite, this runs it as in safe mode.
static const bool safeMode = [] {
  lamplight::layoutOn = false;
  return true;
}();
