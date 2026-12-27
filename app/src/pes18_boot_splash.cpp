// PES18-NX (2026-12-22): the boot splash (pes18_boot_splash.h). The still layers are the user's page's own drawing (tools/bootsplash/export.py,
// app/bootsplash/*.png at 1.5 times 1280x720); what moves is drawn here with the page's times and curves, in its 1280x720 coordinates.
#include "pes18_boot_splash.h"

#include "pes18_prompts.h"
#line 5  // pgo_keep_lines
#include "pes18_splash_sound.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include <rex/audio/audio_system.h>
#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/image_decode.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/ui_drawer.h>

REXCVAR_DEFINE_BOOL(pes18_boot_splash, false, "PES18",
                    "The boot splash with the legal notice (8 s) while the game loads; the game's own opening starts after it. Read at "
                    "start")
    .lifecycle(rex::cvar::Lifecycle::kInitOnly);
REXCVAR_DEFINE_DOUBLE(pes18_boot_splash_volume, 2.0, "PES18", "The boot splash's sound (0: none; 1: the page's own level, which is low)");
REXCVAR_DEFINE_INT32(pes18_boot_splash_hold_draws, 0, "PES18",
                     "The boot splash holds the game at the first frame with at least this many draws, its first picture (0: the "
                     "built-in rule)");
REXCVAR_DEFINE_INT32(pes18_diag_boot_frames, 0, "PES18", "Diagnostic: the draws and the time of this many first frames, to the log");

namespace renut::gpu {
std::string OverlayDiag();  // overlay/overlay_drawer.cpp: the presents that drew the overlay
}

