// Eye-tracking calibration client: Pimax-style 2-wave wandering-dot calibration (Center +
// Wave 1: Bottom-Left, Top-Middle, Bottom-Right; Wave 2 flipped: Top-Left, Bottom-Middle,
// Top-Right) with adaptive hold that stays longer on a dot if you blink or get noisy readings.
//
// Usage: xrcalib <out.csv> [start_delay_s=5] [max_hold_s=6.0]
//        xrcalib --live [seconds=600]   gaze viewer: 15 grey reference dots, white dot = gaze
// CSV: t,target,target_yaw_deg,target_pitch_deg,gaze_x,gaze_y,gaze_z   (VIEW space, -z forward, +x right, +y up)
#define XR_USE_TIMESPEC 1
#define XR_USE_GRAPHICS_API_VULKAN 1
#define _GNU_SOURCE
#include <vulkan/vulkan.h>
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static XrInstance inst;
#define CK(x) do { XrResult r_ = (x); if (XR_FAILED(r_)) { char b[64]; xrResultToString(inst, r_, b); fprintf(stderr, "%s failed: %s (line %d)\n", #x, b, __LINE__); exit(1); } } while (0)
#define VK(x) do { VkResult r_ = (x); if (r_ != VK_SUCCESS) { fprintf(stderr, "%s failed: %d (line %d)\n", #x, r_, __LINE__); exit(1); } } while (0)
#define PROC(name) PFN_##name name; CK(xrGetInstanceProcAddr(inst, #name, (PFN_xrVoidFunction *)&name))

// 15-dot reference grid for --live gaze viewer
static const float LIVE_YAWS[5] = {-25.0f, -12.0f, 0.0f, 12.0f, 25.0f};
static const float LIVE_PITCHES[3] = {15.0f, 0.0f, -15.0f};
#define NLIVE 15

// Pimax-style 2-wave calibration: Center anchor + Wave 1 (BL, TM, BR) + Wave 2 (TL, BM, TR)
#define NCAL 7
static const float CAL_YAW[NCAL]   = {  0.0f, -18.0f,   0.0f, +18.0f, -18.0f,   0.0f, +18.0f };
static const float CAL_PITCH[NCAL] = {  0.0f, -12.0f, +12.0f, -12.0f, +12.0f, -12.0f, +12.0f };

#define STAB_WIN 32

static double now_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static XrQuaternionf qmul(XrQuaternionf a, XrQuaternionf b) {
  return (XrQuaternionf){a.w*b.x + a.x*b.w + a.y*b.z - a.z*b.y, a.w*b.y - a.x*b.z + a.y*b.w + a.z*b.x,
                         a.w*b.z + a.x*b.y - a.y*b.x + a.z*b.w, a.w*b.w - a.x*b.x - a.y*b.y - a.z*b.z};
}
static float smoothstep(float u) {
  if (u <= 0.0f) return 0.0f;
  if (u >= 1.0f) return 1.0f;
  return u * u * (3.0f - 2.0f * u);
}

static VkDevice g_dev; static VkCommandBuffer g_cb; static VkQueue g_q; static VkFence g_fence;
static int fill_rgb(XrSwapchain sc, XrSwapchainImageVulkan2KHR *imgs, float r, float g, float b) {
  uint32_t ii; CK(xrAcquireSwapchainImage(sc, 0, &ii));
  XrSwapchainImageWaitInfo wi = {XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO, 0, XR_INFINITE_DURATION};
  CK(xrWaitSwapchainImage(sc, &wi));
  VkCommandBufferBeginInfo cbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, 0, VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
  VkCommandBuffer cb = g_cb; VK(vkResetCommandBuffer(cb, 0)); VK(vkBeginCommandBuffer(cb, &cbi));
  VkImageSubresourceRange rng = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
  VkImageMemoryBarrier b1 = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, 0, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
    VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, imgs[ii].image, rng};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, 0, 0, 0, 1, &b1);
  VkClearColorValue col = {{r, g, b, 1.0f}};
  vkCmdClearColorImage(cb, imgs[ii].image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &col, 1, &rng);
  VkImageMemoryBarrier b2 = {VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, 0, VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT,
    VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_QUEUE_FAMILY_IGNORED, VK_QUEUE_FAMILY_IGNORED, imgs[ii].image, rng};
  vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, 0, 0, 0, 0, 0, 1, &b2);
  VK(vkEndCommandBuffer(cb));
  VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, 0, 0, 0, 0, 1, &cb};
  VK(vkQueueSubmit(g_q, 1, &si, g_fence));
  VK(vkWaitForFences(g_dev, 1, &g_fence, VK_TRUE, UINT64_MAX));
  VK(vkResetFences(g_dev, 1, &g_fence));
  XrSwapchainImageReleaseInfo ri = {XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
  CK(xrReleaseSwapchainImage(sc, &ri));
  return 0;
}

