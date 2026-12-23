# Gurumin Enhanced Rendering development journal

2026-10-06: Recon confirms Steam build 603361, x86 native/D3D9. Earlier patch only
changes 1920x1080 mode immediates and label to 3440x1440; this is insufficient proof
of camera/HUD/timing. Original game and gurumin executable backups are available.
Originals and research artifacts were retained in a private local backup.
KB search found no Gurumin notes. No known full display/timing fix found in research.
Chosen route: thin native proxy/hooks. Preserve engine; inspect timing before HFR.

RE findings: resolution initialization at VA60a57c/586 sets display dimensions
VA908b0c/10; VA60a590 independently sets square offscreen target edge (VA21e480c)
to1920. Prior patch omits this third immediate. Render setup VA79cf9b converts this
to float edge VA908b1c. Native scene viewport clamps width/height to this edge in
VA77dee0; explains why merely changing output resolution can upscale/crop scene.
Runtime baseline: RT1920x1920 with viewport1920x1080; secondary256x256 textures.
VA777770 builds perspective, callers60b3fb/60b4db/60b663 supply actual h/w,
then scale y by1.333 (VA779480), yielding correct h/w projection ratio. Culling
VA774a70 explicitly expands horizontal bounds using aspect relative to.75.
2D primitives use viewport width/640 and height/480, with selective corrections
through aspect globalVA908b20. Prototype normalizes 2D canvas and aspect together.

Initialization failure: exact message "s064 Initialize error." originates VA5f2cd0
when VA7343a0 returns0. Its crossfade texture requests go through VA71c410, which
rejects either dimension>2048 before D3D. Actual D3D RT3440 and depth allocations
succeeded. Backend VA77d950 has no such legacy guard and passes dimensions toD3D.
Patch width/height compare immediates VA71c41e/71c432 to max(2048,target edge).
Disabling prototype UI correction did not resolve failure, excluding UI as cause.

2026-10-06 HUD anchors: native HUD callbacks 5cf280/5d9b00 establish a draw
scope; full-size XYZRHW UI uses a uniform 640x480 canvas. HP/minimap/currencies
anchor left, inventory/equipment/menu right, rhythm track centered. The first
two solid HUD quads require actual shrunken scene bounds from21e8d58/5c; simple
translation leaves stale pixels. User confirmed anchors/menu coverage work.
World marker 5cdcd0 and speech5cd4f0 require projection-space correction and
cursor7aa2a0 callback requires inverse UI coordinates. Mouse7aa330 is thiscall.

Timing: Present600/~3.434s=174.7Hz, simulation delta103=30Hz. Bone upload
7a4360 stdcall4args uploads3*N vec4 constants c11, stable source palette+model
pointers. Runtime600frames/103uniqueposes proves30Hz visible skeletal cadence.
Render-only affine interpolation now outputs~592uniqueposes/600frames with
0 rejected player matrices, keeping tick clock30Hz. It adds one tick of visual
latency; camera still needs validation/smoothing. c8 object transform source
proven780150 thiscall6args, firstthree transpose vectors of model+24c.
Sprite78ae20 has an implicit texture receiver in ECX and ret52; Ghidra omitted
the receiver. Stdcall-only detour crashed7a58c1 readingnulltexture+1c; corrected
to fastcall wrapper/thiscall original.

Rhythm9e160c is floor(15*(musicSamples-songOffset)/(2646000/tempo)); stock
uses44.1 samples/ms. Audio7c55d0 cdecl(handle) is a read-only sample-position
reader via9094dc. Notes in5d0280..5d05b0 move2logicalpx per phase, opposite
directions. Center note uses15-entry integer bounce curve. Render-only sample
reader and fractional sprite offsets implemented; audio cursor quantization
still reported judder, testing continuous QPC clock softly synchronized to audio.

2026-10-06 23:20: Rigid attachment experiment follows model+74c ancestry,
controller+1108 bone-model table, and transports child world M by C^-1*F using
native/current and interpolated world skin matrices. Runtime recognizes player
face_char02bf/bm and hair (bone13), NPC attachments/head. User reports face and
old man's cane still twitch/displace. This experiment is not verified successful.
All pose families use shared frame time and tick stamp; gameplay remains30Hz.
Rhythm exact native sprite call returns: negativeX1d0362/1d0441/1d0543,
positiveX1d03cc/1d04a8/1d05ad, central bob1d0de9. Corrected old guessed direction
and missed central call. User still reports track twitch; final-vertex trace next.

Shadow receiver751ee0 is thiscall14DWORD ret56; slot2 scene VP feeds CPU culling
775320 and shader c0 plus dependent world*VP c12 in799880. Replacing slot2 before
culling under known3526bc root/recursive scope with visible interpolated VP
matches all receiver entries in runtime (e.g.115467/115467). User reports shadows
look better. Preserve shadow light/projector and native capability/culling gates.
Runtime now verifies full stock SHA after normalizing only five display immediates
and label. Unknown builds pass through. INI toggles wired, Reset clears histories,
MinHook setup fails as a whole. Eight installer tests and affine tests pass.

2026-10-06 23:30: Actual final rhythm DrawUP trace proves spikes. Steady native phase
1109->1110->1120->1111; early abs(audio-native)>4 return zeroes offset and causes
19–23pixel single-frame center-note jumps. Separate later sample also reproduces
13–15pixel fallback jumps. Audio getter7c1bd0 reads several audio-thread-updated
position/segment fields; no writes in getter, but coherent snapshot is unproven.
Senior review explicitly invoked on gpt-6-astra xhigh; effective settings verified.
App-specific Proton overrides added for game.exe/gurumin.exe only; both keys absent
before changes, backed up as structured prior-state record outside source. Queries
verify native,builtin. Use Proton runinprefix for registry/debug tools, not run
(Steam stub waits alongside the existing game).

2026-10-06 23:45: Adopted Astra review's narrow adapters. RhythmClock rejects
innovation >4 against prediction while continuing QPC advancement; accepted PLL
correction capped at10% nominal velocity, no innovation reset. Reacquisition requires
3 distinct advancing observations over0.15s. Delta is cyclic480 relative to actual
native phase, so outlier-native positions cancel. Replay tests pass including bad,
missing/repeated observations, positive bounded velocity and discontinuities.
Native pause-state wiring still needs in-game verification; explicit pause behavior
is tested in the pure observer but ordinary HUD currently supplies active playback.

Mode15 draw argument adapter supplies validated interpolated scene VP and rigid
world before native WVP construction. Retains native branch, original identities,
and suppresses duplicate constant filtering. Shader diagnostic logs attribute modes.
Attachments now use actual successful c11 native/submitted snapshots, exact pass VP,
and unique nearest ancestor bone ownership. Native fallback/mixed result retained;
ambiguous ownership declines transport. Actual source pairing regression EXE passes
under Proton (fallback, same-tick updates, multiple candidates/pass separation/stale
frame). Projected-quad77fbe0 scope uses actual viewport W/H, forwards native vertices
without UI corrections, then restores dimensions. These fixes need visual acceptance
for face/cane, gates, door/tree animation and moving smoke; no claims of completion.

2026-10-06 23:55: User confirms rhythm bar nowlooks good; eyes still judder.
Runtime actual face mode31 (not15), body/hair/cane33, alpha worldobjects30.
RE mode31 branch7845da: uploads transpose(world) to c4..7 at7846af and VPc0 at
78471a. Old c8-three-vector correction never touches this transform. Mode30 branch
784bc1 uploads transpose(world) c8 FOURvectors at784d89, also missed n==3 test.
Extend the existing native draw argument adapter to verified modes30/31, before
all original constant assembly. Preserve scene camera validation/light rejection
and skip duplicate filtering. No extra constant patch and no palette rewrite.

2026-10-07: User aftermode31 adapter: eyes somewhatbetterbutstillwiggle;
doors/canevibrate, smokeoffset. Reopened narrow render-boundary decision: removing
mode whitelist from existing validated scene-draw argument adapter, since other
modes assemble different constant layouts. All transforms originate same world/VP
parameters, identity/light rejection retained. World shader scope temporarily
uses actual viewport nativeW/H and bypasses UI DrawUP processing, then restores
uniform UI canvas. This preserves existing engine and interpolation histories.
Native source test now covers modes8/15/30/31/33 and temporary world-canvas scope
restoration, plus actual-palette pairing cases. Passed under Proton. New non-HUD
DrawUP caller probes will attribute any remaining smoke path rather than assuming
77fbe0 is its source. Latestbuild installed/testlaunch; visualacceptance pending.

Follow-up cleanup: draw-entry adapter restricted to actual main scene/full or
menu-shrunken viewport. Secondary256 targets cannot feed the main-camera history.
Removed old per-register c0/c8 filtering (duplicated policy), retaining only c11
bone submission interception and early shadow receiver VP substitution. Existing
interpolation helpers remain the single matrix policy. Diagnostic DrawUP source
counts now distinguish viewport dimensions, so early minimap calls cannot hide a
later fullscreen particle call. Change built/staged; runtime install pending.

Particle trace identifies actual non-HUD batched TRIANGLELIST DrawUP return77f14d,
inputcanvas1920 at viewport3440. Submitter77ee90 takes pretransformed vertices,
texture receiverECX and2stackargs ret8. Its world-effect caller725f40 is thiscall,
ECXeffectcontroller,3DWORD stackargs ret12. Call5d49df supplies firstsceneVPDA7900,
secondDA9b00 billboardaxes, thirdcategory1. Hook generation+submission at725f40:
only non-HUD mainviewport, actual nativeW/H duringgeneration, exact rendered VP
replacement whenmatchescurrentcameraNative, scoped bypassUI vertexprocessing.
HUD/secondarytargets unchanged; axes/category/receiver unchanged. This fixes the
concrete batch scale/translation mismatch without reconstructing particles.

Currentdesktop changed to2560x1440~74.89Hz DP-5,gameclient2560vsbackbuffer3440.
Askeduserwhethertestingdifferentmonitor ortargetremains3440x1440@175; no display
mode changes made by agent. Preserve originaltarget until clarified.

Particle/main-viewport cleanup tests passed under Proton, including preserve
receiver/category/axes, filtered VP in main world scope, restoring UIwidth/depth,
and declining HUD/secondarytarget scopes. Installed and launching world-particle
build with original3440target retained pending optional display clarification.

## 2026-10-07: original launcher, presentation cap and Steam Input orbit

The user confirmed the preceding judder fixes. New work preserves that renderer
and its native 30 Hz simulation reference. Astra (`gpt-6-astra`, verified xhigh)
reviewed the launcher and controller plan.

Verified original launcher: MFC main resource 102, Start ID3 / Close ID1 /
Cancel ID2 / Reset ID1023, graphics page resource130 / resolution combo1006.
CreateDialogIndirectParamA import RVA4479a8 is called at VA401D7F (five stack
arguments, stdcall), after which native OnInit has initialized all child pages.
The loader-lock bootstrap only swaps this name-verified import; full file hash
verification, configuration and UI calls occur afterward, outside DllMain.

Native Start/Close handlers VA6E90D0/6E9160 run gamepad/keyboard validators before
calling virtual OnOK. CDialog::OnOK VA401B07 runs UpdateData(1), then
CDialog::EndDialog VA4017C0 with IDOK. This ends the MFC modal loop before the
EndDialog import at VA4017E7 (return RVA17ED). Cancel uses IDCANCEL. The adapter
stages settings, temporarily translates resolution to valid legacy index5, and
commits only at that verified acceptance call. Rejection restores the extended
selection. Atomic replacement preserves unrelated INI preferences. The apparent
save helper VA6EFC30 is a no-op in this Steam build; acceptance does not rely on
that helper as proof of persistence.

Width/Height are authoritative for every saved modern choice. Absent keys retain
installed/native behavior; installed slot5 immediates are read with memcpy.
Direct3DCreate9 occurs before device/resource creation, after original startup's
mode switch. The adapter sets output VA908B0C/10, square target edge VA21E480C,
and the native dimension-dependent aspect VA908B20. Checked allocator operands
RVA31C41E/31C432 are updated together, with rollback on failure. Capability and
fullscreen-mode checks select a coherent fallback; borderless output fits the
desktop. D3D device failure retries desktop windowed with matching target limits.
Runtime allocation failure after device creation remains a live validation risk
for the highest modes; caps alone do not prove available memory.

FrameCap0 follows native VSync, -1 is uncapped, numeric caps request immediate
presentation and wait after successful Present on an absolute QPC schedule.
Over-budget rendering receives no additional full-period delay; the next frame
rebases without burst catch-up. Native tick/sound/input timing is not patched.

Camera references (all production offsets are RVAs): native poll VA7AE330 is
cdecl with one state pointer (plain ret confirmed at VA7AE5B4); selected XInput
reader/index/mode are VA22280CC/E4/D4. Right-stick values occupy joystick-state
indices3/4 with neutral0x8000. One private success-checked sample uses the native
reader/device; only eligible gameplay consumes those axes. Buttons/left stick,
menus and scripted input retain native handling. Steam Input exposes the user's
DualSense/Steam Controller through this existing path when configured as a gamepad.

