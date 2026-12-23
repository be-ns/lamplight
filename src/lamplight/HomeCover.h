#pragma once

#if LAMPLIGHT

#include <atomic>
#include <memory>
#include <string>

class GfxRenderer;

// The cover of a book on Home, in black and white. It is made once, by a task of its own so
// that Home can be used meanwhile, and stays in the book's cache folder. The converters
// allow only one user at a time: the task never outlives the screen that owns this.
class HomeCover {
 public:
  static constexpr int HEIGHT = 180;  // and 120 wide for most books

  ~HomeCover() { wait(); }

  // Main loop, without RenderLock except where it says so.
  void find(const std::string& path);  // `look` tells whether it is there, else it is being made
  bool making() const { return job != nullptr; }
  bool made();  // true once, when the task is done
  void wait();

  // Under RenderLock
  void look();
  bool there() const { return width > 0; }
  void draw(GfxRenderer& renderer, int middle, int top, int room) const;

 private:
  struct Job {
    std::string path;
    std::atomic<bool> done{false};
  };
  static void run(void* job);

  std::unique_ptr<Job> job;
  std::string book;
  std::string file;
  int width = 0;
  int height = 0;
};

#endif
