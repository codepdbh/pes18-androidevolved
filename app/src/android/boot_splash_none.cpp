// Android: sin la pantalla inicial de la version de Switch (app/src/pes18_boot_splash.cpp, con sus imagenes incrustadas).
#include "pes18_boot_splash.h"

namespace pes18 {
void BootSplashStart(rex::ui::ImmediateDrawer *) {}
void BootSplashStop() {}
bool BootSplashDraw(rex::ui::UIDrawContext &, uint32_t, uint32_t) { return false; }
void BootSplashSwap() {}
}  // namespace pes18