Camera VA712F90 is cdecl with two Vec4 output pointers (caller VA5A98BD cleans8).
Manual blocker VA735670 returns nonzero when blocked. Desired eye/target are
VA217B5B0/1EE4900. Native yaw rotates XY, retaining Z; integration occurs once per
native simulation tick, with short missed-tick intervals accounted for and long
suspensions rebased. Native manual flag VA1664454 is set2 only on accepted stick
movement. The original updater still owns follow, collision and view construction.

Persistent user pitch is added only at the five direct native pitch callsites:
VA71415F,7141E2,7145B6,7149CC,714B7B => return RVAs314164,3141E7,3145BB,
3149D1,314B80. Rotation helper VA779200 has ECX Vec4 receiver, one stack float,
ret4. The detour uses the established fastcall spare-EDX bridge. Native correction
VA1664440 and its 0.7 recovery remain unchanged: calculations receive U+C or
U+0.7*C, never 0.7*(U+C). Main collision testing remains outside the native C!=0
recovery branch. The three optional camera hooks form a separate rollback group;
a failure does not disable working rendering hooks.

A second strong implementation review found that tying camera ownership to HUD
render availability would discard user pitch after device reset. HUD availability
now gates input only. Focus/menu/disconnect/reset suspend integration while
retaining angle; native scripted takeover discards it. A native fixture regression
checks this distinction and the actual pitch ABI/callsite scope.

Verification: warning-free x86 DLL and expanded Windows fixture compilation;
portable mode/deadzone/orbit/pacer behavior tests; existing affine/rhythm tests;
eight transactional installer integration tests. Latest Windows fixture and
real-game launcher/controllers/cap timing could not run in the current socket-
restricted shell, including after user granted full permission. No new visual,
controller or 175 Hz acceptance claim is made from static/portable checks.

Additional native input gate: yaw-handler entry VA612E1F branches out when
VA B91EC0 is zero. The orbit input predicate also respects that active-control
gate, while retaining angle when input alone is suspended. This avoids extending
manual camera input into contexts the original caller excludes.

## 2026-10-07 live launcher/save and cap verification

Desktop access is now available. Fixed erroneous treatment of the profile-cache
flush's expected zero return as a failed write (Microsoft Win32 API contract).
Individual key/copy failures still abort; the temporary file is explicitly
flushed before same-directory atomic replacement. Installed save fix.

Expanded native fixture passed in Proton: actual x86 pitch bridges and all five
callsite scopes, camera reset/script ownership, accepted and cancelled settings,
and unknown preference preservation. Tolerances replace exact decimal float
comparisons in new camera checks for x87 excess precision.

Observed launcher save: Width=3440, Height=1440, FrameCap=175, FreeCamera=1,
InvertCameraY=0, existing motion/rhythm preferences retained. Actual D3D9 device
3440x1440, internal RT and depth resources3440x3440, scene viewport3440x1440.
Five recent600-frame intervals measured174.93–175.03 FPS and30.03–30.05 simulation
Hz. Live selected-device XInput samples drive nonzero yaw and pitch.
New title/fade coverage and skybox report remain under investigation.

## Reviewed graphics batch, 2026-10-07

Astra xhigh reviewed the graphics batch.
Implemented alternate-native-projection sky camera adapter, proportional
full-width title pattern, exact solid fade/iris coverage, post-character
Falcom opening wings, independent UI/world asset sampling, optional shadow
resolution, and scene-only Edge AA Low/High. More Graphics modal has a local
draft and uses the existing parent accepted-save path.

Offline portable shadow/settings checks, eight installer checks and native
camera/render/save fixture pass. The AA worker's real Wine D3D9 readback fixture
verified Low/High edge filtering, tint/alpha, content bounds, one fallback draw,
post-AA HUD state and PointSampler restoration.

First combined test: launcher/modal/inversion controls visible, Cancel discarded
edits, Apply retained the draft without saving, and parent acceptance saved
1024 shadows/Edge AA High/native UI+world filtering. Title scrolling pattern
visibly covers the screen; opening wings execute after character submission.
Gameplay logs prove Edge AA High runs before upper HUD with successful state
restoration; HUD remains proportional.

Desktop currently exposes only 2560x1440 at 75 Hz, so the requested 3440x1440 was
preserved while output correctly fell back to 2560x1440. Ultrawide hardware
validation awaits its availability.

The first run exposed two corrections: the shadow allocator supplies a native
sentinel pointer (not null), so the added null-data guard was removed; the
additional wildcard camera cast is restricted to a vertical orbit offset after
seeing over-contraction near furniture at the ordinary native pitch. Native
collision handles the unmodified pitch. These corrections require the follow-up
combined test; sky motion, floor behavior and high shadow detail remain pending.

### Combined-test follow-up and camera entry

The follow-up run corrected shadow allocation/binding and validated all ten
1024px targets; the user confirms shadows look good. The ultrawide is now back:
actual 3440x1440 output/viewport and 3440px square scene allocation were verified.
Alternate sky passes use the native alternate projection and shared camera
interpolation. The user confirms orbit works otherwise, but its first outdoor
view imported the wrong orientation and the custom AA was not visibly apparent.

The authored outdoor camera now runs until fresh nonzero right-stick input.
Separate takeover ownership survives neutral/menu/disconnect; scene/script reset
clears it and invalidates scene-tagged input. Native hook regression checks pass,
including zero first-input delta and no stale cross-area takeover. New
CameraInteriorsOnly preference and launcher checkbox preserve default behavior;
its reliable area classifier and authentic scene-only FXAA are in progress.

### Final programming batch

Authentic licensed FXAA3.11 replaces the provisional edge filter. Frozen
3440x1440 game native/High readbacks show diagonal-edge smoothing before the HUD;
all ten dynamic shadow targets are1024px in the tested profile. World simulation
remains30Hz while presentation sustains175FPS. Interior classifier is now based
on decoded native map ID/asset pairs, and the requested three camera defaults
are enabled. Output-only outdoor offsets were replaced with by-value view
substitution to prevent native carry feedback; authored anchors continue moving.
Outdoor extra collision is restricted to active lowering. Numeric caps now
honor native VSync, and popup actor anchors/layout retain subpixel motion.
Manual book camera passes are isolated from cached gameplay interpolation.
Final production build and combined gameplay acceptance pending.

### First-goggles reward crash correction

User reproduced an instant close during the first goggles reward preview, before
equipping. A local first-chance access-violation trace identified native7A58C1
reading texture+1C with ECX/ESI=1440. Native77FBE0 immediately binds its ECX
texture receiver through7A58B0 and cleans six stack DWORDs. The proxy incorrectly
declared it stdcall, losing ECX while changing current viewport dimensions.
Corrected to thiscall/fastcall receiver bridge; all six arguments retain their
bits, including the mode-dependent fourth argument. Added actual x86 receiver,
argument, width/height scope and restoration regression coverage.

A bounded Terra review also found persistent raw skin-controller reads. Bone
owner identities are now snapshotted at successful palette submission, and
attachment ancestry and optional material arrays are checked before reads.
Regression coverage includes a poisoned former controller, unreadable parent
and secondary texture array. Existing interpolation remains active. Diagnostic
fault trace returns CONTINUE_SEARCH and never changes exception behavior.
First-goggles live revalidation pending.

### Audited reward live validation

Astra xhigh inspected all native hook contracts and found one further issue:
shadowBind returned bool/AL where native consumers test DWORD EAX. Corrected to
unsigned and validated independent full-register/stack forwarding. Added cycle,
unterminated-chain, unreadable owner/material, same-frame reparent/replacement,
mode/vertex-data/nested/zero-viewport quad, sprite13DWORD and shadow14DWORD
fixtures. All pass; portable shadow and nine installer tests pass; compile clean.

The audited production run executed the formerly failing goggles quad, completed
the reward and continued outdoors with goggles equipped. No new fault trace was
appended; steady presentation remains about175FPS with30Hz simulation, including
2048px shadows and nearest UI/world. Outdoor Manual camera fix was user-confirmed.
Diagnostic logging is disabled for future launches; user preferences preserved.

### Accessory shadow and cinematic coverage follow-up

User confirmed first-goggles reward completion, then reported goggles-only shadow
judder, ground-shadow stripes, incomplete cinematic bars and transition black.
Native capture calls modelDraw at76984E, temporarily mode16. That pass previously
kept rigid equipment matrices at30Hz while skin palettes and visible equipment
were interpolated. The shared attachment/world adapter now applies within that
exact subtree, leaving light VP native and retaining pass-specific palette guards.

The visible scene and receiver previously calculated the same camera VP through
two arithmetic paths. An independent x86 reproduction shows a depth difference
of one float ULP. They now share one materialized sparse-formula result; stationary
world matrices also retain native bytes. No blanket depth offset is added.

Verified cutscene bars in upper/lower HUD and actor-script rendering, plus
actor-script fades, now cover the full output width. Regression checks preserve
native Y/color/depth/opacity and reject unrelated rectangles. Live revalidation
pending; authored camera turn judder in the first ruins is being investigated.

The user additionally reported camera-turn judder with free camera disabled in
the first ruins. The shared interpolation guard measured view-space translation,
which changes strongly during rotation far from the map origin. With Astra's
review, smoothCamera now inverts the validated native view to camera-to-world,
uses the same pose history and physical-eye teleport guard, then inverts back.
This corrects authored-camera rendering without changing native camera controls.

Combined candidate verification: production and native test compile clean;
Windows native fixture, portable affine/shadow checks and all9 installer tests
pass. Installed DLL matches production. Live3440x1440 confirms goggles shadow
mode16 and visible mode33 both corrected, with59 models using the corrected
capture path. Ten actual2048 targets retained; steady presentation174.62FPS with
29.98Hz simulation. Current sampled ruins shadow appears solid without the prior
fine stripes, but full motion/cutscene/transition acceptance awaits user feedback.
No new fault trace appended. Diagnostic logging disabled for future launches;
current verification process remains running for the user's visual checks.


## Higher anisotropic filtering (2026-10-08)

Extended the original texture-filtering combo1062 from point/bilinear/1x..4x
to18 entries, including every anisotropic level5x..16x. Native FILTER remains
the zero-based selection; no additional setting or persistence path is added.
The native sampler computes FILTER-2, whereas the additional labels need
FILTER-1. The proxy corrects only new selections6..17 at the verified native
SetSamplerState return RVA3a4f45, stage0/MAXANISOTROPY, matching the expected
raw operand. Existing choices and point/effect sampler transactions retain
their values. Higher requests clamp to the device's reported maximum16.

Verified with the isolated game launcher: selected16x, accepted Close, native
config FILTER17 persisted, and a fresh launcher showed16x selected. Native
game startup reported requested16/effective16/device-observed16 and S_OK.
Real D3D9 checks passed nearest-sampling restoration at4x,8x,16x, along with
existing FXAA/state restoration checks. Settings tests and production build
passed. Private screenshots and decompiled evidence remain outside the repo.

The updated DLL was installed through the existing verified recovery journal.
Sixteen owned-binary installer checks passed; both executables, live preferences,
outfit DLL/map, and current saves retained their hashes. Steam options were not
changed. Higher AF requires native world filtering; existing nearest preferences
remain intact.

## Town camera policy and release 1.0.4 (2026-10-08)

Replace the interiors-only preference with CameraOutOfTownOnly, default1.
The exclusion requires scene12 and the bounded mp_0C0 asset identity; interior
classification remains a separate collision policy. FreeCamera defaults0 and
InvertCameraX defaults1. Existing legacy interiors-only values are not reinterpreted.

The native movement helper at RVA32CB60 still runs once and retains its return
value and carry behavior. Only the proven caller at return21D499 can replace
its two scalar outputs with the normalized horizontal basis from the owned
orbit view. Simulation cadence, authored anchors and other native callers stay
native. Ownership, scene, tick and main-view guards bound the adapter. Portable
direction/default fixtures and the x86 fixture build pass; controller movement
acceptance remains pending.

A normal Steam startup with GE-Proton10-34 initialized3440x1440 rendering,
all six optional camera hooks, 16x anisotropy and2048 shadow targets. The earlier
Experimental startup failure occurred before renderer initialization. Selecting
the installed GE compatibility tool fixed that startup without changing the
renderer or outfit files. No global Proton installation was modified.

## OpenXR VR mode (2026-10-13)

