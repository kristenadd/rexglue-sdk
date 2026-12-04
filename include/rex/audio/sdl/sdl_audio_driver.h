/**
 ******************************************************************************
 * Xenia : Xbox 360 Emulator Research Project                                 *
 ******************************************************************************
 * Copyright 2020 Ben Vanik. All rights reserved.                             *
 * Released under the BSD license - see LICENSE in the root for more details. *
 ******************************************************************************
 *
 * @modified    Tom Clay, 2026 - Adapted for ReXGlue runtime
 */

#pragma once

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <queue>
#include <stack>
#include <thread>

#include <rex/audio/audio_driver.h>
#include <rex/thread.h>

#include <SDL3/SDL.h>

namespace rex::audio::sdl {

class SDLAudioDriver : public AudioDriver {
 public:
  SDLAudioDriver(memory::Memory* memory, rex::thread::Semaphore* semaphore);
  ~SDLAudioDriver() override;

  bool Initialize();
  void SubmitFrame(uint32_t frame_ptr) override;
  void Shutdown();

 protected:
  static void SDLCallback(void* userdata, SDL_AudioStream* stream, int additional_amount,
                          int total_amount);

  void PacerMain();

  rex::thread::Semaphore* semaphore_ = nullptr;

  // The guest renders a frame each time the semaphore is released. SDL takes
  // audio in device-buffer bursts (1024 samples = 4 frames on macOS and iOS).
  // Released in those bursts, the guest rendered 4 frames back to back, and
  // Daytona USA's sound effects came out with whole 256-sample frames of
  // silence through them (about 30 in 13 s of menu sounds): distorted, the
  // voice samples drawn out. Frames the device took are counted here and
  // released one per 256-sample period by pacer_thread_, the rate the
  // console's audio hardware asked for them at; then there were none.
  std::atomic<uint32_t> pending_releases_{0};
  std::thread pacer_thread_;
  std::mutex pacer_mutex_;
  std::condition_variable pacer_cv_;
  bool pacer_running_ = false;

  SDL_AudioStream* sdl_stream_ = nullptr;
  bool sdl_initialized_ = false;
  uint8_t sdl_device_channels_ = 0;

  static const uint32_t frame_frequency_ = 48000;
  static const uint32_t frame_channels_ = 6;
  static const uint32_t channel_samples_ = 256;
  static const uint32_t frame_samples_ = frame_channels_ * channel_samples_;
  static const uint32_t frame_size_ = sizeof(float) * frame_samples_;
  std::queue<float*> frames_queued_ = {};
  std::stack<float*> frames_unused_ = {};
  std::mutex frames_mutex_ = {};
};

}  // namespace rex::audio::sdl
