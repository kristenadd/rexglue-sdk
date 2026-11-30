// Diagnostic counters for the frame-hitch log (cvar gpu_hitch_log_ms). Reset at every guest swap.
// Header-only on purpose (the kernel's file I/O counts into it too). In a shared-library build each
// module gets its own copy, so the file read / open columns only fill in when the runtime is linked
// statically; the GPU columns always do.
#pragma once

#include <atomic>
#include <chrono>
#include <cstdint>

namespace rex::graphics::hitch {

struct Stats {
  std::atomic<uint32_t> pipelines_new{0};
  std::atomic<uint64_t> pipeline_sync_us{
      0};  // created on the GPU thread / awaited at submission end
  std::atomic<uint32_t> shaders_translated{0};
  std::atomic<uint64_t> shader_translate_us{0};
  std::atomic<uint32_t> textures_loaded{0};
  std::atomic<uint64_t> texture_load_us{0};
  std::atomic<uint32_t> textures_created{0};
  std::atomic<uint64_t> texture_create_us{0};
  std::atomic<uint64_t> gpu_idle_us{0};  // GPU thread waiting for guest commands
  std::atomic<uint64_t> swap_us{0};      // inside IssueSwap (present, vsync pacing)
  std::atomic<uint32_t> file_reads{0};
  std::atomic<uint64_t> file_read_us{0};
  std::atomic<uint64_t> file_read_bytes{0};
  std::atomic<uint32_t> readback_sync{0};  // synchronous memexport readbacks (GPU drained)
  std::atomic<uint64_t> readback_sync_us{0};
  std::atomic<uint64_t> readback_sync_bytes{0};
  std::atomic<uint32_t> readback_fast{0};
  std::atomic<uint32_t> file_opens{0};
  std::atomic<uint64_t> file_open_us{0};
};

inline Stats g_stats;

class ScopedUs {
 public:
  explicit ScopedUs(std::atomic<uint64_t>& target)
      : target_(target), start_(std::chrono::steady_clock::now()) {}
  ~ScopedUs() {
    target_.fetch_add(std::chrono::duration_cast<std::chrono::microseconds>(
                          std::chrono::steady_clock::now() - start_)
                          .count(),
                      std::memory_order_relaxed);
  }

 private:
  std::atomic<uint64_t>& target_;
  std::chrono::steady_clock::time_point start_;
};

}  // namespace rex::graphics::hitch
