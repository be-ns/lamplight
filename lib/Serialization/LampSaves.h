#pragma once

#if LAMPLIGHT

#include <atomic>

// Whether what the reader saves for you reaches the card: the reading place, Passages,
// settings and Lamplight's lists. The code that writes them reports here, and a screen
// asks whether there is something to say. Nothing here reads or writes the card, and
// nothing is tried again because of it.
namespace lamplight::saves {
namespace detail {
inline std::atomic<bool> failing{false};
inline std::atomic<bool> told{false};
}  // namespace detail

// The card took a save, or did not. Gives `ok` back, so that it fits around a result.
inline bool report(const bool ok) {
  detail::failing.store(!ok, std::memory_order_relaxed);
  // After a save that worked, the next one that fails is news again.
  if (ok) detail::told.store(false, std::memory_order_relaxed);
  return ok;
}

// True once: at the first save that failed since the last one that worked, or since the start.
inline bool news() {
  return detail::failing.load(std::memory_order_relaxed) && !detail::told.exchange(true, std::memory_order_relaxed);
}

// For a screen that says by itself that its own save failed: that was the telling.
inline void said() {
  if (detail::failing.load(std::memory_order_relaxed)) detail::told.store(true, std::memory_order_relaxed);
}

// What one screen needs to say so: once, and for a time that starts when the words are on
// the glass. A slow card or a slow refresh must not use the time up. `over` is for the
// main loop, `frame`, `draws`, `shown` and `seen` for the render task, `look` for either.
class Notice {
 public:
  static constexpr unsigned long SHOWN_MS = 5000;

  // True once, when there is news: draw the screen again, with the words.
  bool look() {
    if (wanted.load(std::memory_order_relaxed) || !news()) return false;
    wanted.store(true, std::memory_order_relaxed);
    return true;
  }
  // True once, when the words have had their time: draw the screen again, without them.
  // Not while a frame is on its way. That frame leaves them out by itself.
  bool over(const unsigned long now) {
    if (drawing.load(std::memory_order_acquire) || !hadItsTime(now)) return false;
    seen();
    return true;
  }
  // A frame is begun. It may take seconds, and what is on the glass now is as good as gone.
  void frame() { drawing.store(true, std::memory_order_release); }
  // Whether the words go into this frame. Without `room`, because something else is being said,
  // they wait and get their whole time later.
  bool draws(const bool room, const unsigned long now) {
    if (hadItsTime(now)) seen();
    const bool inFrame = room && wanted.load(std::memory_order_relaxed);
    if (!inFrame) onGlass.store(false, std::memory_order_release);
    drawing.store(false, std::memory_order_release);
    return inFrame;
  }
  // The frame with the words is on the glass.
  void shown(const unsigned long now) {
    if (onGlass.load(std::memory_order_relaxed)) return;
    since.store(now, std::memory_order_relaxed);
    onGlass.store(true, std::memory_order_release);
  }
  bool showing() const { return onGlass.load(std::memory_order_acquire); }
  // Enough: the words are not drawn again.
  void seen() {
    wanted.store(false, std::memory_order_relaxed);
    onGlass.store(false, std::memory_order_release);
  }

 private:
  bool hadItsTime(const unsigned long now) const {
    return onGlass.load(std::memory_order_acquire) && now - since.load(std::memory_order_relaxed) >= SHOWN_MS;
  }

  std::atomic<bool> wanted{false};
  std::atomic<bool> onGlass{false};
  std::atomic<bool> drawing{false};
  std::atomic<unsigned long> since{0};
};
}  // namespace lamplight::saves

#endif
