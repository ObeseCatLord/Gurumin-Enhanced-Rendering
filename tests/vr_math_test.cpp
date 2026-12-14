#include "../src/vr_math.hpp"
#include <cassert>
#include <cstdio>
using namespace gurumin::vr;
static bool near(float a, float b, float e = 1e-3f) { return std::abs(a - b) <= e; }
static void transform(const float *m, Vec3 v, float out[4]) {
  float in[4] = {v.x, v.y, v.z, 1};
  for (int col = 0; col < 4; ++col) {
    out[col] = 0;
    for (int k = 0; k < 4; ++k)
      out[col] += in[k] * m[k * 4 + col];
  }
}
static float det3(const float *m) {
  return m[0] * (m[5] * m[10] - m[6] * m[9]) - m[1] * (m[4] * m[10] - m[6] * m[8]) +
         m[2] * (m[4] * m[9] - m[5] * m[8]);
}
int main() {
  auto eyeSize = fitEye({1600, 1800}, 3072, {4096, 4096});
  assert(eyeSize.width == 1600 && eyeSize.height == 1800);
  eyeSize = fitEye({896, 1007}, 3072, {4096, 4096});
  assert(eyeSize.width == 896 && eyeSize.height == 1006);
  eyeSize = fitEye({3200, 3600}, 3072, {2000, 2600});
  assert(eyeSize.width == 2000 && eyeSize.height == 2250);
  eyeSize = fitEye({3600, 3600}, 3072, {4096, 4096});
  assert(eyeSize.width == 3072 && eyeSize.height == 3072);
  Rig rig;
  rig.resetFraming();
  rig.anchor = {1000, -500, 30};
  rig.yaw = 0.3f;
  Pose head{normalize(yawRotation(0.7f)), {0.3f, 1.6f, 0.2f}};
  rig.recenter(head);
  // The recentered head sits behind and above the anchor along rig forward.
  Vec3 eye = rig.worldPosition(head.p);
  float k = rig.unitsPerMeter();
  Vec3 forward{std::cos(rig.yaw), std::sin(rig.yaw), 0};
  Vec3 toAnchor = rig.anchor - eye;
  assert(near(toAnchor.z, -rig.config.lifeHeight * k, .05f));
  assert(near(dot(toAnchor, forward), rig.config.lifeDistance * k, .05f));
  assert(near(toAnchor.x * forward.y - toAnchor.y * forward.x, 0, .05f));

  // A point one metre straight ahead of the recentered head is centred at
  // view depth k; right and up map to positive view x and y.
  float view[16], proj[16], vp[16];
  rig.eyeView(head, view);
  assert(det3(view) < 0); // Same handedness reflection as Falcom's camera.
  float out[4];
  transform(view, eye + forward * k, out);
  assert(near(out[0], 0, .01f) && near(out[1], 0, .01f) && near(out[2], k, .01f));
  Vec3 right{std::sin(rig.yaw), -std::cos(rig.yaw), 0};
  transform(view, eye + forward * k + right * 10.f, out);
  assert(out[0] > 9.9f);
  transform(view, eye + forward * k + Vec3{0, 0, 10}, out);
  assert(out[1] > 9.9f);

  // Off-centre projection reaches NDC +-1 at the FOV edges.
  Fov fov{-0.9f, 0.7f, 0.8f, -0.85f};
  assert(projection(fov, 1.001f, -10.01f, proj));
  multiply(view, proj, vp);
  Vec3 edge = eye + forward * k + right * (k * std::tan(fov.right));
  transform(vp, edge, out);
  assert(near(out[0] / out[3], 1, 1e-3f) && out[3] > 0);
  edge = eye + forward * k + Vec3{0, 0, k * std::tan(fov.down)};
  transform(vp, edge, out);
  assert(near(out[1] / out[3], -1, 1e-3f));

  // A closer render near plane keeps the far plane (native 20 / 10000).
  {
    float n = 20, f = 10000, p10 = f / (f - n), p14 = -n * f / (f - n), o10, o14;
    assert(nearDepthTerms(p10, p14, 5, o10, o14));
    assert(near(-o14 / o10, 5, 1e-2f) && near(o14 / (1 - o10), f, 1.f));
    assert(nearDepthTerms(p10, p14, 50, o10, o14) && near(-o14 / o10, 20, 1e-2f));
    assert(!nearDepthTerms(1, 0, 5, o10, o14));
  }

  // Sphere against an eye frustum: a big object centred behind the eye but
  // reaching into view stays; one well outside does not.
  {
    float id[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}, p[16];
    Fov square{-0.7f, 0.7f, 0.7f, -0.7f};
    assert(projection(square, 10000.f / 9980, -20 * 10000.f / 9980, p));
    multiply(id, p, vp);
    const float ahead[3]{0, 0, 100}, behind[3]{3, 0, -1}, side[3]{300, 0, 100},
        far[3]{30, 0, -10};
    assert(sphereInFrustum(vp, ahead, 0));
    assert(sphereInFrustum(vp, behind, 5) && !sphereInFrustum(vp, behind, 0));
    assert(!sphereInFrustum(vp, side, 50) && sphereInFrustum(vp, side, 250));
    assert(!sphereInFrustum(vp, far, 5));
  }

  // Head turned 90 degrees left (OpenXR +yaw) gazes to the rig's left.
  Pose left{normalize(yawRotation(0.7f + Pi / 2)), head.p};
  float gx, gy;
  assert(rig.gaze(left, gx, gy));
  assert(near(gx, -right.x, 1e-3f) && near(gy, -right.y, 1e-3f));
  assert(rig.gaze(head, gx, gy) && near(gx, forward.x) && near(gy, forward.y));

  // Invert X (default): pushing right turns the view right.
  float before = rig.yaw;
  rig.steer(1, 0, 0.05f);
  assert(rig.yaw < before);
  rig.config.invertX = false;
  before = rig.yaw;
  rig.steer(1, 0, 0.05f);
  assert(rig.yaw > before);
  // Pushing up raises the rig (anchor further below); elevation is bounded.
  float elevation = rig.elevation;
  rig.steer(0, 1, 0.05f);
  assert(rig.elevation > elevation);
  for (int i = 0; i < 1000; ++i) rig.steer(0, 1, 0.1f);
  assert(rig.elevation <= 80 * Pi / 180 + 1e-5f);
  // Snap turns fire once per push.
  rig.config.snapTurn = true;
  rig.config.invertX = true;
  before = rig.yaw;
  rig.steer(1, 0, 0.01f);
  rig.steer(1, 0, 0.01f);
  assert(near(wrapAngle(before - rig.yaw), rig.config.snapAngle));
  rig.steer(0, 0, 0.01f);
  rig.steer(1, 0, 0.01f);
  assert(near(wrapAngle(before - rig.yaw), 2 * rig.config.snapAngle));

  // Diorama makes the world smaller: more game units per real metre.
  Rig diorama;
  diorama.config.diorama = true;
  assert(near(diorama.unitsPerMeter(), 1200));

  // First person: the recentered head is the anchor (Parin's eyes) at life
  // size, even if diorama was also set; head motion moves the eyes 1:1.
  Rig first;
  first.config.firstPerson = true;
  first.config.diorama = true;
  first.resetFraming();
  assert(near(first.unitsPerMeter(), 100));
  first.anchor = {200, 300, 80};
  first.yaw = 1.1f;
  first.recenter(head);
  Vec3 at = first.worldPosition(head.p);
  assert(near(at.x, 200) && near(at.y, 300) && near(at.z, 80));
  // Leaning 0.2 m up from the recentered pose raises the eyes 20 units.
  at = first.worldPosition(head.p + Vec3{0, .2f, 0});
  assert(near(at.z, 100, .01f));
  // Looking straight ahead gazes along the rig yaw; the right stick turns but
  // never changes the (unused) orbit elevation.
  assert(first.gaze(head, gx, gy) && near(gx, std::cos(1.1f)) && near(gy, std::sin(1.1f)));
  float firstElevation = first.elevation, firstYaw = first.yaw;
  first.steer(.5f, 1, 0.05f);
  assert(first.elevation == firstElevation && first.yaw != firstYaw);
  // The first-person anchor follows more tightly than the third-person rig.
  AnchorFilter loose, tight;
  RigConfig third, close;
  close.firstPerson = true;
  loose.update({0, 0, 0}, 0.01f, third);
  tight.update({0, 0, 0}, 0.01f, close);
  Vec3 l = loose.update({10, 0, 50}, 0.011f, third);
  Vec3 t = tight.update({10, 0, 50}, 0.011f, close);
  assert(t.x > l.x && t.z > l.z);

  // Anchor filter: snaps first and on teleports, eases vertical motion.
  AnchorFilter filter;
  RigConfig config;
  Vec3 a = filter.update({0, 0, 0}, 0.01f, config);
  assert(a.x == 0 && filter.initialized);
  a = filter.update({10, 0, 50}, 0.011f, config);
  assert(a.x > 1 && a.x < 10 && a.z > 0 && a.z < 5);
  a = filter.update({5000, 0, 0}, 0.011f, config);
  assert(a.x == 5000);

  // HUD follow trails a head turn and converges.
  SoftFollow follow;
  follow.update({{}, {0, 1.6f, 0}}, 0.011f);
  Pose turned{normalize(yawRotation(1.0f)), {0, 1.6f, 0}};
  follow.update(turned, 0.011f);
  assert(follow.yaw > 0 && follow.yaw < 0.2f);
  for (int i = 0; i < 400; ++i) follow.update(turned, 0.011f);
  assert(near(follow.yaw, 1.0f, 1e-3f));
  Pose panel = follow.panel(1.4f);
  {
    // Hold zone: small turns leave the panel still; a big one brings it back.
    SoftFollow held;
    held.holdYaw = 30 * Pi / 180;
    held.holdPitch = 25 * Pi / 180;
    held.holdMeters = .3f;
    held.update({{}, {0, 1.6f, 0}}, 0.011f);
    Pose small{yawRotation(.3f), {.1f, 1.6f, 0}};
    for (int i = 0; i < 100; ++i) held.update(small, 0.011f);
    assert(near(held.yaw, 0) && near(held.position.x, 0) && !held.catching);
    Pose big{yawRotation(.8f), {0, 1.6f, 0}};
    held.update(big, 0.011f);
    assert(held.catching && held.yaw > 0);
    for (int i = 0; i < 400; ++i) held.update(big, 0.011f);
    assert(!held.catching && near(held.yaw, .8f, .04f));
  }
  Vec3 f = rotate(turned.q, {0, 0, -1});
  assert(near(panel.p.x, f.x * 1.4f, 1e-2f) && near(panel.p.z, f.z * 1.4f, 1e-2f));
  // Rotation from axes reproduces them.
  {
    Vec3 x{0, -1, 0}, y{0, 0, -1}, z{1, 0, 0};
    Quat q = fromAxes(x, y, z);
    Vec3 rx = rotate(q, {1, 0, 0}), ry = rotate(q, {0, 1, 0}), rz = rotate(q, {0, 0, 1});
    assert(near(rx.y, -1, 1e-4f) && near(ry.z, -1, 1e-4f) && near(rz.x, 1, 1e-4f));
    Quat turn = normalize(yawRotation(0.8f) * pitchRotation(-0.3f));
    Quat back = fromAxes(rotate(turn, {1, 0, 0}), rotate(turn, {0, 1, 0}), rotate(turn, {0, 0, 1}));
    Vec3 a = rotate(turn, {0.3f, -0.2f, 0.9f}), b = rotate(back, {0.3f, -0.2f, 0.9f});
    assert(near(a.x, b.x, 1e-4f) && near(a.y, b.y, 1e-4f) && near(a.z, b.z, 1e-4f));
  }
  // Palm panel: left hand held palm up (grip +X up), fingers pointing away
  // (-Z forward): the panel faces up, its image top towards the fingertips.
  {
    Pose grip{normalize(Quat{0, 0, std::sin(Pi / 4), std::cos(Pi / 4)}), {0, 1.0f, -0.3f}};
    // Rolled 90 degrees about Z: grip +X now points up (+Y).
    Vec3 palmUp = rotate(grip.q, {1, 0, 0});
    assert(near(palmUp.y, 1, 1e-4f));
    Pose panel = palmPanel(grip, false, .05f);
    Vec3 normal = rotate(panel.q, {0, 0, 1}), top = rotate(panel.q, {0, 1, 0});
    assert(near(normal.y, 1, 1e-4f) && near(top.z, -1, 1e-4f));
    assert(near(panel.p.y, 1.05f, 1e-4f));
    assert(facing(panel, {0, 1.6f, 0}, .5f));      // Looked at from above.
    assert(!facing(panel, {0, 0.2f, -0.3f}, .5f)); // From below: palm away.
    // Right hand: palm is -X; rolled the other way it faces up too.
    Pose rightGrip{normalize(Quat{0, 0, -std::sin(Pi / 4), std::cos(Pi / 4)}), {0, 1, -0.3f}};
    Pose rightPanel = palmPanel(rightGrip, true, .05f);
    assert(near(rotate(rightPanel.q, {0, 0, 1}).y, 1, 1e-4f));
    assert(near(rotate(rightPanel.q, {0, 1, 0}).z, -1, 1e-4f));
  }
  // A world-anchored HUD sprite: a point 10 ahead on the axis of a 90-degree
  // eye lands at the canvas centre, and 0.01 radians per unit spans 0.01 of
  // NDC there: 3.2 canvas units across, 2.4 down. A scaled view (game units)
  // gives the same angular size; a point behind the eye has no place.
  {
    float view[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float vp[16]{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 1, 0, 0, -.1f, 0};
    const float ahead[3]{0, 0, 10}, behind[3]{0, 0, -10}, aside[3]{10, 0, 10};
    CanvasAnchor a;
    assert(canvasAnchor(view, vp, ahead, .01f, a));
    assert(near(a.x, 320) && near(a.y, 240) && near(a.kx, 3.2f, 1e-3f) && near(a.ky, 2.4f, 1e-3f));
    float scaled[16]{2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 2, 0, 0, 0, 0, 1}, scaledVp[16];
    for (int i = 0; i < 16; ++i)
      scaledVp[i] = vp[i] * (i < 12 && i % 4 != 3 ? 2.f : 1.f);
    scaledVp[11] = 2;
    CanvasAnchor s;
    assert(canvasAnchor(scaled, scaledVp, ahead, .01f, s));
    assert(near(s.x, 320) && near(s.y, 240) && near(s.kx, 3.2f, 1e-3f) && near(s.ky, 2.4f, 1e-3f));
    assert(!canvasAnchor(view, vp, behind, .01f, a));
    // 45 degrees to the right: the right edge of the canvas.
    assert(canvasAnchor(view, vp, aside, .01f, a) && near(a.x, 640, 1e-2f) && near(a.y, 240));
  }
  // The palm panel drawn into an eye: a 90-degree eye at the origin sees a
  // point 1 m ahead at the image centre, one 1 m ahead and 1 m left at the
  // left edge, one 1 m up at the top; a point behind has no place. A panel's
  // corners run top left, top right, bottom left, bottom right.
  {
    const float q = std::tan(Pi / 4);
    Pose eye{};
    Fov fov{-Pi / 4, Pi / 4, Pi / 4, -Pi / 4};
    float x = 0, y = 0, rhw = 0;
    assert(near(q, 1) && eyeImagePoint(eye, fov, {0, 0, -1}, x, y, rhw));
    assert(near(x, .5f) && near(y, .5f) && near(rhw, 1));
    assert(eyeImagePoint(eye, fov, {-1, 0, -1}, x, y, rhw) && near(x, 0) && near(y, .5f));
    assert(eyeImagePoint(eye, fov, {0, 1, -2}, x, y, rhw) && near(y, .25f) && near(rhw, .5f));
    assert(!eyeImagePoint(eye, fov, {0, 0, 1}, x, y, rhw));
    // An eye turned 90 degrees left (yaw +90) looks down -X.
    Pose turned{yawRotation(Pi / 2), {0, 0, 0}};
    assert(eyeImagePoint(turned, fov, {-1, 0, 0}, x, y, rhw) && near(x, .5f) && near(y, .5f));
    Vec3 corners[4];
    panelCorners({{0, 0, 0, 1}, {0, 0, -1}}, 2, 1, corners);
    assert(near(corners[0].x, -1) && near(corners[0].y, .5f) && near(corners[3].x, 1) &&
           near(corners[3].y, -.5f) && near(corners[2].z, -1));
  }
  // First-person head leash (k = 100 units per metre, limit 0.2 m).
  {
    HeadLeash leash;
    // Within reach: the head moves freely (camera = anchor + head).
    assert(!leash.update({15, 0, 0}, {0, 0, 80}, 100));
    assert(near(leash.offset.x, 0) && near(leash.offset.z, 0));
    // Further: the room is pushed back, the camera stays 0.2 m from her.
    assert(!leash.update({60, 0, 0}, {0, 0, 80}, 100));
    assert(near(leash.offset.x, 40));
    // She walks (the stick): the camera comes along.
    assert(!leash.update({60, 0, 0}, {30, 0, 80}, 100));
    assert(near(leash.offset.x, 40));
    // A short warp crosses the threshold even when the filtered step does not.
    AnchorFilter anchor;
    RigConfig config;
    config.firstPerson = true;
    anchor.update({30, 0, 80}, .01f, config);
    assert(anchor.update({90, 0, 80}, .01f, config).x - 30 < 50);
    assert(leash.update({70, 10, 0}, {90, 0, 80}, 100));
    assert(near(leash.offset.x, 70) && near(leash.offset.y, 10));
    // Arriving with the head away from the recentred point: start at her.
    HeadLeash arrived;
    arrived.place({150, 60, 0});
    assert(!arrived.update({150, 60, 0}, {0, 0, 80}, 100));
    assert(near(arrived.offset.x, 150) && near(arrived.offset.y, 60));
    // A turn pivots on the head: the camera does not move.
    HeadLeash turn;
    Vec3 before{200, 0, 0}, after{200 * std::cos(.5f), 200 * std::sin(.5f), 0};
    turn.place({190, 0, 0}); // The head 10 cm ahead of her.
    assert(!turn.update(before, {0, 0, 80}, 100));
    assert(near((before - turn.offset).x, 10, 1e-3f));
    turn.turned(before, after);
    assert(!turn.update(after, {0, 0, 80}, 100));
    Vec3 viewAfter = after - turn.offset;
    assert(near(viewAfter.x, 10, 1e-3f) && near(viewAfter.y, 0, 1e-3f));
  }
  std::puts("vr_math_test passed");
}