Architecture reuses the author's SS2VR design: x64 OpenXR/D3D11 host started by
the proxy with CreateProcessW (same Proton prefix, Proton's 64-bit wineopenxr),
named-section IPC (`src/vr_protocol.hpp`, layout asserted identical on x86/x64),
two late-latched request slots, DXVK KMT shared A8R8G8B8 render targets opened
with OpenSharedResource, D3D9 event-query completion, CPU pixel sections as the
fallback (native Windows non-Ex D3D9). sRGB swapchains (91) decode the game's
gamma-space bytes correctly; UNORM looked washed out in Monado.

RE used (VAs): per-frame 0x60c750 -> field 0x60cb10 -> scene root 0x5d3360
(binds scene RT [0x21a35cc+parity*4]) -> composite 0x7a60b0 (blit ret 0x7a7e21)
-> HUD callback -> Present. View culling is 0x775320 cdecl(center, vp, radius);
0x774a70 is a look-at zone test (zone table also read by collision, untouched);
draw-only zone gates 0x750ae6/0x75170e/0x751f4b/0x5dcf3f NOP'd and 0x752946 jne->jmp
in VR only, byte-verified. Player actor[0] at VA 0x1487ff0, position actor+0x2358.
Input: init 0x7ae5c0 (XInput HMODULE at 0x1e280d4, USEJP 0x1df37c8 cleared when no
pad), poll 0x7ae330 fills DIJOYSTATE (buttons bytes +0x30..+0x3b).

Single pass: VR output is (2*eyeW)xeyeH; the scene root runs once and every
eye-dependent entry (shader draw 0x380150, particles 0x725f40, projected quads
0x77fbe0, shadow receivers 0x751ee0) is re-issued per eye region with its
viewport/scissor and eye VP; XYZRHW vertices are offset into the region. Shadow
casters render once. Lab counter of scene-pass draws outside eye regions: 0.
Two-pass fallback (VRSinglePass=0) produces the same images.

HUD: the composite blit is replaced by eye copies plus a redirect of the HUD
into an A8R8G8B8 overlay with separate coverage alpha. The blit must be replayed
with colour writes off: HUD sprites depth-test against what it leaves, and
without it the HP/rhythm/minimap elements vanished. HUD anchors stay on the
centred 4:3 canvas in VR.

Verified in a private lab (GE-Proton10-34 prefix, Xvfb, simulated Monado remote
driver, SS2VR pose/input drivers): zero-copy and CPU paths, title/menu screens,
stereo world, head yaw/pitch/translation, culling when looking behind, VR left
stick movement relative to gaze, right-stick orbit and rise, both-stick recenter,
diorama scale, particles, rig collision in a corner, host recovery after the
runtime restarts, VR-off flat regression. Not verified here: physical headset
comfort/scale (VRUnitsPerMeter=100 guess), XInput gamepad in VR, SteamVR, outdoor
areas/sky, native Windows.

VR follow-up: rig collision removed at the user's request (no automatic camera
movement near walls). Native fades (solid fade callers via 0x392750) and the
iris (sprite caller 0x1df19b) drawn during the HUD are replayed onto the stereo
scene target, shifted to each eye's centre and scissored to its half; eye images
are now copied at Present so they include them. On the overlay the same draw uses
SRCBLENDALPHA=ZERO/DESTBLENDALPHA=ONE so it darkens HUD elements without adding
panel coverage. Letterbox bars are skipped in VR. Lab: the load fade-in darkens
the whole headset view; the iris path is not yet observed in the lab.

Headset follow-up, 2026-10-14 (Bigscreen Beyond, Envision/Monado, GE-Proton10-34):
- Black screen: the main loop sleeps while the window is inactive (0x7a20b9:
  0x21e8e7c active flag) and the frame function skips its update while
  0x909350 is clear (0x60c76a). Both waits are patched (byte-verified) in VR.
  A covered Xwayland window throttled Present to ~13 fps, which made the
  startup loading crawl; VR now skips the native Present (event-query flush
  instead) unless VRDesktopMirror=1. Back buffer MSAA forced off in VR.
- Culling: the view built at 0x1a992a (MainVP, NativeView) now comes from the
  head (centre pose, pitch clamped to 75 degrees) with the main/alt projections
  widened to the union eye FOV + 15 degrees, native depth terms kept; camera
  eye/target globals point at the head during the scene pass.
- Missing scenery (monster village "ksk"): every map model was drawn (draw-list
  diff flat vs VR identical) but each draws only cells chosen from per-frame
  camera copies 0x21ffed8 (eye) / 0x2200ee8 (target), written after the view
  build. Pointing them at the head during the pass restores walls, buildings
  and ground in every direction. Forcing the zone table (0x217fb08, rebuilt by
  0x749b10 inside map draws) was tried and rejected: no visible gain and it
  exposes pieces the game hides.
- HUD drop (VRHudDrop, protocol ABI 2). Diorama rig 0.45 m / 0.25 m.
- Desktop water reflection: pass 0x5dcea0 mirrors MainVP via 0x5c9750 (single
  caller); the hook passes this frame's interpolated scene VP. Hook verified to
  install; not yet observed on a water map.

Issues #1 and #2, 2026-11-22:
- #1 (scene cropped to H*4/3 with stale title art, reported on Windows 10):
  reproduced on Proton/DXVK with the game's DOF=1 (%APPDATA%\FALCOM\GURUMIN\
  config.ini); every earlier lab had DOF=0. The DOF chain (0x5d4c0b-0x5d4fbe,
  gated by [0x21e47fc]) binds full-size named targets (viewport = output size),
  so viewportHook narrows canvas 0x508b14 to min(W, H*4/3). Native quads
  0x38d310 (copy, called twice) and 0x390e70 (combine, ret 8) size position and
  UV from 0x508b14/0x508b18 over target edge 0x508b1c, cropping the scene; the
  rest of the target keeps an old frame. Both are wrapped so the canvas equals
  the bound viewport while they run, including the VR pass (without it the
  right eye of the side-by-side target was cropped at 75%). Found by a
  delegated investigation; verified before/after at 1920x1080 incl. the menu
  shrink, and in VR (both eyes complete).
- #2: free camera distance applied at the view build (0x1a992a) to the authored
  orbit pose or the native pose, then the same final eye is published to the
  camera globals and the per-frame copies 0x1dffed8/0x1e00ee8 during the scene
  root (copies only while zoomed: A/B at 250% in the village showed a missing
  ground wedge without them; plain orbit keeps the native copies as in 1.0).
  Zoom applies only with the gameplay HUD visible: before this gate the
  new-game intro's scripted camera was zoomed; with it, intro frames at 100%
  and 250% match. Zoom-out uses the existing camera segment constraint. The game's own
  wheel rotation is config key WROT (default 1, verified: plain wheel turns the
  camera), so wheel zoom is Ctrl+wheel unless WROT=0 or CameraWheelZoom=2.

Steam Frame, 2026-11-23 (SteamOS aarch64, Proton 11.0 ARM64, SteamVR/OpenXR 2.19.3):
- Stock Gurumin build 603361 installed through Steam on the Frame; the 32-bit
  game runs under FEX. No WINEDLLOVERRIDES is needed: with an empty launch
  option the game-folder d3d9.dll still loads. The x64 host runs through
  wineopenxr (D3D11 session, Vulkan underneath); DXVK shared images open, so
  eyes stay zero-copy.
- Detection: no Frame-specific environment variable exists for the game, so
  "Steam Frame" means Wine (ntdll wine_get_version) + IsWow64Process2 native
  machine ARM64 (0xAA64). x86-64 Proton reports 0x8664. Only then does VR
  default on (VREnabled absent); the packaged INI leaves VREnabled unset.
- Launching from the library leaves the SteamVR dashboard open, so the session
  stays VISIBLE (4). The host now requests/renders whenever views are valid,
  and input waits for FOCUSED; dashboard open/close cycles 5->4->5 verified.
- Steam's launch options for app 322290: 0 = launcher, 1 = "Skip Configuration
  and Play" (game.exe /skip). The MFC launcher renders on the Frame.
- vrpreferences.json is loaded by SteamVR only for VR titles (Forefront, HL:A
  logged; Gurumin never), so it is not shipped; the runtime recommends 1728.
- Measured without probes: 72 pairs/s at both 1728 and 1440 per eye in the
  new-game intro; game ~55% CPU, host ~5-10%. Earlier low figures were caused
  by the probe's BMP dumps. Spin waits (Sleep(0)) used a full core each under
  FEX; on Arm64 standalone the waits now sleep after 50 spins. PC loops are
  unchanged.
- Frame controller: profile /interaction_profiles/valve/frame_controller_valve;
  SteamVR generated steam.app.322290_frame_controller binding JSON matches the
  suggestion. New Input bits (X, Y, Start, Back, D-pad) map to DIJOYSTATE
  buttons and the POV hat; existing bits/ABI unchanged.
- Hands-on: the user played the 1.3.0 release files on their Steam Frame and
  confirmed view, HUD, movement, camera, all buttons, D-pad and recenter.

## 2026-12-10: costume look (transmog)

