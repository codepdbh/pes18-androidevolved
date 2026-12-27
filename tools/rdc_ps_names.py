# PES18-NX (2026-12-19): each draw's pixel and vertex shader as the capture names them (resource name, entry point,
# debug file names) plus a hash of the shader bytes, to tie a capture's draws to the package's shader hashes (DKSH
# registers by draw). Run inside qrenderdoc via tools/rdc_run.ps1; RDC_IN, RDC_OUT (ps_names.txt), RDC_EVENTS "a-b".
import hashlib
import os
import renderdoc as rd

IN = os.environ.get("RDC_IN")
OUT = os.environ.get("RDC_OUT")
EVENTS = os.environ.get("RDC_EVENTS", "")
log = open(os.path.join(OUT, "ps_names.txt"), "w")


def flatten(actions, out):
    for a in actions:
        out.append(a)
        flatten(a.children, out)
    return out


def describe(refl, names):
    if refl is None:
        return "-"
    files = ",".join(f.filename for f in refl.debugInfo.files)[:120] if refl.debugInfo else ""
    return "%s entry=%s files=%s sha=%s" % (names.get(refl.resourceId, "?"), refl.entryPoint, files,
                                            hashlib.sha1(bytes(refl.rawBytes)).hexdigest()[:16])


try:
    first, last = (0, 1 << 30)
    if EVENTS:
        first, last = [int(v) for v in EVENTS.split("-")]
    cap = rd.OpenCaptureFile()
    if cap.OpenFile(IN, "", None) != rd.ResultCode.Succeeded:
        raise RuntimeError("open file")
    result = cap.OpenCapture(rd.ReplayOptions(), None)
    status, controller = result if isinstance(result, tuple) else (rd.ResultCode.Succeeded, result)
    names = {r.resourceId: r.name for r in controller.GetResources()}
    log.write("api %s\n" % controller.GetAPIProperties().pipelineType)
    for a in flatten(controller.GetRootActions(), []):
        if not (a.flags & rd.ActionFlags.Drawcall) or a.eventId < first or a.eventId > last:
            continue
        controller.SetFrameEvent(a.eventId, True)
        st = controller.GetPipelineState()
        log.write("event %d verts %d ps %s | vs %s\n" % (a.eventId, a.numIndices,
                                                        describe(st.GetShaderReflection(rd.ShaderStage.Pixel), names),
                                                        describe(st.GetShaderReflection(rd.ShaderStage.Vertex), names)))
        log.flush()
    controller.Shutdown()
    cap.Shutdown()
except Exception as e:
    log.write("error %r\n" % (e,))
log.write("done\n")
log.close()
os._exit(0)
