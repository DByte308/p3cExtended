**Forword:**

**Hello! Please go and say a big thank you to everyone who is involded in Monado, Ultradevs Basalt and Envision. Without their groundwork slopviber like me couldnt do things like these. The second their Work is at the same feature list as this the "Fork" will be closed.**

# p3cExtended

Run the **Pimax Crystal Super** and **Dream Air** series VR headsets natively on Linux (Wayland), without proprietary software.

This repo contains patches, scripts, and configs on top of:
- [Monado](https://monado.freedesktop.org/) (community fork with the Rust `pimax_p3c` driver)
- [Basalt](https://gitlab.freedesktop.org/ultradev/basalt) (`pose-covariance` branch + patches) for 4-camera inside-out SLAM
- [Envision](https://gitlab.com/gabmus/envision) patched with Pimax pages
- OpenXR test tools (`tools/`)

Upstream sources are cloned automatically at the commits pinned in `sources.lock`. **Status: experimental** (works end to end on the Crystal Super and Dream Air SE; other Dream Air and Crystal Super models should work as well).

![Envision with the Pimax pages: home screen](docs/screenshots/envision-home.png)

## What works
Full breakdown in [docs/FEATURES.md](docs/FEATURES.md).

- **Display & headset controls**: direct mode at **90 Hz** and **72 Hz** (7680×3744, EDID-checked), full stereo (NVIDIA requires the kernel module patch below; AMD works via `PIMAX_GPU=amd`), live panel brightness (`PIMAX_BRIGHTNESS`), live local dimming (`PIMAX_LOCAL_DIMMING`, `0–100%`), and live headset restart.
- **Motorized IPD**: live lens IPD control (`58–72 mm`) with live readout, one-click **Auto-IPD** in Envision (measured from Tobii `STREAM_EYES` origins), plus live render IPD offset.
- **Monochrome passthrough**: 4-camera parallax-compensated rectified stereo passthrough (`xrpassthrough`), toggleable by **double-tapping the side of the headset** (`PIMAX_DOUBLE_TAP_PASSTHROUGH`) or in Envision (**Headset → Headset controls**).
- **Head tracking**: 4-camera inside-out SLAM with Basalt (multi-threaded, `patch` optical flow, 12.5 cm near-depth triangulation, pairwise stereo, IMU bias divergence guard, anchor-preserving runaway auto-recovery).
- **Room map & relocalization (`roommap/`, `p3c-roommap`)**: pure-Rust ORB/PnP visual relocalization (`PIMAX_ANCHOR=1`, `PIMAX_ROOMMAP_FRAMES=1`, `STAGE` play-area bounds, automatic Envision start hook — see [docs/ROOM-MAP.md](docs/ROOM-MAP.md)).
- **Controllers**: buttons, battery level, haptics, optical tracking with joint multi-camera seeding, anti-merge protection, jump-confirmation guard (`monado/0108`), damped coast-to-stop dead-reckoning (`monado/0109–0110`), and separate grip/aim offsets.
- **Eye tracking & foveation**: `XR_EXT_eye_gaze_interaction` on both **Tobii VR4 (`2104:0220`, Crystal Super)** and **Tobii XR5 (`2104:0561`, Dream Air SE)** with a 120 Hz saccade-preserving gaze filter, in-headset calibration (`pimax-et-calibrate`, ~0.44° mean error), gaze test, and native gaze-steered quad views / `XR_VARJO_foveated_rendering` (verified in-game with Pavlov VR; defaults to `25°` sharp area / `40%` periphery).
- **Headset audio**: `config/51-pimax-crystal-audio.conf` enables `pro-audio` on the Crystal Super (`34a4:0040`, exposing `Pimax Crystal Super DMAS Speakers`) and disables UCM on `3654:5678`. Headset audio devices only appear and play while the XR service is running and the headset is awake. Auto-switching in Envision requires `pactl`.
- **Envision UI**: Home with quick-change status tiles, Headset (including live passthrough/double-tap & local dimming controls), IPD & Eye Tracking (including one-click Auto-IPD), Controllers, Devices & Apps, and Logs & Debugging.

## What doesn't work yet / Limitations
- **Foveated rendering in non-quad-view games**: only games supporting `XR_VARJO_quad_views` / `XR_VARJO_foveated_rendering` get dynamic foveated rendering (no per-game VRS / OpenXR-Toolkit-style injection yet).
- **Smart Smoothing / Brainwarp**: runtime motion reprojection is not implemented.
- **SteamVR driver (`scripts/steamvr-monado.sh`)**: experimental; use **xrizer** in Envision for OpenVR games.
- **Untested / partial**: `PIMAX_FOV_PERCENT` (no hidden-area mask yet), VRChat OSC gaze (`xrosc`), headset volume keys (`PIMAX_VOLUME_KEYS`), and Crystal Light (shares the driver, not yet hardware-tested).

## Requirements
- **Headset**: Pimax Crystal Super (P3C10) and **Dream Air SE** (both tested). Other Dream Air and Crystal Super models share the driver and should work as well (Crystal Light also shares the driver, untested).
- **GPU**: NVIDIA with the **open** kernel modules (RTX 40-series tested; needs two free display heads — unplug extra monitors if it fails to start), or **AMD** (working with `PIMAX_GPU=amd`).
- **System**: Linux on Wayland (tested on Fedora 44 / KDE Plasma 6), build tools (`scripts/install.sh --check` lists any missing packages), and optionally WayVR (`~/.local/opt/wayvr/WayVR-x86_64.AppImage` or `PIMAX_WAYVR`).

### NVIDIA patch (required for stereo on NVIDIA)
At 7680×3744 NVIDIA drives the headset with two display heads ("2Heads1OR"), which start at x=0 and show the left eye in both eyes. Apply `patches/nvidia/` (NVIDIA open-gpu-kernel-modules PR #1262) to your DKMS source and rebuild (re-apply after NVIDIA driver updates):

```sh
sudo patch -p1 -d /usr/src/nvidia-<version> < patches/nvidia/0001-nvkms-2heads1or-viewport-origin-PR1262.patch
sudo dkms build --force nvidia/<version> -k <kernel>
sudo dkms install --force nvidia/<version> -k <kernel>
# reboot
```

### Kernel patch (optional)
If your desktop treats the headset as a regular monitor, `patches/kernel/` adds Pimax EDIDs (`PVR` 0x1019–0x101c) to the kernel's `non-desktop` quirk list. `scripts/install-kernel.sh` installs an already-built patched kernel tree.

## Quick start
```sh
git clone https://github.com/DByte308/p3cExtended.git && cd p3cExtended
scripts/install.sh --check        # list missing dependencies, change nothing
scripts/install.sh --udev --system
```

- `--udev`: installs USB/HID udev rules from `config/` (sudo).
- `--system`: installs Monado and Basalt into `/usr` (sudo; required because Envision's system profile runs `/usr/bin/monado-service`). Re-run after rebuilds.
- `--no-envision`: skip building the patched Envision.

Log out and back in after installing so `~/.config/environment.d/90-vr-pimax.conf` (including `OXR_PARALLEL_VIEWS=1`) takes effect.

## First start
1. Power on the headset and controllers.
2. Launch `envision-pimax`, enable **WayVR** in Plugins, and click **Start**.
3. Put the headset on and look around briefly so tracking settles.

Use Envision **or** `scripts/run-vr.sh [seconds]`, never both at once. Run `scripts/pimax-headset-test` (~45 s) for a quick automated check of view sizes and controller alignment.

## Configuration
Most options live in Envision (saved to `~/.config/envision/envision.json`). Changes marked **Applies live** take effect immediately; others show a **Restart** banner.

| Variable | Meaning |
|---|---|
| `PIMAX_REFRESH_HZ` | Refresh rate: `90` (default), `72`, or `120` Hz where listed in the headset EDID (unlisted rates rejected) |
| `XRT_COMPOSITOR_SCALE_PERCENTAGE` | Render scale (`100` = native; Envision's default `140` is very heavy) |
| `PIMAX_BRIGHTNESS` | Live panel brightness (`1`–`100`%) |
| `PIMAX_LOCAL_DIMMING` | Live hardware local dimming (`0`–`100`%, mini-LED models) |
| `PIMAX_FOV_PERCENT` | FOV level `50`–`100` (untested in headset) |
| `PIMAX_IPD_MM`, `PIMAX_IPD_OFFSET_MM` | Live motorized lens IPD (`58`–`72` mm); live render-only IPD offset (Envision also offers one-click **Auto-IPD**) |
| `PIMAX_DOUBLE_TAP_PASSTHROUGH`, `PIMAX_PASSTHROUGH` | Live double-tap headset passthrough toggle (`1` default, `0` off); `1` also starts cameras for passthrough when SLAM is off |
| `PIMAX_ANCHOR`, `PIMAX_ROOMMAP_FRAMES` | Room anchor / frame-ring hooks for `p3c-roommap` (see [docs/ROOM-MAP.md](docs/ROOM-MAP.md)) |
| `PIMAX_EYE_TRACKING`, `PIMAX_EYE_CALIB` | Eye tracking toggle; calibration coefficients (written by `pimax-et-calibrate`) |
| `PIMAX_FOVEATION` | Gaze-steered quad views (`0` = off) |
| `XRT_FOVEATION_INSET_DEG`, `_INSET_DENSITY_PERCENT`, `_CONTEXT_PERCENT` | Foveation inset size (default `25°`), sharp-zone resolution (`100%`), and periphery resolution (`40%`) |
| `PIMAX_STICK_DEADZONE` | Live thumbstick dead zone (%) |
| `PIMAX_GPU` | Set to `amd` for AMD GPUs |

Do not set `XRT_COMPOSITOR_DESIRED_MODE`.

## Known issues
- **NVIDIA 2Heads1OR display heads**: at 7680×3744, NVIDIA requires two *adjacent* free display heads (`CRTC 0+1` or `CRTC 2+3`). If desktop monitors occupy non-adjacent heads (e.g. `CRTC 0` and `CRTC 2`), `vkQueuePresentKHR` fails with `VK_ERROR_UNKNOWN` and the headset stays black — temporarily disable one desktop monitor while starting Envision, then re-enable it.
- **Dark rooms**: inside-out SLAM requires visible room features (turn on normal room light or an 850 nm IR illuminator). If SLAM ever diverges, the runaway watchdog (`SLAM_RUNAWAY_WATCHDOG=1`) resets it automatically while preserving your floor and heading.
- **Stale IPC socket**: a hard-killed `monado-service` can leave `$XDG_RUNTIME_DIR/monado_comp_ipc` behind (`run-vr.sh` cleans it automatically).
- **External apps after stopping Envision**: Envision removes `~/.config/openxr/1/active_runtime.json` on stop; `run-vr.sh` and `pimax-headset-test` recreate it.

## Repository layout
| Path | Contents |
|---|---|
| `patches/monado/` | Monado fork patches (stereo, 72 Hz, live/Auto IPD, eye tracking, foveation, passthrough, room anchor, tracking) |
| `patches/envision/` | Envision patches (sidebar shell, Pimax pages, room-map start hook, Logs & Debugging) |
| `patches/basalt/` | Basalt multi-camera, near-depth, and IMU divergence-guard SLAM fixes |
| `patches/nvidia/`, `patches/kernel/` | NVIDIA 2Heads1OR stereo fix; optional kernel non-desktop EDID quirk |
| `roommap/` | Standalone pure-Rust ORB/PnP visual room mapping & relocalization CLI (`p3c-roommap`) |
| `scripts/`, `config/`, `tools/` | Installer, session/test scripts, WirePlumber/udev/env configs, OpenXR test tools (`xrpassthrough`, `xrcalib`, `xrfovea`) |
| `docs/` | [FEATURES](docs/FEATURES.md), [ROOM-MAP](docs/ROOM-MAP.md), [TRACKING-CHANGES](docs/TRACKING-CHANGES.md), [ROADMAP](docs/ROADMAP.md), [LICENSING](docs/LICENSING.md) |

## Thanks
- Huge thanks to **[Lian-Hu-Agent](https://github.com/Lian-Hu-Agent/p3cExtended-roommap)** (building on **[omarchyvr](https://github.com/laughtt/omarchyvr)**) for contributing the room mapping & relocalization pipeline (`roommap/`, `monado/0103–0107`, `envision/0037–0045`) and the controller jump-confirmation & damped dead-reckoning improvements (`monado/0108–0111`).

## Licences
Each component keeps its own licence (see [docs/LICENSING.md](docs/LICENSING.md) and `sources.lock`): Monado BSL-1.0, Basalt BSD-3-Clause, Envision AGPL-3.0 (including our patches), kernel patch GPL-2.0, NVIDIA patch MIT/GPL-2.0. No vendor firmware, SDK, or proprietary software is included.