// Head-locked quad at 1.5 m in direction (yaw, pitch) degrees, facing the eye, `deg` wide.
static XrCompositionLayerQuad quad_at(XrSpace space, XrSwapchain sc, float yaw, float pitch, float deg) {
  const float d = 1.5f, size = 2 * d * tanf(deg / 2 * (float)M_PI / 180);
  float yr = yaw * (float)M_PI / 180, pr = pitch * (float)M_PI / 180;
  XrVector3f pos = {d * sinf(yr) * cosf(pr), d * sinf(pr), -d * cosf(yr) * cosf(pr)};
  XrQuaternionf qy = {0, sinf(-yr / 2), 0, cosf(-yr / 2)}, qx = {sinf(pr / 2), 0, 0, cosf(pr / 2)};
  return (XrCompositionLayerQuad){XR_TYPE_COMPOSITION_LAYER_QUAD, 0, XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT, space, XR_EYE_VISIBILITY_BOTH,
                                  {sc, {{0, 0}, {32, 32}}, 0}, {qmul(qy, qx), pos}, {size, size}};
}

// Returns true when the last STAB_WIN gaze samples have settled (peak-to-peak <= 3.5 deg).
static int window_is_stable(const float *wy, const float *wp, int count) {
  if (count < STAB_WIN) return 0;
  float min_y = wy[0], max_y = wy[0], min_p = wp[0], max_p = wp[0];
  for (int i = 1; i < STAB_WIN; i++) {
    if (wy[i] < min_y) min_y = wy[i];
    if (wy[i] > max_y) max_y = wy[i];
    if (wp[i] < min_p) min_p = wp[i];
    if (wp[i] > max_p) max_p = wp[i];
  }
  return (max_y - min_y) <= 3.5f && (max_p - min_p) <= 3.5f;
}

enum CalPhase { PH_DELAY = 0, PH_GLIDE, PH_SETTLE, PH_COLLECT, PH_LOCKED };

