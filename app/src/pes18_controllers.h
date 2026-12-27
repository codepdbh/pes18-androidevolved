// PES18-NX (2026-12-26): the game's side of the controller guide (NXCI 0.2.1-draft, app/src/nxci: its platform-independent rules).
// When a match is played, when the controller applet is asked for, and which screen of the game is shown.
#pragma once

#include <cstdint>

namespace pes18 {

// Every menu component of the game, each frame it runs (sub_82D9DDA0's hook); vtable: which class it is.
void ControllersComponentFrame(uint32_t component, uint32_t vtable);
// The match read its controllers' input (sub_82A8EC70's hook, once a frame).
void ControllersMatchBeat();
// Select Sides was made (front: the front end's, not the pause menu's Side Settings; online kinds: not front), and closed.
void ControllersSidesMade(uint32_t screen, bool front);
void ControllersSidesClosed(uint32_t screen);
// The settings menu's "Controllers" row.
void ControllersOpenApplet();

}  // namespace pes18
