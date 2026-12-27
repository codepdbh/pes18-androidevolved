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

#include <rex/audio/flags.h>
#include <rex/audio/sdl/sdl_audio_driver.h>
#include <rex/audio/sdl/sdl_audio_system.h>
#include <rex/logging.h>

#include <SDL3/SDL.h>
#line 15  // pgo_keep_lines

namespace rex::audio::sdl {

std::unique_ptr<AudioSystem> SDLAudioSystem::Create(
    runtime::FunctionDispatcher* function_dispatcher) {
  return std::make_unique<SDLAudioSystem>(function_dispatcher);
}

SDLAudioSystem::SDLAudioSystem(runtime::FunctionDispatcher* function_dispatcher)
    : AudioSystem(function_dispatcher) {}

SDLAudioSystem::~SDLAudioSystem() {
  if (clip_stream_) {
    SDL_DestroyAudioStream(clip_stream_);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
  }
}

void SDLAudioSystem::PlayHostClip(std::vector<float> stereo) {
  std::lock_guard<std::mutex> guard(sdl_mutex_);
  if (!clip_stream_) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
    const SDL_AudioSpec spec{SDL_AUDIO_F32LE, 2, 48000};
    clip_stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (!clip_stream_) {
      REXLOG_WARN("host clip: no audio output: {}", SDL_GetError());
      SDL_QuitSubSystem(SDL_INIT_AUDIO);
      return;
    }
    SDL_ResumeAudioStreamDevice(clip_stream_);
  }
  if (!stereo.empty() && !REXCVAR_GET(audio_mute)) {
    SDL_PutAudioStreamData(clip_stream_, stereo.data(), int(stereo.size() * sizeof(float)));
    SDL_FlushAudioStream(clip_stream_);
  }
}
#line 27  // pgo_keep_lines

void SDLAudioSystem::Initialize() {
  AudioSystem::Initialize();
}

X_STATUS SDLAudioSystem::CreateDriver([[maybe_unused]] size_t index,
                                      rex::thread::Semaphore* semaphore, AudioDriver** out_driver) {
  assert_not_null(out_driver);
  std::lock_guard<std::mutex> guard(sdl_mutex_);
#line 35  // pgo_keep_lines
  auto driver = new SDLAudioDriver(memory_, semaphore);
  if (!driver->Initialize()) {
    driver->Shutdown();
    delete driver;
    return X_STATUS_UNSUCCESSFUL;
  }

  *out_driver = driver;
  return X_STATUS_SUCCESS;
}

void SDLAudioSystem::DestroyDriver(AudioDriver* driver) {
  assert_not_null(driver);
  auto sdldriver = dynamic_cast<SDLAudioDriver*>(driver);
  assert_not_null(sdldriver);
  std::lock_guard<std::mutex> guard(sdl_mutex_);
#line 50  // pgo_keep_lines
  sdldriver->Shutdown();
  delete sdldriver;
}

}  // namespace rex::audio::sdl
