# Features & Planned Additions

Overview of **recently landed features** alongside **planned features not yet implemented**.

---

## 1. Recently Landed
- **Real GitLab Forks (`monado-p-3-c-extended`, `basalt-p-3-c-extended`, `envision-p-3-c-extended`)**:
  - Replaced local `.patch` queues with proper upstream-tracked GitLab forks so `scripts/install.sh` clones pinned fork commits directly and stock Envision users can test via custom profile repo URLs.
- **Smart Smoothing Stage 1 (`XRT_SMART_SMOOTHING`)**:
  - Generic half-rate ATW reprojection pacer (`Off`, `Auto` with 6-frame engage / 45-frame disengage hysteresis, and `Always On (Half-Rate)` e.g. 45→90 Hz, 36→72 Hz, 60→120 Hz).
  - Phase-locked `predict_display_time` stepping so intermediate ATW vsyncs never slip cadence.
- **Smart Smoothing Stage 2 — Optical-Flow Reprojection (`XRT_SMART_SMOOTHING_FLOW`)**:
  - Clean-room BSL-1.0 two-level (`64×64` → `256×256`) rotation-compensated Vulkan compute optical flow (`optical_flow_luma.comp`, `optical_flow_estimate.comp`, `optical_flow_smooth.comp`) + edge-aware `3×3` smoothing across all headsets and GPU vendors.
  - Zero optical-flow cost when hitting full refresh rate; auto-extrapolates translational motion on repeated frames inside `distortion.comp` and toggles **live** in Envision.
- **Head-Tracked & Feathered 4-Camera Passthrough (`tools/xrgaze/xrpassthrough.c`)**:
  - Fixed projection space (`XR_REFERENCE_SPACE_TYPE_LOCAL` + live eye poses instead of world-pinned `VIEW` space) so passthrough follows 360° head rotation cleanly.
  - Upgraded stitching from single-camera cuts to 2-camera feathered border blending with per-camera exposure-matched tone curves.
- **Room Map Enabled by Default (`scripts/install.sh`, `roommap/`)**:
  - `Anchor`, `FrameTap`, and Envision's room-map hook run automatically out of the box (`PIMAX_ROOMMAP=1`), exporting `calibration.json` atomically to `$XDG_RUNTIME_DIR/pimax-p3c/` and building `p3c-roommap` during `install.sh`.
- **Envision UI Reorganization & Tooltips**:
  - Added dedicated **Environment** sidebar page (Passthrough, Double-tap, Room Map, Inside-out tracking, Lighthouse faceplate).
  - Unified On/Off dropdowns into switches, collapsed expert optical overrides, and added plain-English hover tooltips across settings.
- **Hidden-Area Mask (`XR_KHR_visibility_mask`)**:
  - Serves per-headset `render.hidden_area` triangles (`triangles` and reduced-FOV `triangles-custom-fov`) via `get_visibility_mask` so OpenXR / xrizer games skip shading corners cut off by the lenses (`PIMAX_HIDDEN_AREA=0` to disable).
- **Optical Tuning & Custom Display Profiles**:
  - Added `PIMAX_DISPLAY_CONFIG` (load custom JSON profiles), `PIMAX_DISTORTION_ZOOM` (`0.85–1.15`), `PIMAX_CA_SCALE` (`0.0–2.0`), and `PIMAX_SUBPIXEL_OFFSETS` (`rx,ry,gx,gy,bx,by` pixel shifts), exposed under Envision's **Headset → Advanced → Optical tuning**.
- **Compositor Post-Processing & Per-Axis FOV**:
  - Added clean-room contrast-adaptive luma sharpening (`XRT_COMPOSITOR_SHARPNESS`), midpoint contrast (`XRT_COMPOSITOR_CONTRAST`), saturation (`XRT_COMPOSITOR_SATURATION`), and linear RGB white-balance gains (`XRT_COMPOSITOR_COLOR_R`/`_G`/`_B`) inside `distortion.comp`, with live reload via `$XDG_RUNTIME_DIR/pimax-p3c/settings.json` (all headsets).
  - Added independent horizontal and vertical FOV overrides (`PIMAX_FOV_H_PERCENT`, `PIMAX_FOV_V_PERCENT`) in `views.rs`, exposed alongside live Colour & sharpness sliders in Envision.
- **Eye-Tracker Initialization Safety**:
  - Removed extra raw Vision bring-up commands from eye-tracker activation (`extras.rs`), sending only `CmdEyeTrackEnable`.
- **Live Setup Guide (`setup/README.md`) & Reworked `README.md`**.

---

## 2. Not Yet Implemented (Planned)
Features we intend to build next that do not exist yet:

- **Dynamic Foveated Rendering for Non-Quad-View Games**:
  - Vulkan layer using `VK_KHR_fragment_shading_rate` (VRS) steered by 120 Hz Tobii gaze, bringing OpenXR-Toolkit-style foveated rendering performance gains to standard stereo OpenXR and xrizer/OpenVR titles.
- **Additional Validation & Polish**:
  - Test hidden-area mask (`XR_KHR_visibility_mask`) & `PIMAX_FOV_PERCENT` in-headset.
  - VRChat OSC gaze streaming (`xrosc`) live testing.
  - Crystal Light hardware validation (`34a4:0016` shares `pimax_p3c`).
  - Analog trigger curve verification and SteamVR Monado plugin polish (`scripts/steamvr-monado.sh`).
