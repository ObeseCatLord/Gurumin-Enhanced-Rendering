// Linux: with simulated monado-service running, build and run with Khronos hello_xr:
// g++ -std=c++17 -fPIC -shared tests/monado_smoke.cpp -o /tmp/vr-smoke.so -ldl
// LD_PRELOAD=/tmp/vr-smoke.so hello_xr -g Vulkan2
// Exercises real OpenXR view data and projection + quad submission. The quad
// borrows hello_xr's left image. This does not load the Windows game or host.
#include "../src/vr_math.hpp"
#include <openxr/openxr.h>
#include <dlfcn.h>
#include <cassert>
#include <cstdio>
#include <cstdlib>

extern "C" XrResult xrEndFrame(XrSession session, const XrFrameEndInfo *frame) {
  using namespace gurumin::vr;
  static auto submit = reinterpret_cast<PFN_xrEndFrame>(dlsym(RTLD_NEXT, "xrEndFrame"));
  static unsigned count;
  if (!frame->layerCount || frame->layers[0]->type != XR_TYPE_COMPOSITION_LAYER_PROJECTION)
    return submit(session, frame);
  auto &layer = *reinterpret_cast<const XrCompositionLayerProjection *>(frame->layers[0]);
  assert(layer.viewCount == 2);
  Pose eyes[2];
  Rig rig;
  rig.config.diorama = count % 3 == 1;
  rig.config.firstPerson = count % 3 == 2;
  rig.resetFraming();
  for (unsigned i = 0; i < 2; ++i) {
    const auto &p = layer.views[i].pose;
    const auto &q = p.orientation;
    eyes[i] = {{q.x, q.y, q.z, q.w}, {p.position.x, p.position.y, p.position.z}};
    assert(finite(eyes[i]));
  }
  auto delta = eyes[1].p - eyes[0].p;
  float ipd = std::sqrt(dot(delta, delta));
  assert(ipd > .04f && ipd < .09f);
  rig.recenter({eyes[0].q, (eyes[0].p + eyes[1].p) * .5f});
  for (unsigned i = 0; i < 2; ++i) {
    const auto &f = layer.views[i].fov;
    float view[16], proj[16], vp[16];
    rig.eyeView(eyes[i], view);
    assert(projection({f.angleLeft, f.angleRight, f.angleUp, f.angleDown}, 1.001f, -1, proj));
    multiply(view, proj, vp);
    for (float value : vp) assert(std::isfinite(value));
  }
  XrCompositionLayerQuad hud{XR_TYPE_COMPOSITION_LAYER_QUAD};
  hud.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
  hud.space = layer.space;
  hud.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
  hud.pose.orientation.w = 1;
  hud.pose.position.z = -1.4f;
  hud.size = {1.2f, .9f};
  hud.subImage = layer.views[0].subImage;
  const XrCompositionLayerBaseHeader *layers[] = {
      frame->layers[0], reinterpret_cast<const XrCompositionLayerBaseHeader *>(&hud)};
  auto info = *frame;
  info.layers = layers;
  info.layerCount = 2;
  XrResult result = submit(session, &info);
  assert(result == XR_SUCCESS);
  if (++count == 30) {
    std::fprintf(stderr, "PASS: 30 stereo + HUD submissions, three rig modes, IPD %.1f mm\n", ipd*1000);
    auto stop = reinterpret_cast<PFN_xrRequestExitSession>(dlsym(RTLD_NEXT, "xrRequestExitSession"));
    assert(stop && stop(session) == XR_SUCCESS);
  }
  return result;
}
