# Roadmap

Open work, roughly in priority order. Status of every feature: [FEATURES.md](FEATURES.md).

## 1. Tracking
- **Verify `frame_to_frame` vs `patch` optical flow + C4 multi-camera seeding on long play sessions** (`monado/0093–0094`, `basalt/0004`).
- **Controllers held close together with identical orientation:** "nearest device first" blob priority still breaks most ties; full fit-quality arbitration can be added if needed.

## 2. Eye tracking and foveation
How it works: the eye tracker is a separate USB device (Tobii EyeChip, `2104:0220`). It only appears on
USB after the driver sends a HID bring-up sequence to the headset's display sub-device. The chip then speaks
a framed request/response protocol over USB bulk; the driver subscribes to a gaze stream (combined gaze) and
a per-eye stream (eye origin, per-eye gaze, pupil size, validity) at ~120 Hz. Raw gaze needs a per-user
calibration (`PIMAX_EYE_CALIB`, see FEATURES).

Open:
- Test foveated rendering / Quad Views in real games (`XR_VARJO_foveated_rendering`).
- Foveated rendering in games that do not use quad views (per-game or layer approach).
- Auto IPD from the measured eye origins (validate against a ruler first).
- VRChat OSC gaze output (`xrosc`): test with real gaze and VRChat.
- SteamVR eye tracking path: binding works (`/user/head/eyetracking`), data not yet verified while worn.

## 3. Display and headset
- Test FOV levels (`PIMAX_FOV_PERCENT`) in the headset and add a hidden-area mask.
- Make lens-centre separation track live IPD (`ipd_mm − ipd_at_tuning`).
- Local dimming (key/format still to be confirmed on OLED/mini-LED models).
- Verify controller trigger analog curve.

## 4. Release
- Settle the licence questions in [LICENSING.md](LICENSING.md); send driver fixes upstream.
- Test the installer on a clean machine and on non-Fedora distributions.