Static evidence (Steam 1.4 game.exe, image base 0x400000, cross-checked with the
JP decompilation's `Costume_LoadPlayerModel` 0x1003b6e0 = EN 0x603180):
- Costume id: script global 2501 at VA 0x1335398 (RVA 0xf35398). Unlock word:
  VA 0xa207c4 (RVA 0x6207c4); the same bit table as JP (1-5 = 0x1..0x10, 6 needs
  0x17, 8 = 0x40, 9 = 0x80, 10 = 0x20, 11 = 0x100, 12 = 0x200); 7 needs
  SeasonalEvent 0x5c0aa0 == 2.
- The player's model name is built by one CRT sprintf (0x7e3bbe) per site:
  `call` at 0x603391 in Costume_LoadPlayerModel and at 0x631ee7 in the field's
  first frame (the menu preview model "tsm_lpminiFChar"). Arguments are
  (out[0x100], "%s%d.it3" / "%sa1.it3" (11) / "%sa2.it3" (12), base 0xf38345
  "char02b", costume). The "%sa.it3" call (0x60321e, no-name state) is left
  alone.
- Every ability reader uses the global itself (effect scaling 8/11/12, water
  safety 12, helmet refusal 6/8/11/12, Popon scope/claws/faces, face variant
  and voices). The hook rewrites only the two sprintf rel32 targets, so the
  global and all of those stay with the equipped costume. Popon (6) is excluded
  both ways: char_attach looks up scop-2pt/scop-3pt and face_anim loads the
  "14" faces by costume id. The rel32 is patched only when it still targets the
  stock sprintf (another mod's change is left alone).
- EN game.exe has DYNAMIC_BASE; all addresses go through gameBase + RVA.

Runtime evidence (E: test install, mod build of this change, CostumeLook=12):
- Log: both calls redirected; title model `equipped=0 look=12 model=0` (the
  Swimsuit bit 0x200 was clear in this PC's unlock word 0x51ff, so the
  equipped model was kept). With 0x200 set in memory for the test, the user
  loaded a Leopard Suit save: `equipped=11 look=12 model=12`; Parin was drawn
  in the Swimsuit, the costume global read 11 and the Leopard drill effect
  stayed active. Screenshot kept privately.
- Launcher: More settings shows "Parin's costume look" with 19 entries (PSP
  models present); choosing Swimsuit, Apply, Close logged `costumeLook=12
  saved=1` and wrote `CostumeLook=12`.
- Steam's launch of app 322290 starts the G: library copy; the E: copy was run
  directly with a temporary steam_appid.txt. Game files, INI and saves were
  restored to their backed-up hashes afterwards.

## 2026-12-10: costume look voices

Request: costume lines and sounds follow the chosen look; stats stay with the
equipped costume.

Static evidence (EN game.exe and the PSP Outfits dinput8.dll, which has symbols):
- Voice variant byte VA 0xbc8872 (RVA 0x7c8872) selects the attack voices. The
  game sets it on model loads from costume+helmet pairs: 1+0x38 -> 1,
  5+0x28 -> 2, 2+0x39 -> 3, 4+0x25 -> 4, 3+0x3d -> 5, Popon 6 -> 6. Helmet item
  VA 0xf382ac (RVA 0xb382ac).
- Player voice wrapper VA 0x6e05d0 (RVA 0x2e05d0), cdecl (id, position,
  volume): checks the mute byte 0xbc87a7, then calls Sound_PlayEffect 0x63fc10.
- The PSP Outfits mod hooks (MinHook) RVAs 0x1fd1b0 (script values/unlocks),
  0x203180 (model reload), 0x246bb0 (equip), 0x2e05d0 (voice), 0x3a31f0
  (resource path: costume 14 spscop.it3 -> spscop2.it3) and 0x3a5ca0 (name map:
  costume 14 Drill -> Samurai Sword); code caves turn `cmp [costume],6` checks
  into 6-or-14, so the Samurai (14) uses Popon's scope parts by costume number.
  It is excluded from the look like Popon.
- PSP unlocks: 13-17 = bit (costume-3) of the unlock word (0x400..0x4000);
  18 needs SeasonalEvent == 1. PSP voices: with variant byte 1 and costume
  13-17 wearing helmet 0x15/0x2e/0x3e/0x2a/0x2d (or 18 with any helmet), ids
  0x97..0xa5 become id + costume*15 + 0x26a. The PSP mod hooks at
  DirectInput8Create, before the first model load.
- The mod sets the variant byte from the look each presented frame, and hooks
  the voice wrapper at the first model load (so it runs before the PSP hook);
  during that call the costume global reads as the look, then is restored.

Runtime evidence (E: test install with the PSP Outfits mod, CostumeLook=13):
- Log `voice hook=0 pspOutfitsMod=1`; title `equipped=0 look=13 model=0
  unlocked=51ff` (Vampire locked on this PC). With 0x400 set in memory, the
  user loaded the Leopard save: `equipped=11 look=13 model=13 unlocked=55ff`;
  Parin was drawn as the Vampire with the costume global at 11 (screenshot kept
  privately). An earlier run that set the bit later kept the Leopard model.
- With helmet 0x15 written in memory, the variant byte went 0 -> 1 once the
  game window was in front (the game does not present frames in the
  background), and the user heard the voice lines when attacking.
- Game files and INI were restored to their backed-up hashes afterwards.

## 2026-12-10: PSP costume voices, helmet rules, Samurai look

Static evidence:
- The PSP Outfits mod (dinput8.dll, symbols) only remaps voices when the
  loaded map has SE rows 964..1053 named pspv1331..pspv1420 (voiceTableReady
  reads SE entry slot*64 at VA 0xfabf00, name and loop == 0). The installed
  bin\map.itm (Script Fix, 2026-10-28) has no such rows (max id 963); only the
  older bin\map.txt (Script Fix 10-20) did. So no PSP outfit voice played, and
  the 1.5.x look hook set variant 1, which without the remap is the Monkey Suit
  voice set.
- SE table: 1100 entries of 64 bytes (name[32], loop, distance, 2 flags); the
  map version word 0xfbd200 follows slot 1099, and the per-slot cache
  0x9e26a8 is cleared with memset 0x898 (1100 shorts). The mod writes the 90
  pspv rows (only into empty slots, only if the pspv wavs exist) and 43 rows for
  new vse20-31 files in slots 1054..1096; rows already in the map are reused.
- PSP BOOT.BIN (plain MIPS ELF): voices for variant >= 7 are SE 1136 +
  variant*15 + n (0x35f74); Char_WearHelmet (0x49a1c) sets the variant to the
  costume for 8, 12 and 18 always, and for 7+0x2f, 9+0x2b, 10+0x2c, 11+0x30,
  13+0x15, 14+0x2e, 15+0x3e, 16+0x2a, 17+0x2d. PSP SE rows 1241..1330 give the
  file names for 7..12 (vse31, vse21, vse22, vse27, vse20, vse26 plus shared
  vse01/vse02 lines); all are in the PC wav folder.
- Helmet refusal reads the costume in three places: item use 0x5b2cda
  (`mov ecx,[costume]`, item offset in edi), the equip script command 0x615507
  and 0x615536 (script global getter 0x5ec240(0x9c5)), and the model load's
  helmet removal 0x6035fc. Each now calls a stub returning the costume shown
  (Leopard + Headdress 0x30 allowed, Santa read as Swimsuit). The PSP mod's cave
  at 0x5b2cfd (refusal list 8/11/12 plus 18) reads the stub's ecx.
- Samurai: the PSP mod turns `cmp [costume],6` at 0x640602, 0x64073e,
  0x6408a2, 0x64097d, 0x631f5b, 0x632007, 0x633721 (hand tool model, scope
  nodes, glow effects) and 0x61762e, 0x618ecf (script effects) into "Popon or
  Samurai"; with the Samurai look these calls go to stubs testing the costume
  shown. 0x5aa859 and 0x5aabb3 (Popon's drill energy) stay equipped. Its
  resourcePath hook (0x3a31f0, callers 0x64065f, 0x640943, 0x631fb5) swaps
  spscop.it3 for spscop2.it3 for an equipped Samurai; a hook on top does the
  same for the look. Its nameMap text (Drill -> Samurai Sword) stays equipped.

Runtime evidence (E: test install with the PSP Outfits mod, Leopard save):
- Log: `PSP rows=90/90 added=1`, `Kimono..Swimsuit rows added=43`, ready for
  7..18; helmet checks and equip calls patched.
- Princess look (15): first build refused the Crown (the equip command path);
  after patching 0x615507/0x615536 the user equipped the Crown over the
  Leopard Suit, helmet 0xf382ac = 0x3e, variant byte 1 (screenshot kept
  privately).
- Samurai look (14, unlock bit 0x800 set in memory): `Samurai look scope checks
  patched=9/9`, resource hook on; `equipped=11 look=14 model=14`. The user
  confirmed the sword and the Samurai lines with the Samurai Helm.
- Test install files restored to their backed-up hashes afterwards.

## 2026-12-10: costume file table, Script Fixes 10.20.2026

- README gained a table of each costume's model, voice files, helmet and file
  source, and the list of files the PSP features need.
- Tenome Script Fixes release 10.20.2026 (PSP Outfits zip, map.itm sha1
  f69b153f): SE rows 0-963 equal the installed Oct 28 map's; rows 964-1053 are
  pspv1331..pspv1420; rows 1054-1099 are empty. The mod keeps existing pspv rows
  and adds the 43 Kimono..Swimsuit rows from 1054, so the two do not overlap.
- The PC wav folder also has vse23/24/25/28/29. In the PSP map these are the
  PSP outfits' rows (vse28 1331-1345 Vampire, vse24 1356-1360 Samurai, vse25
  1364-1375 Princess, vse23 1376-1390 Armor, vse29 1394-1405 Witch). They differ
  from the pspv files (pspv1331 != vse28_00). Not used yet.

## 2026-12-10: PSP outfit voice setting, Samurai Sword name, locked labels

- Voice language: PSP USA ISO `vag` (English) and `vag_jp` durations: vse28_00
  1.23 s / 0.60 s, vse23_00 0.68 s / 0.33 s. The PC wav vse28_00 is 1.23 s and
  vse23_00 0.68 s (English); the installed pspv1331 is 0.59 s and pspv1376
  0.33 s (Japanese PSP Outfits zip). The PSP map rows 1331..1420 give each
  outfit's 15 names; Santa's vse32_00..03 are on neither ISO.
- `PspOutfitVoices=1` adds rows for the English sets (only when all 15 files
  exist) into free slots from 1054, then gaps below 964. Run (E: install,
  Witch look over Leopard): `rows added=85, English PSP outfit sets=5,
  ready 7-12=111111 13-18=111111`.
- Name map 0x7a5ca0 (cdecl slot, from, to): Costume_LoadPlayerModel calls slot
  1 (return 0x6033df); the PSP mod's nameMap, for costume 14, sets slot 2
  Drill -> Samurai Sword, slot 3 (from) -> Samurai Sword and slot 1 drill ->
  samurai sword, else clears 2 and 3. A hook on top does the same for the model
  loaded. Not yet seen in game.
- The game writes `KnownCostumeUnlocks` (unlock word, decimal) to the INI when
  it changes; run wrote 20991 (0x51ff). The launcher marks costumes whose bits
  are missing as "(locked)".

## 2026-12-10: Samurai look crash at the title screen

- Report: the game crashed right after the settings window once the Samurai
  was unlocked (test system.sav, unlock word 0x7fff) with CostumeLook=14.
  WER: game.exe c0000005 at RVA 0x3bda24 (Packs unpacker 0x7bd990, source read
  past its data).
- Reproduced on the E: copy (Diagnostics=1): `model=14 ... map=1`, then the
  fault while LoadIt3 (0x7584f0, from Costume_LoadPlayerModel 0x603500)
  unpacks char02b14.it3. The same model loads in play (map 12), and the
  Princess model (char02b15.it3, larger) loads at the title. Turning off the
  name hook, the resource hook and the scope checks did not help.
- Fix: on maps 0 and 1 (the title) the Samurai look shows the equipped
  costume. Run: title `look=14 model=0 map=1`, save loaded `model=14 map=12`,
  no fault, Parin drawn with the sword.

## 2026-12-10: Seasonal outfits all year

- The closet's Kimono entry reads ch[2089] (RVA 0xf34d28), set by the scene
  start (0x6b16e0) only on January 1-3 and reset on every scene load. The PSP
  Outfits mod's KaguTest(99993) hook writes ch[437] (Santa, RVA 0xf33358) only
  on December 24 from 19:00 and December 25.
- `SeasonalOutfitsAllYear=1` sets both flags every frame (Santa only with the
  PSP Outfits mod) and again after KaguTest(99993) (0x5fd1b0, MinHook, installed
  only when the option is on).
- Run (E: copy, UNLCK save, unlock word 0x7fff): `Seasonal outfits all year:
  closet hook=0 pspOutfitsMod=1`; in play (map 2) ch[2089]=1 and ch[437]=1.
  ch[432..436] read 1,1,1,0,1: Armor (ch[435]) was 0 although the save set it
  to 1, so something rewrites it (not this option). The closet menu itself was
  not opened.

## 2026-12-10: Seasonal outfits can be worn

- Report: with Script Fixes 10.20.2026 and Seasonal on, choosing the Kimono
  ran the change but kept the old outfit; the PSP outfits closed the menu.
- PSP outfits: the Script Fixes closet (#Script:00867) lists choices 14-19 but
  has no `ch[50] == 14..19` handlers. The PSP closet (binc\scr0867) has
  `KaguTest(20070, 13..18)` for them (20070 = VALUE_SET_COSTUME). Script fix,
  outside this mod: build\closet-fix\map.txt / map.itm (release map.itm plus
  the six handlers).
- Kimono: Costume_LoadPlayerModel (0x603180) resets costume 7 to 0 unless
  SeasonalEvent() (0x5c0aa0, its only caller in game.exe, return 0x6032cc)
  returns 2. Santa: the PSP mod's reload hook (dinput8 `reload`, on 0x603180)
  resets costume 18 to 0 unless SeasonalEvent() returns 1 (it calls the game's
  function through a pointer). With the option on, a MinHook on SeasonalEvent
  returns 2 for the loader's call and 1 for calls from dinput8.dll; other
  callers get the real date.
- Run (E: copy, closet-fix map.itm, UNLCK save): `closet hook=0 date hook=0
  pspOutfitsMod=1`; Samurai (14), Princess (15), Witch (17), Kimono (7) and
  Santa (18) equipped and drawn (log `model=` lines; user confirmed Santa).

## 2026-12-10: Sharp text (TrueType font at output resolution)

Static evidence (EN game.exe; JP Font_Init 0x101455d0 = EN 0x7a1b50 from
gurumin-decomp's jp_en_map_full.tsv):
- Font object VA 0xda747c (Font_Init's only caller 0x609f70). Fields: +0xc
  32 slot buffers (640-texel stride, ARGB4444), +0x8c 32 cached strings
  (0x100 each), +0x208c slot texture resource numbers ("tex00".."tex31",
  0x71c5b0(name, 640, 32)), +0x210c age, +0x218c colour, +0x220c key float,
  +0x228c width, +0x230c height, +0x238c ddfont8 records (null: GDI fallback),
  +0x2390 second table (used for 0x818f), +0x2398 digit width.
- Draw entry points 0x78fa70, 0x78fd50, 0x790350 (thiscall on the object):
  look up (string, colour, key) in the 32 slots; on a miss pick a random slot,
  rasterize with 0x7a2790(buffer, 0, 0, text, colour4444, 0), upload with
  0x77d2e0(0, 0, width+4, 18, 0x500, buffer) and draw the quad with sprite
  0x78ae20 (UV 0.5/640..(w-0.5)/640, 0.5/32..17.5/32) or, clipped, 0x71d180.
- Rasterizer 0x7a2790: '0'-'9' -> full-width digits advancing the digit width;
  '-.:!?<>()|^'' -> fixed codes; '_' 1 texel; '[NN' colour; 'sNNN' moves to
  NNN*1.13636; ' ' -> 0x8140 (5 texels transparent, advance 6); A-Z/a-z ->
  0x8260+/0x8281+; else two bytes Shift-JIS. Blit 0x7a3720: record index
  (code-0x8141)*72 words (0x1c0 fallback), width bits 9..13 of word 3, fixed
  widths 4 (0x8143/0x8144/0x8166), 10 (0x8149), digit width (0x824f-0x8258);
  advance width+1. src/sharp_text_layout.hpp replays this walk.
- The slot resources have entry[7] set: 0x7a58b0 binds the device copy kept by
  0x7a11e0 in the table at VA 0x21ff508 [entry[5]], not entry[0].

Implementation: MinHook on 0x7a2790 (only with SharpText=1) calls the game's
rasterizer, replays the layout (its width must equal the game's return value,
else the slot keeps the bitmap), and renders the glyphs with GDI
(ANTIALIASED_QUALITY, cell height 17*scale) into a 640*scale x 18*scale
A8R8G8B8 managed texture per slot; scale = ceil(output height / 480), capped
by MaxTextureWidth and 8. Each DrawPrimitiveUP whose stage-0 texture is a slot's
device texture is drawn with the sharp texture (V scaled by 32/18, linear
filtering, clamp) and the game's texture and sampler states are restored.
Full-width Latin forms are kept when the font has them about as wide as the
bitmap glyph (MS PGothic), else drawn as ASCII; runs of glyphs keep the font's
advances, spread by 0.8-1.3 to the game's span, from the line's left edge.

Runtime evidence (E: test copy, 1920x1080 borderless on a 2912x1638 desktop,
Diagnostics=1; logs and zooms in build/sharp-text-test-backup):
- SharpText=0: no hook installed; main menu and the opening subtitle
  ("...live with you. Remember?") show the blocky 17-texel font.
- SharpText=1, MS PGothic: `Sharp text hook=0`, font used "MS PGothic"
  (logged in Japanese) scale=3 fullWidth=1; every line `ok=1`, no layout
  mismatch in five runs; text quads 38 px high for 17 rows (2.25 px per texel).
  Main menu, Motoro's hint bubble, the opening subtitles ("You must be
  tired."), Hyperbolic's speech bubble and the HUD name are crisp with the
  original shapes and positions.
- First build compared against entry[0] and never substituted (managed=1);
  second build centred each glyph in its box (uneven "Ite m"); fixed as above.
- Segoe UI: the first test read U+00FF instead of U+FF21 (escape lost in an
  edit), so font-linked em-wide forms overflowed; after the fix ASCII glyphs,
  runs across spaces and the left edge read correctly ("Start New Game",
  "Confirm Name").
- One Segoe run ended silently about 11 s after start with no fault record or
  log entry; the relaunch and later runs did not repeat it. Not explained.
- Test copy files, %APPDATA%\FALCOM\GURUMIN\config.ini and system.sav
  restored to their backed-up hashes afterwards.

Follow-up: text outside Shift-JIS (full Unicode) needs the scripts and the
layout to carry other characters; out of scope here.

## 2026-12-10: Custom text fonts (fonts folder, every installed font)

Implementation: `sharp_text::loadFontFolder()` adds every .ttf/.otf/.ttc in
`fonts\` next to the executable with AddFontResourceExW(FR_PRIVATE) (wide
paths; once per process), from the sharp text hook's install and from the
launcher before it lists fonts. The launcher lists every TrueType/OpenType
family (EnumFontFamiliesExA, raster fonts left out) through
`orderSharpTextFonts`: the ten preferred fonts first, the rest alphabetically,
vertical '@' families and names over 31 characters left out.

Runtime evidence (E: test copy, 1920x1080 borderless; logs in
build/custom-font-test-backup):
- Test font: a copy of DejaVu Serif with its name table rewritten to the family
  "Gurumin Test Serif", which no installed font has, in `fonts\`.
- Log: `fonts folder files=1 faces=1`, `hook=0 font=Gurumin Test Serif`,
  `font requested=Gurumin Test Serif used=Gurumin Test Serif scale=3
  fullWidth=0`; no layout mismatch. In town the name tag, speech bubble and
  HUD name are drawn in the serif face (user screenshot).
- Launcher list (same enumeration in a test program, before/after the private
  load): 997 -> 998 families, "Gurumin Test Serif" in alphabetical place.
- On a Japanese system code page MS PGothic enumerates under its Japanese name
  (the first list put it last and showed it twice). Preferred fonts are now
  looked up by name and their reported names hidden from the rest; the list
  starts with MS PGothic and has no duplicate.
- The launcher dialog itself was not opened (its tab control needs real mouse
  input); the game was started from it with the INI set directly.
- Test copy, config.ini and system.sav restored to their backed-up hashes;
  the test font and steam_appid.txt removed.

## 2026-12-10: HD texture packs and texture export

Implementation (`src/textures.hpp`, pure helpers in `src/texture_pack.hpp`):
- Hooks: Texture_LoadIti 0x736f60 (records the file name of the texture being
  loaded) and TextureObject::Create 0x71c410 (swaps in the pack image, falls
  back to the original on failure). The size limit (0x800) in Create is raised
  to the device's maximum (capped at 8192) only when a larger image arrives.
- Buffers handed to Create are 24-bit BGR (0x77d950 packs byte 2 as red) plus an
  optional alpha buffer; pack images are read with WIC and converted.
- Quality: 0x77d950 builds R5G6B5/A4R4G4B4 system-memory textures with one
  level, and 0x7a11e0 copies them to a DEFAULT-pool texture of the same format
  on first use. For replaced textures only, the upload hook builds an
  X8R8G8B8/A8R8G8B8 texture with a full box-filtered mip chain and fills the
  same object fields; the device-copy hook passes its format and level count
  to the device CreateTexture hook so UpdateTexture matches. A MIPFILTER NONE
  request becomes LINEAR once such a texture exists (the game's own textures
  have one level, so nothing else changes). The copy budget still counts
  w*h*2 bytes for them.
- Export (Textures=2, background thread): IT3 MAT4 chunks (gpack-compressed
  0x180-byte records, texture names at +0x40/+0x100) give each texture's
  models; raw ITI types (0/1 and the raw copy after the JPEG in 888/889) are
  decoded directly; packed 666/667 ones are written when the game loads them.
  Groups: character base names, cfNN faces, mp_XX maps, a name-prefix table,
  then the models' groups ("Shared" when several).

Runtime evidence (E: test copy, 1920x1080 borderless):
- Export: models=952, textures=1105, written=1030, packed=75 (written as the
  game loaded them); Parin's texture red (the first build had red/blue swapped).
- Test pack `TestPack` with char02b2 at 4x (1024x1024, green grid drawn on it)
  and gf04_00 at 4x with its channels rotated. Log: `32-bit mipmapped upload
  hooks=0,0`, `char02b2 256x256 -> 1024x1024 from pack "TestPack" (32-bit,
  mipmapped)`. The attract demo shows Parin with the green grid and correct
  colours; no errors in the log. gf04_00 was not reached (the screen was
  locked, so no key input reached the game past the title).
- Review fix: replacement images are checked against the size limit from
  their header before any pixel memory is allocated, and running out of memory
  keeps the original texture instead of unwinding out of the hook. A
  16384x64 PNG for char02b2 logged `cannot use char02b2 from pack "TestPack"
  (16384x64, limit 8192); original kept` and the game ran on.

### Native texture fallback

The stock texture creator (0x71c410) allocates and copies pixel buffers before
calling the native upload. A successful system-memory upload does not guarantee
the later GPU copy (0x7a11e0), which can fail while allocating its cache entry
or during UpdateTexture. The stage-0 binder (0x7a58b0) also ignores SetTexture's
return code. Keep the original system-memory texture and its normal device-cache
copy. Associate a managed 32-bit mip chain with those resources using D3D
private data so the replacement follows their lifetime. Only substitute at
SetTexture, where a rejected bind can immediately retry the native texture.
Native dimensions and sampler settings stay reusable for the original.
## 2026-12-10: Unattended in-game tests

Implementation: `src/autotest.hpp` (player), `src/autotest_script.hpp`
(parser, unit tested), `tools/autotest.ps1` (runner), `tools/contact_sheet.py`.
- Input goes through the game's pad poll (0x7ae330, RVA 0x3ae330): the same
  detour as the free camera and VR, or a hook of its own when those are off.
  `UseGamepad` (RVA 0x1df37c8) is forced on, as VR does. Buttons are the
  DIJOYSTATE bytes at +0x30 (A B X Y LB RB Back Start LS RS LT RT).
- Shots: the back buffer is copied through a non-multisampled render target to
  system memory before Present and written as PNG with WIC.
- The map name (RVA 0x527110) is logged when it changes; `until map` waits on
  it. The game mode at RVA 0x620814 reads 0 on the title and main menu, 10 in
  the save list and 1 in the field.

Findings (E: test copy, 1920x1080 borderless, screen locked during the runs):
- Pad A works as Enter on the title, menus and save list. Menus follow the left
  stick (a 0.15 s push moves one row); the D-pad (POV) does not move them, and
  posted mouse messages are ignored (the game polls the mouse itself), so the
  script language has no click command.
- `tests/autotest/gameplay.txt` reaches the field (map mp_020, the UNLCK save
  the list opens on) about 18 s after start, and a 1.5 s push forward walks
  Parin forward. Every run restored the game folder and save files to their
  backed-up hashes.

## 2026-12-10: Supersampling (RenderScale)

Implementation: `src/supersampling.hpp`, `applyModernResolution`, the device
and reset hooks, and the present hook.
- The game's resolution globals (0x508b0c/10, square target edge 0x1de480c)
  get the scaled size, so the scene, HUD and sharp text all render larger; the
  game sees a larger screen and nothing else changes.
- The mod creates a second swap chain at the window size and presents through
  it: StretchRect of the back buffer (resolved first when multisampled) with a
  linear filter, which is an exact 2x2 box at 200%. The window sizing code and
  autotest shots use the window size.
- Exclusive fullscreen cannot have a larger back buffer, so with RenderScale
  above 100 the game's fullscreen flag (0x1de4c40) is cleared before the
  device is created, as VR does: a borderless window of the same size.
- The size must fit the device's texture limit (at most 8192); otherwise
  supersampling stays off with a log line.

Runtime evidence (autotest `tests/autotest/dialogue.txt`, E: test copy, 1920x1080,
game MSAA 8x): `Resolution requested=1920x1080 effective=3840x2160`,
`CreateDevice 3840x2160 windowed=1 msaa=8`, `Supersampling: 3840x2160 rendered,
1920x1080 shown, chain hr=00000000`; the field shot has the full scene and HUD
in place with smoother outlines than RenderScale=100. Not checked: the mouse
pointer in menus (the harness cannot move the mouse).

## 2026-12-10: Soft shadows (ShadowSoftness) and the start-up shadow depth

Implementation: `src/soft_shadows.hpp`, `shadowAllocateHook` in
`src/shadows.hpp` (records the shadow0..9 target handles), the SetRenderTarget
hook in `src/display.cpp`.
- When the game switches render target 0 away from one of its shadow targets,
  that silhouette is finished. The mod copies it to a 512 (Soft) or 256
  (Softer) texture, runs a horizontal and a vertical 5-tap box pass there
  (fixed-function, TFACTOR 1/5 per tap, additive), and stretches it back with
  linear filtering. The device state is saved and restored with a state block.
- Common depth (0x21a35f4) is created by two native calls: 0x79d3e1 at
  start-up (return RVA 0x39d3e4) and 0x7a4155 (return RVA 0x3a4158). The
  shadow code only recognised the second, so at 1920x1080 with
  ShadowResolution=2048 the depth stayed 1920x1920 and dynamic shadows fell
  back ("common depth is not an adequate compatible shadow surface"). Both
  return addresses are now accepted.

Runtime evidence (autotest `tests/autotest/gameplay.txt`, E: test copy,
1920x1080, ShadowResolution=2048): `Depth 2048x2048`, ten `Shadow target
shadowN ... actual=2048x2048`, no fallback line; with ShadowSoftness=2,
`Soft shadows: level 2, blurred at 256 texels`. The old man's shadow in mp_0C0
has stair-stepped edges with 0 and a smooth penumbra with 2.

## 2026-12-10: Sharp text size and edge (SharpTextSize, SharpTextEdge)

Implementation: `src/sharp_text.hpp` (`prepareGdi`, `letterTop`, `render`),
`sharpTextEdgeAlpha`, `sharpTextLineHasEdge` and `sharpTextOverEdge` in
`src/sharp_text_layout.hpp` (tested in `tests/settings_test.cpp`).
- Size: the GDI font height is the 17-row cell times the percentage. Larger
  letters keep the 100% baseline where they fit in the 18-row texture; the top
  never moves above the font's internal leading. The horizontal placement is
  unchanged (runs are still fitted to the game's spans).
- Edge: from the letter coverage, a square dilation (outline, about one screen
  pixel) or a copy moved one game texel right and down (drop shadow), black,
  composited under the letters in the slot texture.
- The game draws menu text twice: a darker copy (colour 0x0a62, luma about 114)
  offset under the real line (0x0fff or 0x0edb), seen with Diagnostics=1 on the
  main menu. Outlining both gave a doubled contour, so only lines with luma of
  at least 160 get the edge.

Runtime evidence (autotest to the main menu and save list, E: test copy,
1920x1080, Segoe UI): `Sharp text font ... size=110% ... top=-4 ... edge=1`;
the save list with Outline shows single black contours, Drop shadow a dark
offset, and SharpTextEdge=0 matches the earlier sharp text.

## 2026-12-10: Characters beyond Shift-JIS (text\characters.tsv)

Implementation: `src/unicode_text.hpp`, `src/unicode_text_map.hpp` (parser and
placeholder codes, tested in `tests/settings_test.cpp`), the code lookup in
`sharp_text::render`, `tools/unicode_text.py`.
- Font records (dumped at runtime): the font object is a static at RVA
  0x524d68 (the `this` of the rasterizer 0x7a2790), its record table pointer at
  +0x238c. A record is 72 words: 4 header words (word 3 holds the width in bits
  9-13), then 17 rows of 8 bytes, 16 pixels of 4-bit coverage, the leftmost in
  the low nibble. 'A' (0x8260) ends at row 12, so the baseline is row 13.
- The table covers 0x8141..0xbc09; codes CP932 leaves unassigned there
  (0x84bf-0x84fc, 0x85xx, 0x86xx, 0x879d-0x87fc, 0x8840-0x889e; 628) hold a
  default blob of width 8. The mod draws each mapped character into its record
  with GDI (MS PGothic bold, then Arial, Segoe UI, Tahoma if the glyph is
  missing) at the 17-row cell, once per record table (checked every frame).
  Bold GDI advances equal the bitmap font's widths (A 12, a 9; normal weight
  gives 11 and 8), so the bold advance is the stored width.
- Sharp text maps placeholders to their characters before MultiByteToWideChar
  (which rejects them), so its layout check matches the game's.
- Patching a string in gurumin.exe does not work for tests: the PSP Outfits
  mod in the test copy then refuses to start ("requires Steam 1.4"). The test
  script pokes the text into the loaded .rdata instead (RVA 0x44a70c
  "Continue", 0x4496f8 "Item List").

Runtime evidence (autotest `tests/autotest/unicode_menu.txt` with
`tests/autotest/characters.tsv`, E: test copy, 1920x1080): `Unicode text: 3 of
3 characters drawn into the font (baseline row 13)`; the main menu shows
"Mañana" and "Über ß" in the bitmap font and in sharp text (Segoe UI), spaced
like the surrounding letters.

## 2026-12-10: More settings in groups

`moreGraphicsProc` in `src/launcher.hpp` places its 16 rows in four group boxes
in two columns (dialog 572x250 DLU instead of 288x550). Row numbers, combo ids
(6110 + row) and the Apply handler are unchanged; group boxes are created after
their rows so they stay behind them. Checked with `build/launcher_capture.ps1`
against the E: test copy: all groups, combos and the note render without
overlap.

## 2026-12-10: In-game settings overlay

Implementation: `src/settings_overlay.hpp`, `src/settings_overlay_menu.hpp`
(menu logic, tested in `tests/settings_test.cpp`), `padPollFilters` and
`hookPadPoll` (the pad poll 0x3ae330 is now shared by the camera hook, the
autotest and the overlay; without the free camera the overlay or the autotest
hooks it once).
- Input: the game reads the keyboard with GetAsyncKeyState, GetKeyState and
  GetKeyboardState (imports of gurumin.exe) and the pad through 0x3ae330.
  While the panel is open the three APIs report no keys to the game and the
  pad state is neutral (axes 0x8000, POV -1, no buttons); the overlay reads
  the originals and the pad state from before the filter. After closing, the
  game stays blind until every overlay key is released, so the B or Esc that
  closed it does not reach the game.
- Drawing: GDI text into a DIB, a managed A8R8G8B8 texture, one alpha-blended
  quad on the back buffer in the present hook (own BeginScene/EndScene, a
  D3DSBT_ALL state block and the previous render target restored), before the
  autotest's frame capture.
- Live settings: AntiAliasing, ShadowSoftness, UIFiltering, WorldFiltering
  (read per draw), SharpTextSize and SharpTextEdge (new lines; the GDI font is
  rebuilt when the size changes), FreeCamera, CameraOutOfTownOnly and
  InvertCameraY (only when the camera hooks are installed). Save writes only
  these keys.
- Autotest fix: saving a 1080p PNG stalls a frame for a long time; the step
  after a shot counted that time, so a 0.3 s press could end before the game
  polled the pad. The step now starts after the save.

Runtime evidence (`tests/autotest/settings_overlay.txt`, E: test copy, 1920x1080):
`Settings overlay: opened`, `Shadow edges = 1`, `closed`; Parin stays in
place while the stick is pushed with the panel open and walks after it closes.
With FreeCamera=0 and SharpText=0: 6 rows, the pad hooked by the overlay,
`save ok=1` and "Saved to GuruminModern.ini" on the panel; the runner restored
the INI (hashes match).

## 2026-12-11: Mod files (replacement folder)

Port of the gurumin-decomp JP mod's `mod\` folder (`docs/MODDING_FILES.md`) to
the EN Steam game. Implementation: `src/mod_files.hpp` (Windows side),
`src/mod_file_rules.hpp` (names, folder lists, open modes, `.itm` and `.de2`
checks; tested in `tests/settings_test.cpp`).
- EN entry points: the game's CRT is linked into game.exe; `_fopen` 0x7e2dfd
  and `_fopen_s` both call `__fsopen` 0x7e2d39 (cdecl(path, mode, share),
  prologue `6a 0c 68 .. .. .. .. e8`), hooked at RVA 0x3e2d39. Music and voice
  streams go through winmm `mmioOpenA` (EN 0x7bf170 tries `<dir>.arc`, `.dat`,
  then the file itself); `Bgm_Play` 0x5a5500 reads the `.de2` header through
  fopen and the stream through mmio, so both are redirected.
- Other modules (the PSP Outfits `dinput8.dll` uses the Universal CRT
  `_wfopen`, which calls KernelBase directly) are covered by KernelBase
  `CreateFileA/W`, `GetFileAttributes(Ex)A/W`, `FindFirstFileA` and
  `FindFirstFileExW` hooks, for reads of paths in the game folder or relative
  paths, skipped while the game's own fopen/mmio is being handled.
- Install time: the game reads `test.dat`, fonts and menus before its launcher
  shows. The hooks are installed on the C runtime start-up's first
  `GetCommandLineA` (IAT swap from DllMain, restored on first call), outside
  the loader lock, with the saved settings; accepting the launcher applies
  changed settings again.
- No file checksum in EN: the JP Game_Startup checksums `map.itm` and
  `test.dat` (File_Checksum 0x101602d0); EN Game_Startup 0x609f70 has no such
  call (the Script Fixes replace `bin\map.itm` in place). `.itm` files still
  carry sum/xor and the loader refuses a mismatch; the cipher's key
  "GURUguruMinmIN_" (RVA 0x44f62c) and 64-byte table (RVA 0x44f5e8) are read
  from the game's memory. `.de2` keeps the name-keyed header check
  (de2_header.py); a failing header feeds the anti-tamper table. A replacement
  that fails either check is not handed to the game; the game's file is used.
- Texture packs: Texture_LoadIti reads the `.iti` through fopen, then the pack
  swaps pixels in TextureObject::Create, so a pack PNG wins over an `.iti` in
  `mod`. PNG/JPEG files in mod folders join the packs at the lowest priority.

Runtime evidence (E: test copy, 1920x1080, `build/modfiles-test/`, each run
restored by autotest.ps1 with hash checks; `game.exe` and `bin\map.itm` hashes
unchanged before and after):
- Baseline log run: 1,044 fopen and 27 mmio opens through the hooks, including
  `bin\map.itm`, `3ddata\*.it3/*.iti`, `bgm\*.de2` (fopen + mmio) and
  `wav\*.itm` (mmio).
- `mod\` with the Script Fixes (PSP Outfits) `bin\map.itm`, `char02b5.it3` as
  `char02b0.it3`, a magenta 64x64 `char02b1.png`, BGM03 re-headed as `BGM40.de2`,
  BGM03 unchanged as `bgm08.de2` and `MENU1A.itm` with one flipped byte:
  `map.itm <- mod\Script Fixes\bin\map.itm`, `char02b0.it3 <- ...`,
  `bgm40.de2 <- ...`, `Textures: char02b1 128x128 -> 64x64 from pack "mod"`,
  and "is not used ... the game's file is used" for `bgm08.de2` (header) and
  `MENU1A.itm` (checksums). The save screen showed Parin in the school uniform
  with magenta hair; the field loaded and the game kept running.
- PSP Outfits: with its 8 models moved from `3ddata` to `mod\PSP Outfits\` and
  `CostumeLook=13`, the save screen shows the Vampire outfit
  (`psp_look13_3ddata_vs_mod.jpg`). With all 98 of its files (models and
  `wav\pspv*.itm`) moved and `CostumeLook=15`, `char02b15.it3` and `spscop.it3`
  load from `mod` and the field loads. The PSP voices were not played in these
  runs. The files were restored to `3ddata`/`wav` (md5 checked).
- The fork's build (main after 1.8.0, its own texture code) gave the same
  replacement and fallback lines and `char02b1 ... from pack "mod"` in that run.
- Launcher: the Mods group with the Mod files row renders in More settings
  (`launcher_more_settings.png`); `mod\README.txt` is written on start.

Open: several runs stalled in game mode 50 (the opening) until the timeout,
with and without mod files, including the previous build (`dist\d3d9.dll`)
with no mod folder, while another application was running; not tied to this
feature. HD movies (2x/4x `.mmv`, gurumin-decomp
`docs/MOVIES_HD.md`) are a follow-up: `.mmv` files already open through fopen
(`3ddata\logo.mmv`), but larger frames need the movie decoder's size limits.

2026-12-11: HD movies and the AVI videos

- HD `.mmv` (src/movies.hpp): ported from gurumin-decomp `mod/src/movies.c` to the
  EN addresses (MmvPlayer::Open 0x7a8f90, DrawToTexture 0x7a8ec0, Close 0x7a9860,
  VideoSurface::CopyTo 0x7a3f90; memory at player +0x450). Test: `logo.mmv`
  upscaled to 512x320 with 1-pixel stripes, put in `mod\hdtest`: log "logo.mmv
  is HD x2", "texture 2048x1024 format 23 pool 2 -> 0"; the logo showed at its
  usual size with the stripes resolved, and the main menu was normal afterwards.
- AVIs: `op.avi` is XviD (XVID), `be.avi`/`ed.avi` are FMP4. Windows' Mpeg4s
  Decoder DMO lists XVID/DX50/MP4S... but not FMP4. A test graph that connects
  AVI Splitter directly to the DMO decodes all three (2698/3645/3081 frames);
  frame 1000 against ffmpeg: 48.0 / 41.9 dB PSNR.
- In game (PlayAVI, script builtin at 0x5ea2a4) with LAV installed: OpenFile
  succeeds with LAV Video Decoder, but the stream stops after the first frame
  and the game skips the video. With the DMO added to the graph before OpenFile
  (src/avi_decoder.hpp, CoCreateInstance import -> IAMMultiMediaStream::OpenFile
  hook): the video runs for its length and the frames reach the movie texture
  (sampled pixels lit), but the screen stayed black: the scene-movie draw
  (0x5d3194, sprite 0x78ae20 for mode 3) is never reached. The user also hears
  the music but sees no video in their install. The DLL now copies the movie
  texture (system memory, R5G6B5) into a managed texture and draws it
  letterboxed before Present while `[0x91f534] == 3` and the stream is open.
  Tested with a mod\ map.itm that plays `be.avi` and `op.avi` at New Game:
  credits and the opening showed full screen (`op_sheet.png`).


2026-12-11: Language packs (Japanese text and voices)
- JP vs EN installs: 92 `3ddata\*.itm` (cutscene scripts), `bin\map.itm`,
  `ddfont8.dat`/`ddfont8s.dat`, `it_107.iti`, `minigm.iti`, `test.dat`, 57 `.mmv`
  and `op.avi` differ (text set, 156 files); 1162 `wav\*.itm` (voices, same
  names). `bin\sound.itm` and `bin\gurumin.def` differ but are settings, not
  language. No two files share a name, so the mod-file loader serves packs.
- The EN game.exe runs the JP scripts and font unchanged: Japanese subtitles and
  speaker names in the intro, JP voices (`build\autotest\jp2\sheet.png`). Menus,
  difficulty help and button prompts are ASCII strings in the EN game.exe
  (e.g. "Start New Game" at file offset 0x4494c0) and stay English.
- The JP map gets the English Script Fix by a three-way line merge
  (`tools/port_script_fixes.py`): of 2054 changes, code changes apply as they
  are, reworded English lines keep the JP line, and the rest go through
  `tools/script_fix_japanese.tsv` (translate or drop; the debug-room joke
  scripts 1442 and 1444 stay JP). Re-encoded with itm_tool, the game accepts it
  (the encoder reproduces the original JP map.itm byte for byte).
- The font and map.itm load once, right after the launcher closes (log order),
  so the launcher's text language applies; the F9 text row only saves it for
  the next start, while voices switch at once.

- Fix (1.10.1): the first pack copied every differing file, and the title
  screen broke (logo blown up and cut off). Some 3ddata `.itm` are BMP pictures
  (trailer type 0), not scripts: `menu3.itm`/`menu3a.itm` (title screen) are
  twice the size in EN, as are `kb003s.itm`, `it_107.iti`, `minigm.iti`, the
  boss, gym/home/lake/park and `mosbe` banners and the `part*.mmv` story movies.
  The EN game.exe cuts them with EN coordinates. make_language_pack.py now
  leaves out every picture whose size differs from the English one (30 files);
  the 31 same-size pictures (speech balloons, window parts) stay. Title correct
  and Japanese dialogue in `build\autotest\jp3`.

2026-12-11: Ready-made language patches (make_language_pack.py --patch)
- The user's Steam bin\map.itm is already a changed one; the merge needs the
  original English map, so --english-map names it (with the game's changed map
  only 6 of 2054 changes merged).
- Patches checked in game (build\autotest\lang-*):
  - Korean text (from the Korean release, with its own ddfont8.dat): Hangul
    subtitles and a Korean title logo made at the English size. Works.
  - French PSP dub as voices with English text: plays through the intro. Works.
  - "French text": its map.itm is 94% Japanese lines (3422 of 3653) and its
    cutscene scripts are the Japanese ones; the game stops at the title with it.
  - Simplified Chinese text: GBK text, no font; the Shift-JIS font draws other
    characters (磊・罄).
- The Japanese text patch (Nov 2 2024) has a spare 3ddata\map.itm next to
  bin\map.itm; the loader matches by name only, so the tool leaves out files
  that are not in the folder of the game's file of that name.

2026-12-11: Simplified Chinese (GBK) packs and the kanji width fix
- The Steam Chinese patch's scripts are GBK; 59 of its 76 scripts also keep
  Japanese Shift-JIS lines: the cutscene editor's labels (`##0476,---,2,ｸﾛｽﾌｪｰﾄﾞ`,
  `カメラ揺れ`), which are valid GBK by chance. make_language_pack.py
  `--encoding gbk` keeps lines the English file has, `##....,---,` labels and
  lines that read as Shift-JIS with kana, and turns the rest into Shift-JIS.
  610 characters Shift-JIS lacks get spare codes, written to the pack's
  `text\characters.tsv` (the mod loads `languages\<text language>\text\
  characters.tsv` after the game's own). A pack can also use the kanji codes
  0x889f-0x9ffc its text does not use, for more than the 628 free codes.
- Drawing them into the 16x17 bitmap font: bold MS PGothic smears its
  embedded bitmaps (啊 became a blob), and YaHei at the cell height is small
  (库). Wide characters (>= U+2E80) are now drawn regular at a 16-pixel em
  (SimSun first, whose bitmaps have 1-pixel strokes, then YaHei, MS PGothic,
  Malgun Gothic), centred in 15 columns and rows 0-13.
- Game bug found on the way: the glyph blit 0x7a3720 gives the digit width
  (+0x2398) to codes whose stored value (trail byte high) is 0x4f82-0x5882,
  meant for the full-width digits 0x824f-0x8258, but it also takes every
  character with trail byte 0x50-0x57 (天 0x9356), so those were 10 texels
  wide and cut off, in Japanese too. Sharp text saw the different width and
  fell back to the bitmap ("layout mismatch", 5 texels per line). The DLL
  rewrites the 16-byte test at 0x7a3816 to also want the lead byte 0x82
  (checked against the original bytes first).

## 2026-12-11: PSP outfits without the DLL, custom outfits

Static evidence (the PSP Outfits dinput8.dll, MinGW with DWARF; its function
names: helper, equip, reload, voice, resourcePath, nameMap, refreshVoiceProfile,
voiceTableReady, supported, costumePatches):
- Exe gate: file size 0x5c0000 and SHA-256 4a27c727... after resetting the five
  resolution immediates and the "1920 x 1080" label (the stock file passes).
- Hooks: KaguTest 0x5fd1b0 (99022,n awards outfit 13+n: unlock bit n+10 through
  the game's 99992, ch[440]=1 "new clothes", no call of the original; after
  99993, ch[432..436] = unlock bits 10..14 and ch[437] = Santa date), equip
  0x646bb0 and reload 0x603180 (player 0: 13..17 need bit costume-3, 18 needs
  SeasonalEvent()==1; otherwise costume=0, anti-tamper copies refreshed by
  0x5f4650, the loaded-variant byte 0x1488067 set to ~variant so the model
  reloads; an equipped Santa takes the helmet off), voice 0x6e05d0, resource
  path 0x7a31f0 and name map 0x7a5ca0 (as already documented).
- Code patches: nine `cmp dword [costume],6` (7 bytes) become "6 or 14" (the
  seven scope sites of ScopeChecks and the drill energy rules 0x5aa859,
  0x5aabb3), the two ch[2501] sites 0x61762e (8 bytes) and 0x618ecf (9 bytes),
  and the helmet refusal set at 0x5b2cfd gains 18. The game has no costume
  range check or costume-indexed table; the unlock word is 16 bits (bit 15 free).

Change:
- outfit_rules.hpp (pure, tests/outfits_test.cpp): the PSP outfit table and
  outfit.ini parsing (Number 13..63, Name, Model, Unlock, Tool=popon,
  ToolModel, ToolName, Helmets=no, Voices, VoiceHelmet). outfits.hpp: reads
  outfit.ini files found by mod_files (first folder wins), model presence,
  dinput8.dll detection (its "Gurumin PSP Outfits" title).
- psp_outfits.hpp: without that DLL, hooks KaguTest (99022, 99993 as the DLL)
  and the model loader (an outfit that is locked, out of season, undefined or
  missing its model is taken off), patches the eleven Popon checks (visual
  sites follow the costume shown, the energy rules the equipped costume), and
  hooks the resource path and name map on the stock functions. The helmet
  rule reads an outfit with Helmets=no as the Swimsuit, which covers 0x5b2cfd.
- costume.hpp: voice tables sized for 64 outfits, custom voice sets, outfit
  models and tool names, any Tool=popon outfit takes the Samurai's paths.
- Launcher look list: costumes 0..63 that have a name and a model; a look
  number nothing defines gets its own item, so OK always has a selection.
- tools/psp_outfits_to_mod.py: copies the PSP Outfits zip's game files into
  mod\PSP Outfits (no DLL, nothing outside that folder).

Runtime evidence (private game copy, UNLCK save, gameplay.txt):
- Without dinput8.dll: `PSP outfits: Popon tool checks patched=11/11`,
  `Samurai look resource hook=0`, `name hook=0`, `model check=0 closet=0 Popon
  tool=1`; look 13 loaded at the title (`model=13 present=1`); custom outfit 20
  (Model=char02b5.it3) `model=20 (Uniform copy)`; the field loaded each time.
- With dinput8.dll: `Outfits: PSP Outfits dinput8.dll=1`, no native hooks,
  `pspOutfitsMod=1`, custom look 20 loaded, field reached.
- With this UNLCK save (costume 0) the field keeps the title's player model
  (the loader skips the reload); unchanged main shows the same. The Samurai
  look waits on the title maps, so with this save it shows from the next model
  load in play.
- Not tested here (needs the closet in play): equipping 13..18 natively,
  KaguTest 99022/99993, the reload check, Helmets=no, custom voices.
- Test conditions: the old mod_files test folder (Script Fixes map.itm, music
  replacements) made the game close cleanly (exit code 0) about 5 s after the
  save loaded, with every build, including unchanged main; with ModFiles=0 or a folder of outfit.ini files only, it did
  not. Not investigated further. The fork's main still has the pre-review
  mod_files.hpp (follows junctions), so the test copy's Loop junction was
  renamed .Loop for these runs.

PSP voices in both languages (2026-12-12): the pspv files of each PSP Outfits
download go in "PSP Voices English" / "PSP Voices Japanese" folders (any mod
folder); PspOutfitVoices=2/3 indexes the chosen one first, 0 uses loose pspv
files (mod or wav\) and only without them the English, then the Japanese
folder. The start-up index (before the launcher) now reads PspOutfitVoices too.
Steam copy, title runs: PspOutfitVoices=3 "90 PSP voice file(s) from the PSP
Voices Japanese folders", =2 and =0 the English folder; voices ready 13-18=111111.
2026-12-11: translated menus (text\menus.tsv)
- The menus, help lines and messages are ASCII strings in game.exe's .rdata,
  used through absolute addresses. Every use is in .reloc (HIGHLOW), so
  src/menu_text.hpp indexes the relocation sites in .text whose value points
  into .rdata, and points the sites of a translated string at the translation
  (Shift-JIS, or characters.tsv codes for other letters). Re-applying restores
  the English addresses first. Only for timestamp 0x553e3cc7.
- ASCII the text drawing (0x7a2790) does not read as one byte (`,` `/` `%` and
  others) would start a two-byte code, so translations write them full-width.
- tools/menu_strings.py lists the shown strings (189): relocation targets in
  .rdata that look like text, up to the JPEG library's copyright, minus file
  names, formats and log lines.
- The Japanese release keeps its menu text in bin\APP.dll; tools/
  menus_japanese.tsv takes its wording (134 lines; names left out, since the
  game may compare them). Checked in game: main menu, name entry, mouse hints.
- Windows message boxes get the same bytes, which only Japanese Windows shows.


## 2026-12-11: Mod files review fixes (PR #10)

Review of PR #10 asked for two changes in `src/mod_files.hpp`.

- Folder scan: `indexFolder` followed every sub-folder, so a junction or
  symbolic link back to a parent folder recursed until the stack ran out, before
  the game read its first file. Linked folders (`FILE_ATTRIBUTE_REPARSE_POINT`)
  are now skipped and logged, and the scan stops at `MaxFolderDepth` (16 levels
  below a mod folder). A mod folder listed in `ModFolders` may itself be a link.
- Mode reads: `activeMode` was written under the lock in `apply` and read
  without it by the CreateFile, GetFileAttributes and FindFirstFile hooks. It is
  now a `std::atomic<int>`; the unlocked read only skips work while mod files
  are off, and `replacementFor` checks it again under the lock before using the
  index. The lock (`stateLock()`, a re-entrant critical section) initialises
  itself on first use instead of in `apply`, and `apply` is split into
  `updateSettings` (state, under the lock) and the hook installation.

Evidence:

- `tests/mod_files_test.cpp` (includes `src/display.cpp`, like
  `native_render_test.cpp`) runs the real code on folders in `%TEMP%`. The scan
  finds `level1` to `level16` files but not `level17`, and finds nothing through
  a junction back to the mod folder or a junction to an outside folder. A
  replacement deleted after indexing falls back to the game's file. Six threads
  opened a game file through `fsopenHook` and `createFileAHook` while the main
  thread switched the mode (on, off, log) and the folder 400 times. Every open
  returned either the game's file or a replacement, with no failed opens
  (29,971 game reads and 80,929 replacement reads in one run).
- In game (`build/modfiles-test/run16-review`, on a private copy of the test
  install): the run2 mod folder plus `mod\Loop` (a junction to `mod`) and an
  18-level `mod\Deep\...` folder holding a second `BGM40.de2`. The log shows
  `mod\Loop is a linked folder, not searched` and `mod\Deep\1\...\16 is more
  than 16 folders deep, not searched`, and 5 replacement files with no "found
  twice" line. `map.itm`, `char02b0.it3`, `bgm40.de2` and the `char02b1` pack
  texture loaded. `MENU1A.itm` and `bgm08.de2` fell back to the game's files,
  and the game reached the field in 43 s.

## 2026-12-12: Upstream 1.8.0 and 1.9.0 merged

The fork had kept its own copies of the PR commits, so upstream's own changes
were brought in as patches: 7d10049 (VR in-game settings panel, OpenXR eye
resolution instead of VRRenderScale, soft-shadow pass under native D3D9 scene
rules, Unicode test runner fixture), 9e3aa13 (mod files review: linked folders
and depth 16, atomic mode with re-check under the lock) and cbdbbe0 (redirect
only read access; no delete-on-close, CRT mode `D` refused). Merged into the
fork's mod files (language folders, outfit.ini, PSP voice folders):
`updateSettings(mode, modFolders, languageFolders, pspVoices)`;
tests/mod_files_test.cpp gained a PSP voice folder test and passes.

2026-12-12: sharp text speed in menus
- Measured at 1080p (scale 3): each line took about 1 ms to draw (TextOutW per
  letter about 0.4 ms, the 640-column clear/convert/upload the rest), and the
  save and main menus rasterized 270-610 lines a second (the font object's 32
  slots are fewer than the lines a menu shows, so slots are rewritten every
  frame): up to 0.7 s of every second.
- src/sharp_text.hpp keeps 128 drawn lines keyed by text, colour, scale and
  style, least recently used replaced (never one a slot shows). Menus then
  drew 0-25 new lines a second and reused the rest (958 in the busiest second).
- Line textures are as wide as the line (32-column steps, 8 columns margin);
  U is scaled by 640/columns. Letters are drawn in one ExtTextOutW with the
  advances as distances; against TextOutW per letter, 4 of 40 test strings
  differed by 1-2 pixels where letters overlap.

2026-12-12: item captions without scrolling, sharp text spacing
- Item_DrawCaption (EN 0x5cdf70, gurumin-decomp decomp_en/src/item_caption.cpp)
  shows `backBufferWidth / 2.6 / 9.2` characters of the ability list and
  scrolls the rest. At 1080p with RenderScale 150 that let 744-780 texel lines
  through: past the description box (game x 131-477, y 389-444 on the status
  screen, measured at 1920x1080) and past the 640-texel text texture.
- src/item_caption.hpp sets the back buffer width (0x908b0c) for the call: huge
  on the status screen (x 0, width 0), 640 elsewhere (the shop then behaves as
  at 640x480). DrawText does not read it. On the status screen the description
  (DrawOutlined 0x790d10 at y 0x18c) is held, the ability list is taken from the
  game's measuring DrawString (0x7a2c60, colour/x/y 0), and the effect line (y
  0x1a2) is redrawn wrapped (src/item_caption_layout.hpp): lines start at the
  prefix's tab code (s042, x 47.7), scale 0.8 down to 0.6 in steps of 0.05.
- The flicker to the bitmap font: "%" is not one of the rasterizer's single
  bytes, so "% " was a two-byte code that MultiByteToWideChar rejects and the
  whole line was left to the bitmap font. Codes with a lead byte < 0x80 are now
  drawn as that ASCII character.
- placeSharpGlyphs no longer spreads narrow fonts (k capped at 1, was 1.3) and
  starts every run at the game's x (later runs were centred in their span).

2026-12-12 Drop-in text scripts (src/text_script_rules.hpp):
- In a languages\<L>\text root, "<name>.itm.txt" and "<name>.txt" stand for
  <name>.itm (only names modFileCheckFor treats as Itm; sound.itm is left out).
  A text script beats an .itm from the same root.
- updateSettings reads the .itm cipher before indexing; encodeTextScripts then
  converts each script (BOM, or valid UTF-8 with non-ASCII, means UTF-8; else
  the bytes are taken as Shift-JIS), encodes it with the trailer {1, sum,
  0xDE2F ^ xor} and writes it to %TEMP%\Gurumin Enhanced Rendering\<name>.itm,
  which becomes the replacement. ASCII stays one byte (script syntax).
- unicode_text::gameBytesFor: cp932 (WC_NO_BEST_FIT_CHARS), then the
  characters.tsv code, else the next free placeholder in unicode_text.py order
  (0x85 row, 0x86 row, 0x84bf.., 0x879d.., 0x8840..). Given-out codes are kept in
  scriptCharacters (re-added after a reload, cleared when the text language
  changes) and reset patchedRecords so the font is drawn again. menu_text uses it.
- Checked: test copy, UTF-8 map.itm.txt and 3ddata\open1_1.itm.txt; both
  encoded, map.itm opened from the cache, 20 new letters drawn into the font;
  itm_tool decodes the cached files with good checksums and only the edited
  lines differ. Not seen on screen: autotest pad presses no longer get past the
  NEW GAME name screen (keyboard screen), and the test copy's saves are gone.

2026-12-12 Balloon names and subtitle commas:
- Subtitle fields are comma separated, and the English scripts write a comma as
  '^' (dialogue: full-width space U+3000 and '，' U+FF0C; subtitles: ASCII space).
  A test line with real commas lost its text; gurumin-decomp's editor now writes
  language packs with these English rules (english_game_text).
- Speech balloon 0x5cd4f0 draws the speaker name as four white DrawText calls
  at +-1 (return RVAs 0x1cd8d5/0x1cd938/0x1cd99e/0x1cda01), then the name twice
  in 0x603913. Sharp text gave each light copy a black edge. A DrawText hook
  (0x38fd50) marks those four calls; their lines get no edge and letters grown
  by scale/2 texels, keyed apart from other white lines. Built, not yet seen on
  screen (needs a balloon; the test copy has no save).

## 2026-12-13: Speedrun timer and LiveSplit autosplitter

- Signals (from gurumin-decomp and the decoded scripts): start = NameEntry_Update
  (EN 0x5b9bf0) state 0xa36378 reaching 10 in game mode 10; clear = map.itm event
  8887 runs #Script:1129, the only sender of KaguTest(20040, 1887), which goes
  through the value-command dispatcher 0x5ff130 (cdecl int(int id, int arg));
  end = voice file d03_056_ (Pino, GF_3c frame 3307), seen by the mod_files
  open observer (fsopen and mmioOpenA).
- src/speedrun_rules.hpp (pure, tests/settings_test.cpp testSpeedrun),
  src/speedrun.hpp (hooks, panel, files, LiveSplitBlock), src/overlay_image.hpp
  (GDI-to-texture quad shared with the F9 menu). GOG: 0x1ff130 -> 0x1fe900,
  0x636378 -> 0x66bff0 (table regenerated; 7 stale per-element entries dropped,
  the code reads them as table base + offset).
- Checked on the E: Steam copy and GOG: "Speedrun: started" at the name confirm,
  value commands logged (20008, 10202, 30059, ...), panel drawn, hidden mode draws
  nothing, F9 item shown, launcher group laid out. A ReadProcessMemory reader
  (scratchpad/speedrun/tools/read_livesplit_block.py) found exactly one signature
  in the game folder's d3d9.dll and read version 1, state 0 -> 1, run 1, elapsed
  counting. Not checked: a stage clear split and the end (need a long run), and
  Gurumin.asl inside LiveSplit (not installed).
- Test note: on the Steam copy (cloud system save present) the name screen takes
  only keyboard Enter; autotest pad presses do not confirm it.

## 2026-12-13: Mutators

- Addresses (research in gurumin-decomp, checked with the decompiled code):
  actor update AnimModel::UpdateFrame 0x73fbd0 (only caller of
  Matrix4::SetRotationZ 0x77a1a0, which rebuilds the rotation rows of
  +0x2328); rising speed +0x236c loses 2.8 a frame while +0x238c != 1; the
  ground probes' reach +0x237c rests at 1 and grows by 0.8 a frame for the
  player over no ground (MoveWithCollisions 0x739be0, called only from
  UpdateFrame); Player_TakeDamage 0x5c9c50 cdecl int(int); Parin's health
  0xf381e4; the hit callback's enemy health store at 0x5c5f62 (sub edx,esi at
  0x5c5f6a). GOG: 0x378910, 0x1c9a00, 0xb36154, 0x1c5d0a.
- Size: scaling the matrix around AnimModel::Draw (0x71d240) or after the
  update shows nothing: the bones are placed inside the update. Scaling right
  after SetRotationZ works (tiny and giant seen on Steam and GOG, in scenes too).
- Gravity: after the update, give back 2.8*(1-s) to a positive rising speed and
  take 0.8*(1-s) from a reach above 1 (never below 1, or the ground probe gets
  short). Moon: rising falls 0.7 a frame, reach grows 0.2 (log, Steam save).
- One-hit kills writes `31 d2` (xor edx,edx) over `2b d6` only when those bytes
  are there; damage taken passes damage*2 or her whole health. Not yet seen
  against an enemy (the test saves start in town).
- VR first person's facing hook moved into actor_update.hpp so both can hook
  0x73fbd0 (MinHook allows one hook per function); VR not retested.
- Test: B jumps (pad); Continue loads the Steam copy's last save into Tees Town.

## 2026-12-13: Ghost Parin

- Recording: shaderDrawOnce (shader draw 0x780150) sees each node's submitted
  world matrix; a skinned node's palette is uploaded to vertex constant
  register 11 by the model draw before its shader draw (not inside it). The
  palette is in world space (bone 0 sits on Parin), so samples are replayed
  as they are, with no root transform.
- Redraw: after her node's own draw, upload the ghost palette, call the
  native shader draw with the ghost world matrix, put her palette back. The
  first try substituted the palette inside the draw and only rigid parts
  (hat, eyes) moved.
- Blend: SRCBLEND=BLENDFACTOR, DESTBLEND=INVBLENDFACTOR (0x80a0e0), no depth
  writes, set around each draw call while the ghost draws.
- Parin's nodes: her model tree, nodes hanging from it, nodes skinned to her
  bones, and char02/face meshes within 45 units of her feet. Names alone also
  matched a townsperson built from her model (char02b.lwo far away); her own
  head node sat 31-32 units off while walking.
- Steam, delay test (GURUMIN_GHOST_DELAY=1.5, from memory): a see-through
  Parin 1.5 s behind, body and head. GOG: a run recorded about 5 KB/s (LZNT1
  blocks), the next run loaded it and drew the ghost from the file.

## 2026-12-13: Collection tracker and play statistics

- Trigger table: g_game.triggers (0xc97d1c, 0xc8 bytes a row, count at
  0xd3dd5c) holds every map's #MapEventTrigger rows once loaded (3321 rows on
  Steam and GOG). Row layout: map, flags[4], event, name[16] at +0x18, values
  at +0x28; the first try left out the event int and read every name empty.
- Chests (ABOX): values[6] is the flag; map setup arms it with
  ((item << 8 | count) << 5) | 1 when it is 0, and opening sets bit 31
  (gimmick_use). 65 permanent chests after removing the refilling 3600-3949.
- Dungeon records (flag pairs from 1200): A = enemies/chests/jars, B =
  minutes/seconds/game overs/rank; the user's save decodes to sensible times
  (for example 5:59, rank 6 = S++).
- GOG: the two trigger addresses are only reached through computed
  addresses, so the table generator flagged them; the g_game block sits 0x2090
  lower like its script flags (HAND_CHECKED), confirmed by the same 3321 rows
  and 65 chests on GOG.
- Crash on GOG at the first frame: std::wstring(statsPath().begin(),
  statsPath().end()) took iterators of two different temporaries (worked on
  Steam by luck). Fixed with a named string.
- Distance counts only outside event scenes: the GOG intro walked Parin 20 m
  in a cutscene.

## 2026-12-13: Randomizer

- Research (scratchpad notes, not in the repo): 110 ABOX rows, 90 chest flags.
  Items >= 200 are quest-object indexes (set ch[2134 + item]); model-228
  virtual rows are medal and helmet quest chests revealed by scripts. 50 flags
  hold only Cookie/Chocolate/Power Oil/Shortcake/Energy Oil and share no flag
  with a quest row (flag 3754 is shared with the Afro, so it is out).
- Enemy drops: Game_LoadData copies the StatusTable's AB1-AB3 into
  g_charRecords[kind] +0xbc/+0xc0/+0xc4 (0xb381e0 + kind * 0x188); placed
  enemies copy the template; Enemy_Defeat rolls 2% for each. Every ordinary
  enemy had only a Cookie in AB3; 26 kinds have drops, bosses and people none.
- Prices: item table entries at 0xb5e3f8 + id * 0xc0 (name at +0, the
  decomp's g_itemTable type at +0x60, price at +0xa8). Checked in game: item 4
  reads "Cookie" with price 100, as in map.txt.
- Timing: the mod waits until the trigger count has been steady for a second
  and the drop templates are filled, then applies before any map setup.
  ArmScriptFlag arms a chest flag only while it is 0, so armed unopened chests
  of a loaded save are re-armed once a second in play. The user's save had 47
  of the 50 flags still unarmed and 3 opened.
- GOG: both new tables sit 0x2090 lower like the rest of the block, found by
  the table generator; the same log line on GOG.

2026-12-13 Outfit colours:
- Method: TextureObject::Create (createHook) gets a recoloured copy of the RGB
  pixels while Texture_LoadIti loads one of Parin's costume textures
  (char02b* without char02b1 hair/skin and char02bf face, char02f..j, char02s).
  The decomp (texture_create.cpp, mesh_cache.cpp "m_rgb") shows the object
  keeps its own copy of the source pixels, so a temporary buffer is safe.
- Not an overlay: Node::tint (0x2ac, vertex shader register 0x5f) multiplies the
  whole model, so it cannot rotate a hue and would tint skin and hair too.
- Skin guard: hue 5-45, saturation 0.06-0.5, value >= 0.55 is left alone.
- Checked in game (Steam, user's save, peach costume): char02b2/bs/bp
  recoloured at 180 degrees; the pink dress turned pale cyan, the peach ears
  stayed (skin guard), hair unchanged.

2026-12-13 Live rank meter:
- Formula: decomp value_command.cpp (JP Script_ValueCommand 0x101011b0, case
  VALUE_SHOW_RESULT) = Steam FUN_005ff130 near 0x60053c. Points: 90 % enemies,
  90 % chests+jars, game overs <= goal; if everything found: +1, time, damage
  <= max health / 5, accuracy. Game over -> 0. Letters C B A A+ S S+ S++ S+++.
- Thresholds: not a fixed table. The 0x92cc10 struct (JP 0x102169c0) is record
  90 of the map record table (Steam VA 0x927210, JP 0x10210fc0, 0x100 each),
  filled from the dungeon's "REG 00000090" lines in map.itm (row 0: enemies,
  chests, jars; row 1: game overs, time m*100+s, -, accuracy). Meter
  Corridor-type line: 30, 1, 50 / 0, 600, 5, 900.
- Run values are script flags: 1000-1023 enemy bits, 1024 enemy total,
  1036-1047 chest bits, 1048 total, 1060-1083 jar bits, 1084 total, 1094 run
  map, 1096 room, 1097 game overs, 1098 clock start tick, 1099 damage, 1100
  clock offset, 1103/1104 attacks, 1105 hits, 1107 record flag base; 436 = clock
  stopped. 31 bits per word. Command 40001 clears 1000-1199 and sets the totals
  (FUN_006420b0 per map); command 40002 (room exit, before the result) writes
  the room's chest bits (o_002 gimmicks with their flag set) and jar bits (kind
  0xb0 slots with AnimModel+0x280 = 0 or 1). The meter repeats 40002 read-only
  for the current room.
- Checked: panel and flag reads in town with GURUMIN_RANK_METER_DEMO (Steam
  and GOG; GOG addresses from the generator, 43/176/107/8 references agree,
  the model array "weak" by neighbours). Not yet seen in a real dungeon run.

2026-12-22 Whole-code review, addresses and formats found:
- Font record (ddfont8.dat, 72 words, blit 0x7a3720): 17 rows of 4 words from
  word 0, 5 pixels of 3-bit coverage a word, leftmost pixel in the low bits;
  word 3 bits 9-13 are the width. The older "4-word header + 4-bit rows"
  reading was wrong. Checked by rendering records of the real file.
- Player AnimModel is 0x1087ff0 (mutators::PlayerActorRva); the rank meter's
  0x10883f0 pointed 0x400 into it.
- Player_TakeDamage: both paths join at +0x140 (0x5c9d90, push 2; push esi;
  push 0; call) with the final damage in esi and no other live volatile
  register. The damage setting is applied there, after the Swimsuit and guard
  rules; the bytes are checked at run time, else the argument is scaled.
- Play Voice off (0x166417c != 0): scene command CS2 (0x70c120 near 0x70e2ea)
  skips the voice file, so the speedrun never saw d03_056_. The scene script's
  argument getter 0x733400 (thiscall row, index, out) sees the row
  ##3307,CS2,50,11,d03_056_ of gf_3c.itm; +0x3864 muted, +0x3868 frame count,
  +0xe6e30 frame to run to (skipping). No GOG address yet.
- Rigid draws with the world matrix on the stack share one address between
  models: keyed by the model, and not smoothed while it has several matrices.
- WAV chunk sizes near 4 GB wrapped 32-bit offsets: endless loop (seen in Wine).
- Not checked in game or headset, on native Windows, a Steam Frame or GOG.
