// PES18-NX (2026-12-22, the user's page tools/bootsplash/source.html): the channel-flip CRT boot splash with the legal notice.
//
// An 8 s sequence over the whole screen from the first image on: the tube switches on, CH 02 "This port is brought to you by", CH 03 the
// creator, CH 04 the legal notice. The game loads under it. Its first picture (the KONAMI logo) waits: the game's thread is held at that
// frame until the splash is over (the overlay is presented all the same), so the game's own opening is seen whole.
#pragma once

#include <atomic>
#include <cstdint>

namespace rex::ui {
class ImmediateDrawer;
class UIDrawContext;
}  // namespace rex::ui

namespace pes18 {

// The UI thread. Start: when pes18_boot_splash is on, the splash plays from the next overlay frame. Stop: the app closes.
void BootSplashStart(rex::ui::ImmediateDrawer* drawer);
void BootSplashStop();
// An overlay frame of width x height pixels (gpu/overlay/app_integration.cpp): true when the splash drew it, over everything else.
bool BootSplashDraw(rex::ui::UIDrawContext& ui, uint32_t width, uint32_t height);

// The draws the game asked for (d3d/hooks/draw.cpp), the same on the PC and the Switch. (The renderer's own count, used until v0.92.0,
// stays 0 on the Switch.)
inline std::atomic<uint32_t> g_game_draws{0};
inline void CountGameDraw() { g_game_draws.store(g_game_draws.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed); }
// The game's thread, at each D3DDevice_Swap: the frame that ends has its draws in g_game_draws.
void BootSplashSwap();

}  // namespace pes18
