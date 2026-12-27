// banjo-nx (package 27c): QueueKickFlush. See banjo_renut_checks.h.
#include "renut_engine/gpu/banjo_renut_checks.h"

#include "renut_engine/gpu/backend/render_thread.h"
#include "renut_engine/gpu/render/draw.h"
#include "renut_engine/gpu/render/textures.h"
#include "renut_engine/gpu/backend/video.h"

namespace banjo::renut_gpu::checks {

void QueueKickFlush() {
  // sasrt-nx (2026-12-02, sasrt_renut_kick_stream_copies): the dynamic vertex streams of the draws since the last kick,
  // copied now on the game thread (before the fence lets it write the next frame's); the flush converts from them.
  auto copies = ::renut::gpu::SasrtTakeKickCopies();
  ::renut::gpu::render_thread::Queue([copies = std::move(copies)]() mutable {
    if (copies)
      ::renut::gpu::SasrtSetKickCopies(std::move(copies));
    ::renut::gpu::FlushVertexFillsLocked();
    // PES18-NX (2026-12-19, pes18_kick_texture_copies): the deferred texture fills read the kick's copies too, so the
    // copies go after them (nothing else reads them: without the key the texture fills take nothing from them).
    ::renut::gpu::FlushTextureFillsLocked();
    ::renut::gpu::SasrtSetKickCopies(nullptr);
    ::renut::gpu::Video::KickLocked();  // banjo-nx (2026-10-19): the ring cleaner and the kick submits
  });
}

}  // namespace banjo::renut_gpu::checks