int main(int argc, char **argv) {
  if (argc < 2) { fprintf(stderr, "usage: xrcalib <out.csv> [start_delay_s] [max_hold_s] | xrcalib --live [seconds]\n"); return 2; }
  int live = !strcmp(argv[1], "--live"); double live_s = live && argc > 2 ? atof(argv[2]) : 600;
  int completed = 0;
  FILE *out = live ? NULL : fopen(argv[1], "w"); if (!live && !out) { perror(argv[1]); return 1; }
  double delay = !live && argc > 2 ? atof(argv[2]) : 5.0;
  // Backward compatible with scripts passing 2.5s: treat max_hold as at least 5.5s so blinks have time to recover.
  double arg_hold = !live && argc > 3 ? atof(argv[3]) : 6.0;
  double max_hold = arg_hold < 5.5 ? 5.5 : arg_hold;
  const double glide_s = 0.75, settle_s = 0.45, min_collect_s = 0.9, lock_flash_s = 0.30;
  const long target_samples = 60;
  if (out) fprintf(out, "t,target,target_yaw_deg,target_pitch_deg,gaze_x,gaze_y,gaze_z\n");

  const char *exts[] = {"XR_KHR_vulkan_enable2", "XR_EXT_eye_gaze_interaction", "XR_KHR_convert_timespec_time"};
  XrInstanceCreateInfo ici = {XR_TYPE_INSTANCE_CREATE_INFO}; strcpy(ici.applicationInfo.applicationName, "xrcalib");
  ici.applicationInfo.apiVersion = XR_CURRENT_API_VERSION; ici.enabledExtensionCount = 3; ici.enabledExtensionNames = exts;
  CK(xrCreateInstance(&ici, &inst));
  XrSystemGetInfo sgi = {XR_TYPE_SYSTEM_GET_INFO, 0, XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY}; XrSystemId sys; CK(xrGetSystem(inst, &sgi, &sys));

  // Vulkan through the runtime (XR_KHR_vulkan_enable2).
  PROC(xrGetVulkanGraphicsRequirements2KHR); PROC(xrCreateVulkanInstanceKHR); PROC(xrGetVulkanGraphicsDevice2KHR); PROC(xrCreateVulkanDeviceKHR);
  XrGraphicsRequirementsVulkan2KHR req = {XR_TYPE_GRAPHICS_REQUIREMENTS_VULKAN2_KHR}; CK(xrGetVulkanGraphicsRequirements2KHR(inst, sys, &req));
  VkApplicationInfo app = {VK_STRUCTURE_TYPE_APPLICATION_INFO, 0, "xrcalib", 1, "none", 1, VK_API_VERSION_1_1};
  VkInstanceCreateInfo vici = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, 0, 0, &app};
  XrVulkanInstanceCreateInfoKHR xvi = {XR_TYPE_VULKAN_INSTANCE_CREATE_INFO_KHR, 0, sys, 0, vkGetInstanceProcAddr, &vici};
  VkInstance vki; VkResult vr; CK(xrCreateVulkanInstanceKHR(inst, &xvi, &vki, &vr)); VK(vr);
  XrVulkanGraphicsDeviceGetInfoKHR gdi = {XR_TYPE_VULKAN_GRAPHICS_DEVICE_GET_INFO_KHR, 0, sys, vki}; VkPhysicalDevice pd; CK(xrGetVulkanGraphicsDevice2KHR(inst, &gdi, &pd));
  uint32_t nq = 0; vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, NULL);
  VkQueueFamilyProperties *qf = calloc(nq ? nq : 1, sizeof(*qf));
  if (!qf) { fprintf(stderr, "out of memory\n"); return 1; }
  vkGetPhysicalDeviceQueueFamilyProperties(pd, &nq, qf);
  uint32_t qfi = 0; while (qfi < nq && !(qf[qfi].queueFlags & VK_QUEUE_GRAPHICS_BIT)) qfi++;
  free(qf);
  if (qfi >= nq) { fprintf(stderr, "no Vulkan graphics queue family found\n"); return 1; }
  float prio = 1; VkDeviceQueueCreateInfo dq = {VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, 0, 0, qfi, 1, &prio};
  VkDeviceCreateInfo dci = {VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, 0, 0, 1, &dq};
  XrVulkanDeviceCreateInfoKHR xvd = {XR_TYPE_VULKAN_DEVICE_CREATE_INFO_KHR, 0, sys, 0, vkGetInstanceProcAddr, pd, &dci};
  VkDevice dev; CK(xrCreateVulkanDeviceKHR(inst, &xvd, &dev, &vr)); VK(vr);
  VkQueue q; vkGetDeviceQueue(dev, qfi, 0, &q);
  VkCommandPoolCreateInfo cpi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, 0, VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, qfi};
  VkCommandPool pool; VK(vkCreateCommandPool(dev, &cpi, 0, &pool));
  VkCommandBufferAllocateInfo cai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, 0, pool, VK_COMMAND_BUFFER_LEVEL_PRIMARY, 1};
  VkCommandBuffer cb; VK(vkAllocateCommandBuffers(dev, &cai, &cb));
  VkFenceCreateInfo fci = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO}; VkFence fence; VK(vkCreateFence(dev, &fci, 0, &fence));
  g_dev = dev; g_cb = cb; g_q = q; g_fence = fence;

  XrGraphicsBindingVulkan2KHR gb = {XR_TYPE_GRAPHICS_BINDING_VULKAN2_KHR, 0, vki, pd, dev, qfi, 0};
  XrSessionCreateInfo sci = {XR_TYPE_SESSION_CREATE_INFO, &gb, 0, sys}; XrSession ses; CK(xrCreateSession(inst, &sci, &ses));

  uint32_t nf = 0; CK(xrEnumerateSwapchainFormats(ses, 0, &nf, NULL));
  if (nf == 0) { fprintf(stderr, "no swapchain formats offered by runtime\n"); return 1; }
  int64_t *fmts = calloc(nf, sizeof(*fmts));
  if (!fmts) { fprintf(stderr, "out of memory\n"); return 1; }
  CK(xrEnumerateSwapchainFormats(ses, nf, &nf, fmts));
  int64_t fmt = fmts[0]; for (uint32_t i = 0; i < nf; i++) if (fmts[i] == VK_FORMAT_R8G8B8A8_SRGB || fmts[i] == VK_FORMAT_B8G8R8A8_SRGB) { fmt = fmts[i]; break; }
  free(fmts);
  XrSwapchainCreateInfo swci = {XR_TYPE_SWAPCHAIN_CREATE_INFO, 0, 0, XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT, fmt, 1, 32, 32, 1, 1, 1};
  XrSwapchain sc; CK(xrCreateSwapchain(ses, &swci, &sc));
  uint32_t ni = 0; CK(xrEnumerateSwapchainImages(sc, 0, &ni, NULL));
  if (ni == 0) { fprintf(stderr, "swapchain has 0 images\n"); return 1; }
  XrSwapchainImageVulkan2KHR *imgs = calloc(ni, sizeof(*imgs));
  if (!imgs) { fprintf(stderr, "out of memory\n"); return 1; }
  for (uint32_t i = 0; i < ni; i++) imgs[i] = (XrSwapchainImageVulkan2KHR){XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR};
  CK(xrEnumerateSwapchainImages(sc, ni, &ni, (XrSwapchainImageBaseHeader *)imgs));
  XrSwapchain sc2; CK(xrCreateSwapchain(ses, &swci, &sc2)); uint32_t ni2 = 0;
  CK(xrEnumerateSwapchainImages(sc2, 0, &ni2, NULL));
  if (ni2 == 0) { fprintf(stderr, "second swapchain has 0 images\n"); return 1; }
  XrSwapchainImageVulkan2KHR *imgs2 = calloc(ni2, sizeof(*imgs2));
  if (!imgs2) { fprintf(stderr, "out of memory\n"); return 1; }
  for (uint32_t i = 0; i < ni2; i++) imgs2[i] = (XrSwapchainImageVulkan2KHR){XR_TYPE_SWAPCHAIN_IMAGE_VULKAN2_KHR};
  CK(xrEnumerateSwapchainImages(sc2, ni2, &ni2, (XrSwapchainImageBaseHeader *)imgs2));

  // Gaze action.
  XrActionSetCreateInfo asi = {XR_TYPE_ACTION_SET_CREATE_INFO}; strcpy(asi.actionSetName, "calib"); strcpy(asi.localizedActionSetName, "calib");
  XrActionSet as; CK(xrCreateActionSet(inst, &asi, &as));
  XrActionCreateInfo aci = {XR_TYPE_ACTION_CREATE_INFO, 0, "gaze", XR_ACTION_TYPE_POSE_INPUT, 0, 0, "gaze"}; XrAction act; CK(xrCreateAction(as, &aci, &act));
  XrPath pg, pp; xrStringToPath(inst, "/user/eyes_ext/input/gaze_ext/pose", &pg); xrStringToPath(inst, "/interaction_profiles/ext/eye_gaze_interaction", &pp);
  XrActionSuggestedBinding b = {act, pg}; XrInteractionProfileSuggestedBinding sb = {XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING, 0, pp, 1, &b};
  CK(xrSuggestInteractionProfileBindings(inst, &sb));
  XrActionSpaceCreateInfo asci = {XR_TYPE_ACTION_SPACE_CREATE_INFO, 0, act, 0, {{0,0,0,1},{0,0,0}}}; XrSpace gs; CK(xrCreateActionSpace(ses, &asci, &gs));
  XrReferenceSpaceCreateInfo rsi = {XR_TYPE_REFERENCE_SPACE_CREATE_INFO, 0, XR_REFERENCE_SPACE_TYPE_VIEW, {{0,0,0,1},{0,0,0}}}; XrSpace view; CK(xrCreateReferenceSpace(ses, &rsi, &view));
  XrSessionActionSetsAttachInfo ai = {XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO, 0, 1, &as}; CK(xrAttachSessionActionSets(ses, &ai));

  int running = 0; double t_start = 0, phase_t0 = 0;
  long rows[NCAL] = {0}, frames = 0;
  enum CalPhase phase = PH_DELAY;
  int idx = 0;
  float from_yaw = 0.0f, from_pitch = 0.0f;
  float stab_y[STAB_WIN] = {0}, stab_p[STAB_WIN] = {0};
  int stab_n = 0;

  for (;;) {
    XrEventDataBuffer ev = {XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(inst, &ev) == XR_SUCCESS) {
      if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
        XrSessionState s = ((XrEventDataSessionStateChanged *)&ev)->state;
        if (s == XR_SESSION_STATE_READY) {
          XrSessionBeginInfo bi = {XR_TYPE_SESSION_BEGIN_INFO, 0, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO};
          CK(xrBeginSession(ses, &bi));
          running = 1;
          t_start = now_s();
          phase_t0 = t_start;
        }
        if (s == XR_SESSION_STATE_STOPPING || s == XR_SESSION_STATE_EXITING || s == XR_SESSION_STATE_LOSS_PENDING) goto done;
      }
      ev.type = XR_TYPE_EVENT_DATA_BUFFER;
    }
    if (!running) { usleep(20000); continue; }

    if (live) {
      if (now_s() - t_start > live_s) break;
      XrFrameState fs = {XR_TYPE_FRAME_STATE}; CK(xrWaitFrame(ses, 0, &fs)); CK(xrBeginFrame(ses, 0));
      fill_rgb(sc2, imgs2, 0.35f, 0.35f, 0.35f);
      fill_rgb(sc, imgs, 1.0f, 1.0f, 1.0f);
      XrActiveActionSet aas = {as, XR_NULL_PATH}; XrActionsSyncInfo syi = {XR_TYPE_ACTIONS_SYNC_INFO, 0, 1, &aas}; xrSyncActions(ses, &syi);
      XrCompositionLayerQuad quads[NLIVE + 1]; const XrCompositionLayerBaseHeader *layers[NLIVE + 1]; uint32_t n = 0;
      for (int i = 0; i < NLIVE; i++) quads[n++] = quad_at(view, sc2, LIVE_YAWS[i % 5], LIVE_PITCHES[i / 5], 1.0f);
      XrSpaceLocation loc = {XR_TYPE_SPACE_LOCATION}; xrLocateSpace(gs, view, fs.predictedDisplayTime, &loc);
      if (loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) {
        XrQuaternionf g = loc.pose.orientation;
        float x = -2 * (g.x * g.z + g.w * g.y), y = -2 * (g.y * g.z - g.w * g.x), z = -(1 - 2 * (g.x * g.x + g.y * g.y));
        float yaw = atan2f(x, -z) * 180 / (float)M_PI, pitch = atan2f(y, hypotf(x, z)) * 180 / (float)M_PI;
        quads[n++] = quad_at(view, sc, yaw, pitch, 0.6f); rows[0]++;
        if (frames % 90 == 0) { printf("gaze yaw %+6.1f pitch %+6.1f\n", yaw, pitch); fflush(stdout); }
      }
      for (uint32_t i = 0; i < n; i++) layers[i] = (XrCompositionLayerBaseHeader *)&quads[i];
      XrFrameEndInfo fei = {XR_TYPE_FRAME_END_INFO, 0, fs.predictedDisplayTime, XR_ENVIRONMENT_BLEND_MODE_OPAQUE, n, layers};
      CK(xrEndFrame(ses, &fei)); frames++;
      continue;
    }

    // Wandering-dot 2-wave adaptive calibration state machine
    double now = now_s();
    double dt = now - phase_t0;
    float yaw = CAL_YAW[idx], pitch = CAL_PITCH[idx];
    float dot_deg = 1.15f;
    float cr = 1.0f, cg = 1.0f, cb_c = 1.0f;

    switch (phase) {
      case PH_DELAY:
        yaw = CAL_YAW[0]; pitch = CAL_PITCH[0];
        cr = 0.25f; cg = 0.78f; cb_c = 0.98f; // calm cyan while getting ready
        dot_deg = 1.20f;
        if (dt >= delay) { phase = PH_COLLECT; phase_t0 = now; stab_n = 0; }
        break;
      case PH_GLIDE: {
        float u = smoothstep((float)(dt / glide_s));
        yaw = from_yaw + (CAL_YAW[idx] - from_yaw) * u;
        pitch = from_pitch + (CAL_PITCH[idx] - from_pitch) * u;
        cr = 0.50f; cg = 0.58f; cb_c = 0.68f; // soft grey while gliding
        dot_deg = 1.25f;
        if (dt >= glide_s) { phase = PH_SETTLE; phase_t0 = now; }
        break;
      }
      case PH_SETTLE:
        cr = 0.35f; cg = 0.80f; cb_c = 0.98f; // cyan while eye settles
        dot_deg = 1.20f;
        if (dt >= settle_s) { phase = PH_COLLECT; phase_t0 = now; stab_n = 0; }
        break;
      case PH_COLLECT: {
        float frac = (float)rows[idx] / (float)target_samples;
        if (frac > 1.0f) frac = 1.0f;
        dot_deg = 1.20f - 0.30f * frac; // subtly shrinks as it locks in
        cr = 1.0f; cg = 1.0f; cb_c = 1.0f;
        break;
      }
      case PH_LOCKED:
        cr = 0.18f; cg = 0.92f; cb_c = 0.58f; // green flash on lock
        dot_deg = 0.95f;
        if (dt >= lock_flash_s) {
          from_yaw = CAL_YAW[idx];
          from_pitch = CAL_PITCH[idx];
          idx++;
          if (idx >= NCAL) { completed = 1; goto done; }
          phase = PH_GLIDE;
          phase_t0 = now;
        }
        break;
    }

    XrFrameState fs = {XR_TYPE_FRAME_STATE}; CK(xrWaitFrame(ses, 0, &fs)); CK(xrBeginFrame(ses, 0));
    fill_rgb(sc, imgs, cr, cg, cb_c);
    XrCompositionLayerQuad quad = quad_at(view, sc, yaw, pitch, dot_deg);
    const XrCompositionLayerBaseHeader *layers[] = {(XrCompositionLayerBaseHeader *)&quad};
    XrFrameEndInfo fei = {XR_TYPE_FRAME_END_INFO, 0, fs.predictedDisplayTime, XR_ENVIRONMENT_BLEND_MODE_OPAQUE, 1, layers};
    CK(xrEndFrame(ses, &fei)); frames++;

    XrActiveActionSet aas = {as, XR_NULL_PATH}; XrActionsSyncInfo syi = {XR_TYPE_ACTIONS_SYNC_INFO, 0, 1, &aas}; xrSyncActions(ses, &syi);
    if (phase == PH_COLLECT) {
      XrSpaceLocation loc = {XR_TYPE_SPACE_LOCATION}; xrLocateSpace(gs, view, fs.predictedDisplayTime, &loc);
      if (loc.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT) {
        XrQuaternionf g = loc.pose.orientation;
        float x = -2 * (g.x * g.z + g.w * g.y), y = -2 * (g.y * g.z - g.w * g.x), z = -(1 - 2 * (g.x * g.x + g.y * g.y));
        fprintf(out, "%.3f,%d,%.1f,%.1f,%.5f,%.5f,%.5f\n", now_s(), idx, CAL_YAW[idx], CAL_PITCH[idx], x, y, z);
        rows[idx]++;
        float gy = atan2f(x, -z) * 180.0f / (float)M_PI;
        float gp = atan2f(y, hypotf(x, z)) * 180.0f / (float)M_PI;
        stab_y[stab_n % STAB_WIN] = gy;
        stab_p[stab_n % STAB_WIN] = gp;
        stab_n++;
      }
      double cdt = now_s() - phase_t0;
      if ((cdt >= min_collect_s && rows[idx] >= target_samples && window_is_stable(stab_y, stab_p, stab_n)) ||
          cdt >= max_hold) {
        phase = PH_LOCKED;
        phase_t0 = now_s();
      }
    }
  }
