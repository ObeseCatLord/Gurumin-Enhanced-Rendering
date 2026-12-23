#pragma once
// VR render state shared by the existing draw-entry hooks in display.cpp and
// the VR frame logic in vr.hpp. A "region" is one eye view inside the
// side-by-side pass target; foveated rendering can later add more regions.
struct VrRegion {
  D3DVIEWPORT9 viewport{};
  float view[16]{};   // Game row-vector view matrix for this eye.
  float vp[16]{};     // view * projection for the main scene pass.
  float vpAlt[16]{};  // view * projection for the alternate (sky) pass.
  // The same with the native near plane, for culling: the game's cull margin
  // grows with the near distance, so a closer render near plane must not
  // reach it.
  float cull[16]{}, cullAlt[16]{};
};
static bool vrSession;          // VR requested for this launch.
static bool vrPass;             // Inside the VR scene traversal.
static bool vrHudRedirected;    // HUD draws go to the VR overlay target.
static bool vrAxesCompatible;   // Native view layout matches our eye views.
static int vrRegionCount;
static VrRegion vrRegions[4];
static int vrRegion = -1;       // Region of a duplicated draw (single pass).
static int vrFixedRegion = -1;  // Region of a whole traversal (two pass).
static unsigned vrUnscopedDraws; // Scene-pass draws outside known entries.
static int vrCurrentRegion() { return vrRegion >= 0 ? vrRegion : vrFixedRegion; }
// Single pass: issue `draw` once per region with that region's viewport.
template <class F> static unsigned vrEachRegion(F draw);
static bool vrSceneMatrix(const float *matrix);
static const float *vrRegionMatrix(int region, const float *nativeMatrix);
static bool vrBlit(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
static void vrBeforePresent(IDirect3DDevice9 *);
static void vrAfterPresent();
static bool vrSkipPresent(IDirect3DDevice9 *);
static void vrDeviceCreated(IDirect3DDevice9 *);
static void vrDeviceLost();
static bool vrSceneRoot(void (__cdecl *native)());
// Moves the native camera (view build at 0x1a992a) to the VR head.
static bool vrCullingPose(float *eye, float *target);
static void vrInputNeutral(int *state); // before the native poll
static void vrInputOverlay(int *state); // after it
static int vrFadeDepth, vrBarDepth; // Native fullscreen fade / cinematic bars.
static HRESULT vrFadeEyes(IDirect3DDevice9 *, D3DPRIMITIVETYPE, UINT, const void *, UINT);
static IDirect3DSurface9 *vrRedirectTarget(DWORD index, IDirect3DSurface9 *target);
static bool vrMovement(uintptr_t caller, float stickX, float stickY,
                       float *outX, float *outY);
// First person: skip a scene draw of Parin's own model in the eye views.
static bool vrHidePlayerDraw(const float *view);
static bool vrDepth24(); // Eye depth buffer upgraded from D16 to D24X8.
// The projector (0x37a4a0) placing a target marker: true when answered.
static bool vrMarkerProjection(float *out, const float *point, const float *matrix,
                               uintptr_t caller);
// A HUD sprite tied to a world point, drawn in the eyes instead: true when
// handled (the native draw is skipped).
static bool vrAnchoredSprite(void *texture, int x0, int y0, int x1, int y1, float u0, float v0,
                             float u1, float v1, float z, float alpha, float angle, float other,
                             int mode, uintptr_t caller);
// Speech popups (0x1cd4f0) drawn into the eyes at each speaker: Begin before
// the native call (true when it took over), End after it.
static bool vrPopupBegin(const void *matrix);
static bool vrHostConnected(); // The OpenXR host is running (headset shown).
static void vrPopupEnd();
// A HUD quad drawn to the VR canvas (640x480 units): a dialog or shop panel
// reaching into the palm corners keeps the HUD whole on the head panel.
static void vrNoteHudQuad(float x0, float y0, float x1, float y1);
