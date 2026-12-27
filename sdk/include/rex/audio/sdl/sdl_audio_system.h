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

#include <rex/audio/audio_system.h>

#include <mutex>

struct SDL_AudioStream;

#line 16  // pgo_keep_lines
namespace rex::audio::sdl {

class SDLAudioSystem : public AudioSystem {
 public:
  explicit SDLAudioSystem(runtime::FunctionDispatcher* function_dispatcher);
  ~SDLAudioSystem() override;

  static bool IsAvailable() { return true; }

  static std::unique_ptr<AudioSystem> Create(runtime::FunctionDispatcher* function_dispatcher);

  X_STATUS CreateDriver(size_t index, rex::thread::Semaphore* semaphore,
                        AudioDriver** out_driver) override;
  void DestroyDriver(AudioDriver* driver) override;
  void PlayHostClip(std::vector<float> stereo) override;  // PES18-NX (2026-12-23)
#line 30  // pgo_keep_lines

 protected:
  void Initialize() override;

 private:
  std::mutex sdl_mutex_;                     // PES18-NX (2026-12-23): SDL's audio opened and closed by one thread at a time
  SDL_AudioStream* clip_stream_ = nullptr;  // the host clips' own stream (SDL mixes it with the game's)
#line 33  // pgo_keep_lines
};

}  // namespace rex::audio::sdl
