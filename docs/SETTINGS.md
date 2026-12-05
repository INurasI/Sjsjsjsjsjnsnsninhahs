# SETTINGS — what the player can change, and when it takes effect

> The settings live in one plain text file, `settings.ini`, in the app's private
> directory (`/data/data/com.minininjas.android/files/settings.ini`). The
> launcher writes it, the port reads it. The format is `key = value`, one per
> line; `#` starts a comment. Unknown keys are ignored, so a file written by a
> newer build stays usable by an older one.

## Where the settings are

| Where | What |
|---|---|
| Launcher → **Settings** | The full screen. Everything below is here. |
| In game → **MENU** (top right) | The two settings that work while the game runs: the frame rate limit and the counter. |
| `settings.ini` | The file both sides read. |

## The settings

| Setting | Values | Default | When it takes effect |
|---|---|---|---|
| **Frame rate** | Unlimited / 30 FPS / 60 FPS | Unlimited | Live (in-game menu) and on the next start |
| **Render resolution** | 100% (1280x720) / 85% (1088x608) / 75% (960x544) | 100% | Next start |
| **GPU profile** | Automatic / Adreno / Mali / Helio / Generic | Automatic | Next start |
| **FPS counter** | On / Off | On | Live (in-game menu) and on the next start |
| **V-Sync** | On / Off | On | Next start |
| **On-screen gamepad** | On / Off | On | Next start |
| **Graphics API** | Vulkan | — | Not changeable, see below |

### Frame rate

"Unlimited" is as fast as the device manages, and the game is not made to wait
for the display. With V-Sync on it is the display that decides the rate (60 on
a 60 Hz panel). 30 and 60 are hard limits: the port holds the frame back before
it is shown, so the game itself slows down rather than the picture stuttering.

The game asks for the panel's fastest mode on startup (`preferredDisplayModeId`),
so a 90 or 120 Hz phone can show more than 60 frames a second when the device
is fast enough.

### Render resolution

This is the game's **own** render resolution, not the window's: the game draws
into smaller surfaces and the presenter scales the result up to the screen. On a
weak phone this is the setting that buys the most frames, because it cuts the
pixels the GPU has to fill.

100% is the game's native 1280x720 and is the default. 85% and 75% are rounded
to 16-pixel tiles, which is what the game's own rectangles use.

The resolution is applied by patching the game's render mode table at a fixed
address in the executable. If the executable is not the revision this port
knows, the patch is refused and the game runs at 100% rather than at a broken
resolution.

### GPU profile

The profile decides how the port presents frames and how much memory the
texture cache may use.

| Profile | Present mode | Texture cache |
|---|---|---|
| Adreno | FIFO, relaxed wait, no mailbox | 384 / 768 MB |
| Mali | FIFO, relaxed wait, no mailbox | 160 / 320 MB |
| Helio / Kirin | FIFO, strict wait, no mailbox | 160 / 320 MB |
| Generic | Mailbox, relaxed wait | 384 / 768 MB |

"Automatic" picks the profile from the GPU the device reports through OpenGL
ES (`GL_RENDERER`): Adreno, Mali, Immortalis, Maleoon, Helio and Kirin are
recognised. The detected GPU is shown at the top of the settings screen.

Mali does not implement `VK_PRESENT_MODE_MAILBOX_KHR` at all, so asking for it
only makes the presenter try and fall back. The smaller texture cache on Mali
and Helio is about the phone's total memory: the SDK's own limit of 768 MB can
ask for more than a 3 GB phone will give.

### Graphics API

Vulkan. The Xbox 360 GPU is translated to Vulkan and to nothing else. The SDK
carries an OpenGL ES presenter, but there is no OpenGL ES version of the Xenos
renderer behind it, so an OpenGL ES mode would draw nothing. Writing that
renderer is a second full backend, not a switch.

## Reading the file by hand

```sh
adb shell run-as com.minininjas.android cat files/settings.ini
```

```
# Mini Ninjas settings. Written by the launcher, read by the port.
fps_counter = true
fps_limit = 0
render_scale = 100
vsync = true
touch_controls = true
gpu_profile = auto
api = vulkan
```

## What is not a setting

- **The graphics API.** See above.
- **The shader translation.** The Xenos microcode is translated to SPIR-V while
  the pipelines are created; there is nothing to choose.
- **The window size.** The game is 16:9 and the phone is not; the presenter
  scales and letterboxes as it sees fit.