namespace {

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wc23-extensions"
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wpedantic"
#endif
constexpr unsigned char kPng_bezel[] = {
#embed "../bootsplash/bezel.png"
};
constexpr unsigned char kPng_glass[] = {
#embed "../bootsplash/glass.png"
};
constexpr unsigned char kPng_intro[] = {
#embed "../bootsplash/intro.png"
};
constexpr unsigned char kPng_creator[] = {
#embed "../bootsplash/creator.png"
};
constexpr unsigned char kPng_legal[] = {
#embed "../bootsplash/legal.png"
};
constexpr unsigned char kPng_osd2[] = {
#embed "../bootsplash/osd2.png"
};
constexpr unsigned char kPng_osd3[] = {
#embed "../bootsplash/osd3.png"
};
constexpr unsigned char kPng_osd4[] = {
#embed "../bootsplash/osd4.png"
};
constexpr unsigned char kPng_bg2[] = {
#embed "../bootsplash/bg2.png"
};
constexpr unsigned char kPng_bg3[] = {
#embed "../bootsplash/bg3.png"
};
constexpr unsigned char kPng_scan[] = {
#embed "../bootsplash/scan.png"
};
constexpr unsigned char kPng_grille[] = {
#embed "../bootsplash/grille.png"
};
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

enum Layer {
#define SPLASH_LAYER(name, x, y, w, h) k_##name,
#include "../bootsplash/layers.inc"
#undef SPLASH_LAYER
  kLayerCount
};
struct LayerInfo {
  const char* name;
  const unsigned char* png;
  size_t bytes;
  float x, y, w, h;  // in the page's coordinates
};
constexpr float kScale = 1.5f;
constexpr LayerInfo kLayers[kLayerCount] = {
#define SPLASH_LAYER(name, x, y, w, h) \
  {#name, kPng_##name, sizeof(kPng_##name), (x) / kScale, (y) / kScale, (w) / kScale, (h) / kScale},
#include "../bootsplash/layers.inc"
#undef SPLASH_LAYER
};

// The page's constants.
constexpr float kOutW = 1280.f, kOutH = 720.f, kTubeW = 896.f, kTubeH = 672.f, kTubeX = 192.f, kTubeY = 18.f;
constexpr float kOnEnd = 0.55f, kCh2End = 2.05f, kFlip1 = 2.40f, kCh3End = 4.00f, kFlip2 = 4.35f, kTotal = 8.00f;
constexpr float kFadeOut = 0.25f;  // to black at the end, before the game's first picture
constexpr float kPi = 3.14159265f;

float Norm(float t, float a, float b) { return std::clamp((t - a) / (b - a), 0.f, 1.f); }
float EaseOutCubic(float x) { return 1.f - (1.f - x) * (1.f - x) * (1.f - x); }
float EaseOutQuint(float x) { return 1.f - std::pow(1.f - x, 5.f); }
constexpr uint32_t Color(uint32_t r, uint32_t g, uint32_t b, uint32_t a) { return a << 24 | b << 16 | g << 8 | r; }
uint32_t Grey(float v, float alpha) {
  const uint32_t c = uint32_t(std::clamp(v, 0.f, 255.f));
  return Color(c, c, c, uint32_t(std::clamp(alpha, 0.f, 1.f) * 255.f + 0.5f));
}

// The game's thread and the splash. over: the game may show its pictures.
std::mutex g_mutex;
std::condition_variable g_cv;
bool g_over = true;                    // g_mutex; true while there is no splash
std::atomic<bool> g_playing{false};    // a splash exists and is not over
std::atomic<bool> g_held{false};       // the game waits for it

void EndHold() {
  {
    std::lock_guard lock(g_mutex);
    g_over = true;
  }
  g_playing.store(false, std::memory_order_release);
  g_cv.notify_all();
}

// Drawn with the renderer's immediate drawer (no Dear ImGui: on the PC the app's copy is not the one the overlay records), in the page's
// coordinates.
class BootSplash {
 public:
  explicit BootSplash(rex::ui::ImmediateDrawer* drawer) : drawer_(drawer) {
    {
      std::lock_guard lock(g_mutex);
      g_over = false;
    }
    g_playing.store(true, std::memory_order_release);
  }
  ~BootSplash() { EndHold(); }

  bool done() const { return done_; }

  // The UI thread, once an overlay frame.
  void Draw(rex::ui::UIDrawContext& ui, uint32_t width, uint32_t height) {
    if (!loaded_ && !Load()) {  // never in the game's way
      done_ = true;
      EndHold();
      return;
    }
    // The page's clock: a slow image is at most 0.05 s of it, so nothing of the notice is skipped while the console is busy.
    const auto now = std::chrono::steady_clock::now();
    if (last_ != std::chrono::steady_clock::time_point{})
      time_ += std::min(std::chrono::duration<float>(now - last_).count(), 0.05f);
    else
      REXLOG_INFO("[pes18 splash] first image");
    last_ = now;
    if (sounds_ < kSounds.size() && time_ >= kSounds[sounds_].at) {
      const float volume = float(REXCVAR_GET(pes18_boot_splash_volume));
      Play(kSounds[sounds_++].flip ? pes18::SplashFlip(volume) : pes18::SplashPowerOn(volume));
    }
    if (time_ >= kTotal + kFadeOut) {
      REXLOG_INFO("[pes18 splash] over; the game {}; the overlay {}", g_held.load() ? "goes on" : "was not waiting yet",
                  renut::gpu::OverlayDiag());
      done_ = true;
      EndHold();
      for (auto& t : textures_) t.reset();  // the recorded frames keep what they still draw
      for (auto& t : noise_) t.reset();
      return;
    }
    // The whole screen, with the 1280x720 picture in its middle.
    const float w = std::max(kOutW, kOutH * float(width) / float(height)), h = std::max(kOutH, kOutW * float(height) / float(width));
    origin_x_ = (w - kOutW) * 0.5f, origin_y_ = (h - kOutH) * 0.5f;
    vertices_.clear(), indices_.clear(), draws_.clear();
    clip_ = {-origin_x_, -origin_y_, w, h};
    const Box screen = clip_;
    Rect(screen.x, screen.y, w, h, Color(4, 5, 7, 255));
    Tube(std::min(time_, kTotal));
    clip_ = screen;
    Image(k_bezel, 0.f, 0.f, 1.f);
    if (time_ > kTotal)
      Rect(screen.x, screen.y, w, h, Grey(0, Norm(time_, kTotal, kTotal + kFadeOut * 0.8f)));
    drawer_->Begin(ui, w, h);
    rex::ui::ImmediateDrawBatch batch;
    batch.vertices = vertices_.data();
    batch.vertex_count = int(vertices_.size());
    batch.indices = indices_.data();
    batch.index_count = int(indices_.size());
    drawer_->BeginDrawBatch(batch);
    for (const rex::ui::ImmediateDraw& d : draws_) drawer_->Draw(d);
    drawer_->EndDrawBatch();
    drawer_->End();
  }

 private:
  // The page's sounds, through the game's audio output: opened here, before the game's own, and shared with it.
  struct Sound {
    float at;
    bool flip;
  };
  static constexpr std::array<Sound, 3> kSounds = {{{0.01f, false}, {kCh2End, true}, {kCh3End, true}}};
  static void Play(std::vector<float> clip) {
    auto* const kernel = REX_KERNEL_STATE();
    auto* const audio = kernel ? static_cast<rex::audio::AudioSystem*>(kernel->emulator()->audio_system()) : nullptr;
    if (audio && REXCVAR_GET(pes18_boot_splash_volume) > 0.0)
      audio->PlayHostClip(std::move(clip));
  }

  bool Load() {
    Play({});  // opens the output while the pictures are made
    rex::ui::ImmediateDrawer* const drawer = drawer_;
    const auto from = std::chrono::steady_clock::now();
    for (int i = 0; i < kLayerCount; ++i) {
      int w = 0, h = 0;
      const std::vector<uint8_t> px = rex::ui::DecodeImageRGBA(kLayers[i].png, kLayers[i].bytes, w, h);
      if (!px.empty())
        textures_[i] = drawer->CreateTexture(uint32_t(w), uint32_t(h), rex::ui::ImmediateTextureFilter::kLinear, false, px.data());
      if (!textures_[i]) {
        REXLOG_WARN("[pes18 splash] the layer {} could not be made: no splash", kLayers[i].name);
        return false;
      }
    }
    // The snow: the page fills 320x240 anew 30 times a second; here some images made once, each shown in four orientations.
    std::vector<uint32_t> snow(320 * 240);
    uint32_t seed = 0x9E3779B9u;
    auto random = [&seed] {  // xorshift, 0 to 1
      seed ^= seed << 13, seed ^= seed >> 17, seed ^= seed << 5;
      return float(seed >> 8) / float(1u << 24);
    };
    for (auto& t : noise_) {
      for (uint32_t& p : snow) {
        const float r = random();
        const uint32_t v = r > 0.86f ? 215u + uint32_t(random() * 40.f) : r < 0.24f ? uint32_t(random() * 26.f) : 38u + uint32_t(random() * 145.f);
        p = 0xFF000000u | v << 16 | v << 8 | v;
      }
      t = drawer->CreateTexture(320, 240, rex::ui::ImmediateTextureFilter::kNearest, false, reinterpret_cast<const uint8_t*>(snow.data()));
      if (!t)
        return false;
    }
    // A round glow for the switch-on dot.
    std::vector<uint32_t> glow(64 * 64);
    for (int y = 0; y < 64; ++y)
      for (int x = 0; x < 64; ++x) {
        const float dx = (x - 31.5f) / 32.f, dy = (y - 31.5f) / 32.f, d = std::sqrt(dx * dx + dy * dy);
        const float a = d >= 1.f ? 0.f : std::exp(-d * d * 4.5f) * (1.f - d);
        glow[y * 64 + x] = uint32_t(a * 255.f) << 24 | 0x00F0E8E2u;
      }
    glow_ = drawer->CreateTexture(64, 64, rex::ui::ImmediateTextureFilter::kLinear, false, reinterpret_cast<const uint8_t*>(glow.data()));
    loaded_ = glow_ != nullptr;
    REXLOG_INFO("[pes18 splash] {} layers made in {:.0f} ms", int(kLayerCount),
                std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count());
    return loaded_;
  }

  struct Box {
    float x, y, w, h;
  };
  // A quad with a colour for its top and one for its bottom.
  void Quad(rex::ui::ImmediateTexture* t, float x, float y, float w, float h, float u0, float v0, float u1, float v1, uint32_t top,
            uint32_t bottom) {
    if (w <= 0.f || h <= 0.f || !((top | bottom) >> 24))
      return;
    const uint16_t first = Vertices(t);
    vertices_.push_back({x + origin_x_, y + origin_y_, u0, v0, top});
    vertices_.push_back({x + w + origin_x_, y + origin_y_, u1, v0, top});
    vertices_.push_back({x + w + origin_x_, y + h + origin_y_, u1, v1, bottom});
    vertices_.push_back({x + origin_x_, y + h + origin_y_, u0, v1, bottom});
    for (const int k : {0, 1, 2, 0, 2, 3}) indices_.push_back(uint16_t(first + k));
    draws_.back().count += 6;
  }
  // The draw to add to: the last one with the same texture and clip, or a new one. Its next vertex's number.
  uint16_t Vertices(rex::ui::ImmediateTexture* t) {
    const float left = clip_.x + origin_x_, top = clip_.y + origin_y_, right = left + clip_.w, bottom = top + clip_.h;
    if (draws_.empty() || draws_.back().texture != t || draws_.back().scissor_left != left || draws_.back().scissor_top != top ||
        draws_.back().scissor_right != right || draws_.back().scissor_bottom != bottom) {
      rex::ui::ImmediateDraw d;
      d.primitive_type = rex::ui::ImmediatePrimitiveType::kTriangles;
      d.count = 0;
      d.index_offset = int(indices_.size());
      d.texture = t;
      d.scissor = true;
      d.scissor_left = left, d.scissor_top = top, d.scissor_right = right, d.scissor_bottom = bottom;
      draws_.push_back(d);
    }
    return uint16_t(vertices_.size());
  }
  void Rect(float x, float y, float w, float h, uint32_t color) { Quad(nullptr, x, y, w, h, 0, 0, 0, 0, color, color); }
  void Gradient(float x, float y, float w, float h, uint32_t top, uint32_t bottom) { Quad(nullptr, x, y, w, h, 0, 0, 0, 0, top, bottom); }
  void Disc(float cx, float cy, float r, uint32_t color) {
    constexpr int kSides = 40;
    const uint16_t first = Vertices(nullptr);
    vertices_.push_back({cx + origin_x_, cy + origin_y_, 0, 0, color});
    for (int i = 0; i < kSides; ++i) {
      const float a = 2.f * kPi * float(i) / kSides;
      vertices_.push_back({cx + r * std::cos(a) + origin_x_, cy + r * std::sin(a) + origin_y_, 0, 0, color});
      for (const int k : {0, i + 1, (i + 1) % kSides + 1}) indices_.push_back(uint16_t(first + k));
    }
    draws_.back().count += 3 * kSides;
  }
  void Texture(rex::ui::ImmediateTexture* t, float x, float y, float w, float h, float alpha, float u0 = 0.f, float v0 = 0.f,
               float u1 = 1.f, float v1 = 1.f) {
    Quad(t, x, y, w, h, u0, v0, u1, v1, Grey(255, alpha), Grey(255, alpha));
  }
  // A layer at its own place, from (x, y): the tube's corner or the screen's. zoom: about the tube's middle.
  void Image(int layer, float x, float y, float alpha, float zoom = 1.f) {
    const LayerInfo& l = kLayers[layer];
    const float cx = kTubeW * 0.5f, cy = kTubeH * 0.5f;
    Texture(textures_[layer].get(), x + cx + (l.x - cx) * zoom, y + cy + (l.y - cy) * zoom, l.w * zoom, l.h * zoom, alpha);
  }

  // The page's drawSnow: the snow, and the rolling bar (rolling >= 0), all at alpha.
  void Snow(float x, float alpha, float rolling) {
    const int frame = int(time_ * 30.f);
    const uint32_t mix = uint32_t(frame) * 2654435761u;
    const float u0 = (mix >> 30) & 1 ? 1.f : 0.f, v0 = (mix >> 29) & 1 ? 1.f : 0.f;
    Texture(noise_[size_t(frame) % noise_.size()].get(), x, kTubeY, kTubeW, kTubeH, alpha, u0, v0, 1.f - u0, 1.f - v0);
    if (rolling < 0.f)
      return;
    const float by = kTubeY + std::floor(rolling * (kTubeH + 120.f)) - 60.f;
    const struct { float at; uint32_t color; } stops[] = {{0.f, Grey(0, 0)}, {0.45f, Grey(0, 0.72f * alpha)}, {0.5f, Grey(255, 0.22f * alpha)},
                                                     {0.55f, Grey(0, 0.72f * alpha)}, {1.f, Grey(0, 0)}};
    for (int i = 0; i < 4; ++i) {
      Gradient(x, by - 42.f + 84.f * stops[i].at, kTubeW, 84.f * (stops[i + 1].at - stops[i].at), stops[i].color, stops[i + 1].color);
    }
  }
  void Osd(int layer, float x, float t, float hold) {
    if (t >= 0.f && t <= hold)
      Image(layer, x, kTubeY, std::min(t < 0.05f ? t / 0.05f : 1.f, t > hold - 0.22f ? (hold - t) / 0.22f : 1.f));
  }

  void Tube(float t) {
    const bool flip = (t >= kCh2End && t < kFlip1) || (t >= kCh3End && t < kFlip2);
    // The picture jumps sideways in a flip (the page: up to 6 to each side, at random).
    const uint32_t mix = uint32_t(int(time_ * 60.f) + 7) * 2654435761u;
    const float x = kTubeX + (flip ? (float(mix >> 16) / 65535.f - 0.5f) * 12.f : 0.f);
    clip_ = {kTubeX, kTubeY, kTubeW, kTubeH};
    Rect(kTubeX, kTubeY, kTubeW, kTubeH, flip ? Color(9, 10, 13, 255) : Color(0, 0, 0, 255));
    if (t < kOnEnd)
      PowerOn(t);
    else if (t < kCh2End)
      Channel(k_bg2, k_intro, k_osd2, t - kOnEnd, 0.16f, 0.30f, EaseOutCubic(Norm(t - kOnEnd, 0.08f, 0.42f)) * (1.f - Norm(t, kCh2End - 0.22f, kCh2End)), 1.f, 1.25f);
    else if (t >= kFlip1 && t < kCh3End)
      Channel(k_bg3, k_creator, k_osd3, t - kFlip1, 0.14f, 0.26f, EaseOutCubic(Norm(t - kFlip1, 0.08f, 0.38f)) * (1.f - Norm(t, kCh3End - 0.22f, kCh3End)),
              0.98f + 0.02f * EaseOutCubic(Norm(t - kFlip1, 0.08f, 0.65f)), 1.30f);
    else if (t >= kFlip2)
      Legal(t);
    else {
      const float p = t < kFlip1 ? Norm(t, kCh2End, kFlip1) : Norm(t, kCh3End, kFlip2), s = std::sin(p * kPi);
      Snow(x, 0.78f + s * 0.22f, p * 1.45f);
      Rect(kTubeX, kTubeY, kTubeW, kTubeH, Grey(255, s * s * s * s * 0.24f));
    }
    // The tube's glass over it: scanlines and grille (weaker on the notice, for reading), then the sheen and the vignette.
    const bool legal = t >= kFlip2;
    Texture(textures_[k_scan].get(), kTubeX, kTubeY, kTubeW, kTubeH, legal ? 0.08f : flip ? 0.22f : 0.16f);
    Texture(textures_[k_grille].get(), kTubeX, kTubeY, kTubeW, kTubeH, legal ? 0.01f : 0.025f);
    Image(k_glass, kTubeX, kTubeY, 1.f);
  }

  // The dot, the line, the picture opening on snow.
  void PowerOn(float t) {
    const float cx = kTubeX + kTubeW * 0.5f, cy = kTubeY + kTubeH * 0.5f;
    if (t < 0.12f) {
      const float r = 3.f + EaseOutCubic(Norm(t, 0.f, 0.12f)) * 6.f, g = r + 24.f;
      Texture(glow_.get(), cx - g, cy - g, 2.f * g, 2.f * g, 1.f);
      Disc(cx, cy, r, 0xFFFFFFFFu);
    } else if (t < 0.32f) {
      const float p = EaseOutQuint(Norm(t, 0.12f, 0.32f)), w = std::max(16.f, kTubeW * p), h = 3.f + (1.f - p) * 5.f;
      const uint32_t glow_in = Color(225, 213, 203, 120), glow_out = Color(225, 213, 203, 0);
      Gradient(cx - w / 2, cy - h / 2 - 16.f, w, 16.f, glow_out, glow_in);
      Gradient(cx - w / 2, cy + h / 2, w, 16.f, glow_in, glow_out);
      Rect(cx - w / 2, cy - h / 2, w, h, 0xFFFFFFFFu);
    } else {
      const float p = Norm(t, 0.32f, kOnEnd), open = std::max(6.f, kTubeH * EaseOutCubic(p)), top = kTubeY + (kTubeH - open) / 2;
      const Box tube = clip_;
      clip_ = {kTubeX, top, kTubeW, open};
      Snow(kTubeX, 0.88f, p);
      Rect(kTubeX, top, kTubeW, open, Grey(255, (1.f - Norm(t, 0.32f, 0.44f)) * 0.45f));
      clip_ = tube;
    }
  }

  void Channel(int bg, int text, int osd, float t, float snow_for, float snow, float alpha, float zoom, float osd_hold) {
    Texture(textures_[bg].get(), kTubeX, kTubeY, kTubeW, kTubeH, 1.f);
    if (t < snow_for)
      Snow(kTubeX, (1.f - t / snow_for) * snow, -1.f);
    Image(text, kTubeX, kTubeY, alpha, zoom);
    Osd(osd, kTubeX, t, osd_hold);
  }

  void Legal(float t) {
    const float local = t - kFlip2, alpha = EaseOutCubic(Norm(local, 0.04f, 0.22f)) * (1.f - Norm(t, kTotal - 0.16f, kTotal));
    Rect(kTubeX, kTubeY, kTubeW, kTubeH, Color(7, 8, 11, 255));
    Image(k_legal, kTubeX, kTubeY, alpha);
    const float y = kTubeY + kTubeH - 22.f, p = std::clamp(local / (kTotal - kFlip2), 0.f, 1.f);
    Rect(kTubeX + 48.f, y, kTubeW - 96.f, 4.f, Grey(255, 0.12f * alpha));
    Rect(kTubeX + 48.f, y, (kTubeW - 96.f) * p, 4.f, Color(250, 204, 21, int(alpha * 255.f)));
    Osd(k_osd4, kTubeX, local, 1.35f);
  }

  rex::ui::ImmediateDrawer* drawer_;
  std::array<std::unique_ptr<rex::ui::ImmediateTexture>, kLayerCount> textures_;
  std::array<std::unique_ptr<rex::ui::ImmediateTexture>, 6> noise_;
  std::unique_ptr<rex::ui::ImmediateTexture> glow_;
  std::chrono::steady_clock::time_point last_{};
  size_t sounds_ = 0;  // of kSounds, played
  float time_ = 0.f, origin_x_ = 0.f, origin_y_ = 0.f;
  Box clip_{};
  std::vector<rex::ui::ImmediateVertex> vertices_;
  std::vector<uint16_t> indices_;
  std::vector<rex::ui::ImmediateDraw> draws_;
  bool loaded_ = false, done_ = false;
};

std::unique_ptr<BootSplash> g_splash;  // the UI thread's

}  // namespace

namespace pes18 {

void BootSplashStart(rex::ui::ImmediateDrawer* drawer) {
  if (REXCVAR_GET(pes18_boot_splash) && drawer && !g_splash)
    g_splash = std::make_unique<BootSplash>(drawer);
}

void BootSplashStop() { g_splash.reset(); }

bool BootSplashDraw(rex::ui::UIDrawContext& ui, uint32_t width, uint32_t height) {
  if (!g_splash)
    return false;
  g_splash->Draw(ui, width, height);
  if (!g_splash->done())
    return true;
  g_splash.reset();
  return false;
}

void BootSplashSwap() {
  const uint32_t draws = g_game_draws.exchange(0, std::memory_order_relaxed);
  static uint32_t frame = 0;
  static const auto t0 = std::chrono::steady_clock::now();
  if (const int32_t diag = REXCVAR_GET(pes18_diag_boot_frames); int32_t(frame) < diag) [[unlikely]]
    REXLOG_INFO("[pes18 splash] frame {} at {:.3f} s: {} draws", frame,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(), draws);
  ++frame;
  if (!g_playing.load(std::memory_order_acquire)) [[likely]]
    return;
  // What the game draws from its start: 1 a frame at first, 5 with the loading sign, 4 while it is black (563 frames on the PC, 40 on the
  // Switch), and 5 from the first frame of the KONAMI logo's white, then 6. So: more draws after some frames of the same few. Too early
  // only holds the black a little longer.
  static uint32_t few = 0, same = 0;
  const int32_t asked = REXCVAR_GET(pes18_boot_splash_hold_draws);
  const bool picture = asked > 0 ? draws >= uint32_t(asked) : same >= 8 && draws > few;
  same = draws >= 2 && draws == few ? same + 1 : 0;
  few = draws;
  if (!picture)
    return;
  // The game's first picture is on its way: wait here. Its other threads (the loading) go on.
  g_held.store(true);
  const auto from = std::chrono::steady_clock::now();
  {
    std::unique_lock lock(g_mutex);
    g_cv.wait_for(lock, std::chrono::seconds(20), [] { return g_over; });
  }
  pes18::PromptStyleWait();  // PES18-NX (2026-12-26): the first start's question, over the black
#line 478  // pgo_keep_lines
  REXLOG_INFO("[pes18 splash] the game waited {:.2f} s at frame {} ({} draws)",
              std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count(), frame, draws);
}

}  // namespace pes18
