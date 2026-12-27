// PES18-NX (2026-12-26): the Switch's button and controller pictures in place of the Xbox 360's, put into the game's files as it reads them.
#pragma once

#include <cstdint>

struct PPCContext;

namespace pes18 {

// Before the game starts: from then on its reads of dt11_x36.cpk are watched.
void PromptsInstall();
// No style was chosen yet (the first start on a console): the question is on, or will be after the boot splash.
bool PromptStylePending();
// The answer: "switch" or "game".
void PromptStyleChosen(const char* style);
// A thread of the game waits here for the answer (at once when there is one).
void PromptStyleWait();
// The match's prompts name the buttons by place (player 1's match buttons are turned): the game's table from its commands to its pictures.
void PromptsMatchByPlace(uint8_t* base, bool by_place);
// Each frame, on the game's own thread: its texts, when more were loaded ("PRESS START", "Xbox 360 Controller").
void PromptsTextsFrame(PPCContext& ctx, uint8_t* base);

}  // namespace pes18
