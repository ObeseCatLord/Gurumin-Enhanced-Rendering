#pragma once
// Portable VR math: OpenXR LOCAL space (Y up, -Z forward, metres) to the
// game's world (Z up, X/Y ground, game units). No Windows or D3D types.
#include "vr_protocol.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace gurumin::vr {
// Preserve aspect ratio and even dimensions within both eyes' swapchain caps.
struct EyeSize { unsigned width, height; };
// The runtime already applies the user's VR resolution setting. Only shrink
// its recommendation when necessary to fit the game or swapchain limits.
inline EyeSize fitEye(EyeSize recommended, unsigned limit, EyeSize runtime) {
  double scale = std::min({1.0, double(std::min(limit, runtime.width)) / recommended.width,
                           double(std::min(limit, runtime.height)) / recommended.height});
  return {std::max(512u, unsigned(recommended.width * scale) & ~1u),
          std::max(512u, unsigned(recommended.height * scale) & ~1u)};
}

constexpr float Pi = 3.14159265358979323846f;

inline Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(Vec3 a, Vec3 b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
inline bool finite(Vec3 v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
inline bool finite(Quat q) {
  return std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) &&
         std::isfinite(q.w);
}
inline bool finite(Pose p) { return finite(p.q) && finite(p.p); }
inline Quat normalize(Quat q) {
  float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (!(n > 1e-6f) || !std::isfinite(n))
    return {};
  return {q.x / n, q.y / n, q.z / n, q.w / n};
}
inline Quat operator*(Quat a, Quat b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
          a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
          a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Vec3 rotate(Quat q, Vec3 v) {
  Vec3 u{q.x, q.y, q.z};
  Vec3 t = cross(u, v) * 2.f;
  return v + t * q.w + cross(u, t);
}
// Rotation about OpenXR +Y; yaw(a) maps forward (0,0,-1) to (-sin a,0,-cos a).
inline Quat yawRotation(float radians) {
  return {0, std::sin(radians * .5f), 0, std::cos(radians * .5f)};
}
inline Quat pitchRotation(float radians) {
  return {std::sin(radians * .5f), 0, 0, std::cos(radians * .5f)};
}
// Heading of a pose's forward direction about +Y, or fallback when vertical.
inline float heading(Quat q, float fallback = 0) {
  Vec3 f = rotate(normalize(q), {0, 0, -1});
  if (f.x * f.x + f.z * f.z < 1e-6f)
    return fallback;
  return std::atan2(-f.x, -f.z);
}
inline float wrapAngle(float a) { return std::remainder(a, 2 * Pi); }

// Row-vector 4x4 (v' = v * M), element [row*4+col], the game's D3D layout.
inline void multiply(const float *a, const float *b, float *out) {
  float r[16]{};
  for (int row = 0; row < 4; ++row)
    for (int col = 0; col < 4; ++col)
      for (int k = 0; k < 4; ++k)
        r[row * 4 + col] += a[row * 4 + k] * b[k * 4 + col];
  std::memcpy(out, r, sizeof(r));
}
// Off-centre LH projection in the game's convention (w = view z). Depth
// terms p10/p14 come from the native pass projection so near/far match.
inline bool projection(const Fov &f, float p10, float p14, float *out) {
  float l = std::tan(f.left), r = std::tan(f.right), u = std::tan(f.up),
        d = std::tan(f.down);
  if (!(r > l) || !(u > d) || !std::isfinite(l + r + u + d) ||
      !std::isfinite(p10) || !std::isfinite(p14))
    return false;
  std::fill(out, out + 16, 0.f);
  out[0] = 2.f / (r - l);
  out[5] = 2.f / (u - d);
  out[8] = -(r + l) / (r - l);
  out[9] = -(u + d) / (u - d);
  out[10] = p10;
  out[11] = 1;
  out[14] = p14;
  return true;
}
// Depth terms p10/p14 of the same LH projection with its near plane moved to
// `nearPlane` (never further out than the native one), far plane kept.
inline bool nearDepthTerms(float p10, float p14, float nearPlane, float &out10,
                           float &out14) {
  if (!(p10 > 1) || !(p14 < 0) || !std::isfinite(p10) || !std::isfinite(p14))
    return false;
  float n = -p14 / p10, f = p14 / (1 - p10);
  if (!(n > 0) || !(f > n) || !std::isfinite(f))
    return false;
  float n2 = std::min(n, nearPlane);
  if (!(n2 > 0))
    return false;
  out10 = f / (f - n2);
  out14 = -n2 * f / (f - n2);
  return true;
}
// Whether a sphere touches the side planes of a row-vector view * projection
// (D3D clip: |x|,|y| <= w) in front of the eye (w >= 0). Neither near nor far
// plane is tested, like the game's own cull, so a closer render near plane
// keeps what it shows.
inline bool sphereInFrustum(const float *m, const float *c, float radius) {
  if (!(radius >= 0))
    radius = 0;
  auto column = [&](int j, float *out) {
    out[0] = m[j], out[1] = m[4 + j], out[2] = m[8 + j], out[3] = m[12 + j];
  };
  float x[4], y[4], w[4];
  column(0, x);
  column(1, y);
  column(3, w);
  const float planes[5][4] = {{w[0] + x[0], w[1] + x[1], w[2] + x[2], w[3] + x[3]},
                              {w[0] - x[0], w[1] - x[1], w[2] - x[2], w[3] - x[3]},
                              {w[0] + y[0], w[1] + y[1], w[2] + y[2], w[3] + y[3]},
                              {w[0] - y[0], w[1] - y[1], w[2] - y[2], w[3] - y[3]},
                              {w[0], w[1], w[2], w[3]}};
  for (const auto &p : planes) {
    float length = std::sqrt(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
    if (!(length > 0))
      continue;
    if (p[0] * c[0] + p[1] * c[1] + p[2] * c[2] + p[3] < -radius * length)
      return false;
  }
  return true;
}
// View for a camera at `position` with right/up/forward world axes.
inline void viewMatrix(Vec3 position, Vec3 right, Vec3 up, Vec3 forward,
                       float *out) {
  const Vec3 axes[3] = {right, up, forward};
  for (int col = 0; col < 3; ++col) {
    out[0 * 4 + col] = col == 0 ? right.x : col == 1 ? up.x : forward.x;
    out[1 * 4 + col] = col == 0 ? right.y : col == 1 ? up.y : forward.y;
    out[2 * 4 + col] = col == 0 ? right.z : col == 1 ? up.z : forward.z;
    out[3 * 4 + col] = -dot(position, axes[col]);
  }
  out[3] = out[7] = out[11] = 0;
  out[15] = 1;
}

struct RigConfig {
  float unitsPerMeter = 100;   // Game units per real metre at life size.
  float dioramaScale = 12;     // Diorama shrinks the world by this factor.
  float lifeDistance = 2.2f, lifeHeight = 1.5f;
  float dioramaDistance = .45f, dioramaHeight = .25f;
  float yawSpeed = 120 * Pi / 180;   // rad/s at full stick
  float elevationSpeed = 60 * Pi / 180;
  float horizontalTime = .06f, verticalTime = .35f; // anchor smoothing (s)
  float snapUnits = 400;       // Anchor jump treated as a teleport.
  bool diorama = false, snapTurn = false, invertX = true, invertY = false;
  float snapAngle = 30 * Pi / 180;
  // First person: the recentred head is Parin's eyes, at life size. The
  // anchor is then the eye point itself and follows her closely.
  bool firstPerson = false;
  float eyeHeight = 80; // Game units above Parin's position (her feet).
  float firstHorizontalTime = .03f, firstVerticalTime = .1f;
};

// Smoothly follows the player position: light horizontal smoothing, slower
// vertical follow so jumps do not bob the whole world. Teleports snap.
struct AnchorFilter {
  Vec3 value{};
  bool initialized = false;
  void reset() { initialized = false; }
  Vec3 update(Vec3 target, float dt, const RigConfig &c) {
    if (!finite(target))
      return value;
    Vec3 delta = target - value;
    if (!initialized || !std::isfinite(dt) || dt <= 0 || dt > .5f ||
        dot(delta, delta) > c.snapUnits * c.snapUnits) {
      value = target;
      initialized = true;
      return value;
    }
    float horizontal = c.firstPerson ? c.firstHorizontalTime : c.horizontalTime;
    float vertical = c.firstPerson ? c.firstVerticalTime : c.verticalTime;
    float h = 1 - std::exp(-dt / std::max(horizontal, 1e-3f));
    float v = 1 - std::exp(-dt / std::max(vertical, 1e-3f));
    value.x += delta.x * h;
    value.y += delta.y * h;
    value.z += delta.z * v;
    return value;
  }
};

// The camera rig: maps recentered tracking space onto the game world around
// an anchor (the player), with a user-controlled yaw and elevation.
struct Rig {
  RigConfig config;
  float yaw = 0;          // Game yaw of the rig's forward (radians, X axis = 0).
  float elevation = 0;    // Angle of the anchor below the head, radians.
  float radius = 0;       // Metres from head to anchor (tracking space).
  Vec3 recenterPosition{};
  float recenterYaw = 0;
  bool recentered = false, oriented = false;
  float snapLatch = 0;
  Vec3 anchor{};          // Game units.

  float unitsPerMeter() const {
    float k = std::max(config.unitsPerMeter, 1e-3f);
    return config.diorama && !config.firstPerson ? k * std::max(config.dioramaScale, 1e-3f)
                                                 : k;
  }
  void resetFraming() {
    float d = config.diorama ? config.dioramaDistance : config.lifeDistance;
    float h = config.diorama ? config.dioramaHeight : config.lifeHeight;
    radius = std::max(std::hypot(d, h), .05f);
    elevation = std::atan2(h, d);
  }
  void recenter(const Pose &head) {
    recenterPosition = head.p;
    recenterYaw = heading(head.q, recenterYaw);
    recentered = true;
  }
  void setYawFromForward(float x, float y) {
    if (x * x + y * y > 1e-8f) {
      yaw = std::atan2(y, x);
      oriented = true;
    }
  }
  // Stick x/y in -1..1 (+y up). Smooth orbit or snap turns; y raises the rig.
  void steer(float x, float y, float dt) {
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(dt))
      return;
    dt = std::clamp(dt, 0.f, .1f);
    // Same meaning as the desktop orbit: with Invert X (the default) pushing
    // right turns the view right.
    float turn = config.invertX ? x : -x;
    if (config.snapTurn) {
      if (std::abs(turn) < .3f)
        snapLatch = 0;
      else if (snapLatch == 0 && std::abs(turn) > .7f) {
        snapLatch = turn > 0 ? 1.f : -1.f;
        yaw = wrapAngle(yaw - snapLatch * config.snapAngle);
      }
    } else
      yaw = wrapAngle(yaw - turn * config.yawSpeed * dt);
    // First person has no orbit to raise; the caller uses y for eye height.
    if (config.firstPerson)
      return;
    float lift = config.invertY ? -y : y;
    elevation = std::clamp(elevation + lift * config.elevationSpeed * dt,
                           -10 * Pi / 180, 80 * Pi / 180);
  }
  // Recentered tracking vector -> game direction (no translation or scale).
  Vec3 direction(Vec3 t) const {
    float c = std::cos(yaw), s = std::sin(yaw);
    Vec3 forward{c, s, 0}, right{s, -c, 0}, up{0, 0, 1};
    return right * t.x + up * t.y + forward * (-t.z);
  }
  Vec3 recenterVector(Vec3 p) const {
    return rotate(yawRotation(-recenterYaw), p - recenterPosition);
  }
  Quat recenterRotation(Quat q) const {
    return normalize(yawRotation(-recenterYaw) * normalize(q));
  }
  // Anchor sits below and ahead of the recentered head; in first person the
  // recentered head is the anchor.
  Vec3 anchorOffset() const {
    if (config.firstPerson)
      return {};
    return {0, -radius * std::sin(elevation), -radius * std::cos(elevation)};
  }
  Vec3 worldPosition(Vec3 tracking) const {
    return anchor + direction(recenterVector(tracking) - anchorOffset()) *
                        unitsPerMeter();
  }
  // Game view matrix for a tracked eye.
  void eyeView(const Pose &eye, float *out) const {
    Quat q = recenterRotation(eye.q);
    viewMatrix(worldPosition(eye.p), direction(rotate(q, {1, 0, 0})),
               direction(rotate(q, {0, 1, 0})), direction(rotate(q, {0, 0, -1})),
               out);
  }
  // Horizontal world gaze of the head (for movement), false when vertical.
  bool gaze(const Pose &head, float &x, float &y) const {
    Vec3 f = direction(rotate(recenterRotation(head.q), {0, 0, -1}));
    float length = std::hypot(f.x, f.y);
    if (!(length > 1e-3f))
      return false;
    x = f.x / length;
    y = f.y / length;
    return true;
  }
};

// First person: the head may stray from Parin's body by at most `limitMeters`
// (lean, look around); beyond, the room is pushed back instead, so the view
// stays with her and out of the walls she keeps from. The game is never fed
// any input: walking in the room does not walk her. On arrival (a new area,
// a respawn or any other jump of hers) the view starts at her again.
struct HeadLeash {
  Vec3 offset{}; // Game units: the room's shift, subtracted from the anchor.
  float limitMeters = .2f;
  float jumpMeters = .5f; // Her move in one update that is a teleport.
  // A new arrival: the camera starts at her, wherever the head is in the room.
  void place(Vec3 head) {
    offset = {head.x, head.y, 0};
    lastValid = false;
  }
  // The rig turned the room's game axes: pivot on the head, so the view does
  // not move. `before`/`after`: the head's game offset under the old and new
  // yaw.
  void turned(Vec3 before, Vec3 after) {
    offset.x += after.x - before.x;
    offset.y += after.y - before.y;
  }
  // Use the unsmoothed player position to detect a warp. A warp places the
  // view back on Parin and tells the caller to reset its camera filter.
  bool update(Vec3 head, Vec3 player, float unitsPerMeter) {
    Vec3 flat{player.x, player.y, 0};
    bool jumped = false;
    if (lastValid) {
      Vec3 step = flat - last;
      float jump = jumpMeters * unitsPerMeter;
      if (dot(step, step) > jump * jump) {
        place(head);
        jumped = true;
      }
    }
    last = flat;
    lastValid = true;
    Vec3 e{head.x - offset.x, head.y - offset.y, 0};
    float distance = std::sqrt(dot(e, e));
    float limit = std::max(limitMeters, 0.f) * unitsPerMeter;
    if (distance > limit)
      offset = offset + e * (1 - limit / distance);
    return jumped;
  }

private:
  Vec3 last{};
  bool lastValid = false;
};

// Host-side HUD placement: follows the head softly, trailing behind turns
// and movement, without roll. Runs in OpenXR LOCAL space. With a hold zone
// (holdYaw > 0) it stays still in the room until the gaze leaves the zone,
// then glides back in front and settles again.
struct SoftFollow {
  Vec3 position{};
  float yaw = 0, pitch = 0;
  bool initialized = false;
  float angleTime = .3f, positionTime = .15f;
  float holdYaw = 0, holdPitch = 0, holdMeters = 0; // Radians, radians, metres.
  bool catching = false;
  void reset() {
    initialized = false;
    catching = false;
  }
  void update(const Pose &head, float dt) {
    if (!finite(head))
      return;
    Vec3 f = rotate(normalize(head.q), {0, 0, -1});
    float targetYaw = heading(head.q, yaw);
    float targetPitch =
        std::asin(std::clamp(f.y, -1.f, 1.f)) * .85f; // ease off extremes
    if (!initialized || !std::isfinite(dt) || dt <= 0 || dt > .5f) {
      position = head.p;
      yaw = targetYaw;
      pitch = targetPitch;
      initialized = true;
      return;
    }
    float turn = wrapAngle(targetYaw - yaw), tilt = targetPitch - pitch;
    Vec3 move = head.p - position;
    float moved = std::sqrt(dot(move, move));
    if (holdYaw > 0) {
      if (!catching && (std::abs(turn) > holdYaw || std::abs(tilt) > holdPitch ||
                        moved > holdMeters))
        catching = true;
      if (!catching)
        return;
      if (std::abs(turn) < 2 * Pi / 180 && std::abs(tilt) < 2 * Pi / 180 && moved < .03f)
        catching = false;
    }
    float a = 1 - std::exp(-dt / angleTime);
    float p = 1 - std::exp(-dt / positionTime);
    yaw = wrapAngle(yaw + turn * a);
    pitch += tilt * a;
    position = position + move * p;
  }
  // `drop` pitches the panel below the followed gaze (radians).
  Pose panel(float distance, float drop = 0) const {
    Quat q = normalize(yawRotation(yaw) * pitchRotation(pitch - drop));
    return {q, position + rotate(q, {0, 0, -distance})};
  }
};
// Rotation whose local x/y/z axes are the given orthonormal right-handed axes.
inline Quat fromAxes(Vec3 x, Vec3 y, Vec3 z) {
  float trace = x.x + y.y + z.z;
  Quat q;
  if (trace > 0) {
    float s = std::sqrt(trace + 1) * 2;
    q = {(y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4};
  } else if (x.x > y.y && x.x > z.z) {
    float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
    q = {s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s};
  } else if (y.y > z.z) {
    float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
    q = {(y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s};
  } else {
    float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    q = {(z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s};
  }
  return normalize(q);
}
// A HUD panel lying on the palm of an OpenXR grip pose. In grip space the
// palm faces +X on the left hand and -X on the right, and the fingers point
// along -Z. The panel faces out of the palm (+Z towards the viewer, like any
// quad layer) with its image top towards the fingertips, `lift` metres above
// the grip.
inline Pose palmPanel(const Pose &grip, bool right, float lift) {
  Vec3 z{right ? -1.f : 1.f, 0, 0}, y{0, 0, -1};
  Quat local = fromAxes(cross(y, z), y, z);
  return {normalize(grip.q * local), grip.p + rotate(grip.q, z * lift)};
}
// Whether a panel faces a viewer at `eye` within acos(cosine).
inline bool facing(const Pose &panel, Vec3 eye, float cosine) {
  Vec3 to = eye - panel.p;
  float length = std::sqrt(dot(to, to));
  return length > 1e-4f && dot(rotate(panel.q, {0, 0, 1}), to) > cosine * length;
}
// Where a LOCAL-space point lands in an OpenXR eye (looking down -Z): 0..1
// across the eye's image (y down) and 1 / depth; false at or behind the eye.
inline bool eyeImagePoint(const Pose &eye, const Fov &fov, Vec3 p, float &x, float &y,
                          float &rhw) {
  Quat inverse{-eye.q.x, -eye.q.y, -eye.q.z, eye.q.w};
  Vec3 e = rotate(inverse, p - eye.p);
  if (!(-e.z > 1e-3f))
    return false;
  float left = std::tan(fov.left), right = std::tan(fov.right), up = std::tan(fov.up),
        down = std::tan(fov.down);
  float tx = e.x / -e.z, ty = e.y / -e.z;
  x = (tx - left) / (right - left);
  y = (up - ty) / (up - down);
  rhw = 1 / -e.z;
  return std::isfinite(x) && std::isfinite(y) && std::isfinite(rhw);
}
// Corners of a width x height quad at `panel` (+X right, +Y up): top left,
// top right, bottom left, bottom right (a triangle strip).
inline void panelCorners(const Pose &panel, float width, float height, Vec3 (&out)[4]) {
  Vec3 r = rotate(panel.q, {1, 0, 0}) * (width / 2), u = rotate(panel.q, {0, 1, 0}) * (height / 2);
  out[0] = panel.p - r + u;
  out[1] = panel.p + r + u;
  out[2] = panel.p - r - u;
  out[3] = panel.p + r - u;
}
// A world point's place in one eye, in the 640x480 canvas units the game's 2D
// sprites use over that eye's viewport, and the canvas units there per canvas
// unit of an element `radians` wide per unit (row-vector game view and
// view-projection; the view may carry a uniform scale).
struct CanvasAnchor {
  float x = 0, y = 0, kx = 0, ky = 0;
};
inline bool canvasAnchor(const float *view, const float *vp, const float *p, float radians,
                         CanvasAnchor &out) {
  auto clip = [vp](const float *q, float *c) {
    for (int j = 0; j < 4; ++j)
      c[j] = q[0] * vp[j] + q[1] * vp[4 + j] + q[2] * vp[8 + j] + vp[12 + j];
  };
  float c[4], cr[4], cu[4];
  clip(p, c);
  if (!(c[3] > 1e-3f))
    return false;
  Vec3 right{view[0], view[4], view[8]}, up{view[1], view[5], view[9]};
  Vec3 eye{p[0] * view[0] + p[1] * view[4] + p[2] * view[8] + view[12],
           p[0] * view[1] + p[1] * view[5] + p[2] * view[9] + view[13],
           p[0] * view[2] + p[1] * view[6] + p[2] * view[10] + view[14]};
  float scale = std::sqrt(dot(right, right)), upScale = std::sqrt(dot(up, up));
  if (!(scale > 1e-6f) || !(upScale > 1e-6f))
    return false;
  // A step `radians` wide seen from the eye, along the eye's own axes.
  float step = radians * std::sqrt(dot(eye, eye)) / scale;
  Vec3 base{p[0], p[1], p[2]}, side = base + right * (step / scale),
       above = base + up * (step / upScale);
  clip(&side.x, cr);
  clip(&above.x, cu);
  if (!(cr[3] > 1e-3f) || !(cu[3] > 1e-3f))
    return false;
  float nx = c[0] / c[3], ny = c[1] / c[3];
  out.x = (nx + 1) * 320;
  out.y = (1 - ny) * 240;
  out.kx = std::fabs(cr[0] / cr[3] - nx) * 320;
  out.ky = std::fabs(cu[1] / cu[3] - ny) * 240;
  return std::isfinite(out.x) && std::isfinite(out.y) && std::isfinite(out.kx) &&
         std::isfinite(out.ky);
}
} // namespace gurumin::vr