done:
  if (out) fclose(out);
  free(imgs);
  free(imgs2);
  if (running) xrEndSession(ses);
  xrDestroySwapchain(sc2);
  xrDestroySwapchain(sc);
  xrDestroySpace(gs);
  xrDestroySpace(view);
  xrDestroySession(ses);
  xrDestroyInstance(inst);
  if (live) { printf("frames %ld, gaze valid %ld\n", frames, rows[0]); return 0; }
  printf("frames %ld; valid gaze rows per target:", frames);
  for (int i = 0; i < NCAL; i++) printf(" %ld", rows[i]);
  printf("\n");
  if (!completed) { fprintf(stderr, "calibration interrupted before all %d targets were shown\n", NCAL); return 3; }
  int total_ok = 0, upper_ok = 0, lower_ok = 0;
  for (int i = 0; i < NCAL; i++) {
    if (rows[i] > 0) {
      total_ok++;
      if (CAL_PITCH[i] > 0.0f) upper_ok++;
      else if (CAL_PITCH[i] < 0.0f) lower_ok++;
    }
  }
  if (total_ok < 5 || upper_ok < 2 || lower_ok < 2) {
    fprintf(stderr, "insufficient valid gaze targets (%d/%d; upper %d, lower %d)\n",
            total_ok, NCAL, upper_ok, lower_ok);
    return 4;
  }
  return 0;
}
