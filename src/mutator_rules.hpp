#pragma once
// Mutators (ParinSize, Gravity, OneHitKills, DamageTaken): the pure part,
// unit tested in tests/settings_test.cpp. The hooks are in mutators.hpp.
#include <algorithm>
#include <climits>

namespace gurumin {
constexpr int ParinSizeNormal = 0, ParinSizeTiny = 1, ParinSizeGiant = 2;
constexpr int GravityNormal = 0, GravityLow = 1, GravityMoon = 2;
constexpr int DamageTakenNormal = 0, DamageTakenDouble = 1, DamageTakenOneHit = 2;

inline bool validParinSize(int size) { return size >= ParinSizeNormal && size <= ParinSizeGiant; }
inline bool validGravity(int gravity) { return gravity >= GravityNormal && gravity <= GravityMoon; }
inline bool validDamageTaken(int mode) { return mode >= DamageTakenNormal && mode <= DamageTakenOneHit; }

inline float parinSizeScale(int size) {
  return size == ParinSizeTiny ? 0.55f : size == ParinSizeGiant ? 1.8f : 1.f;
}
inline float gravityScale(int gravity) {
  return gravity == GravityLow ? 0.5f : gravity == GravityMoon ? 0.25f : 1.f;
}

// The game's per-frame gravity for every model while rising (AnimModel
// UpdateFrame subtracts it from +0x236c and clamps at 0), and Parin's falling:
// MoveWithCollisions keeps the ground probes' reach +0x237c at 1 on the ground
// and grows it by 0.8 a frame while she is over no ground.
constexpr float RisingGravity = 2.8f, PlayerFallingGravity = 0.8f, GroundReachAtRest = 1.f;

// After the game's frame: give back the part of this frame's gravity that the
// mutator removes. A rising speed the game clamped to 0 stays 0 (the jump's top).
inline float risingSpeedWithGravity(float speedAfterFrame, float scale) {
  return speedAfterFrame > 0 ? speedAfterFrame + RisingGravity * (1 - scale) : speedAfterFrame;
}
inline float fallingSpeedWithGravity(float reachAfterFrame, float scale) {
  return reachAfterFrame > GroundReachAtRest
             ? std::max(GroundReachAtRest, reachAfterFrame - PlayerFallingGravity * (1 - scale))
             : reachAfterFrame;
}

// Damage Parin takes (Player_TakeDamage's argument) when she has `health`
// left. 0 or less passes through; one hit takes all her health.
inline int damageTaken(int damage, int mode, int health) {
  if (damage <= 0 || mode == DamageTakenNormal)
    return damage;
  if (mode == DamageTakenDouble)
    return damage > INT_MAX / 2 ? INT_MAX : damage * 2;
  return std::max(damage, health);
}
} // namespace gurumin
