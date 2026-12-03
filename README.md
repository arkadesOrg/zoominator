# Zoominator – Smart Scene Zoom & Follow for OBS Studio

[![Watch the demo](https://img.youtube.com/vi/R3KQnsnzIAM/0.jpg)](https://www.youtube.com/watch?v=R3KQnsnzIAM)

Zoominator is an OBS Studio plugin that dynamically **zooms and pans the entire scene** to follow your mouse, keeping the focus exactly where the action happens.

It operates at the **scene level**, meaning it works with any source automatically no per-source setup, no dock, no complexity.

---

## What It Does

- **Scene-wide Zoom & Pan**  
  Smoothly transforms the entire scene based on mouse position.

- **Smart Clamping**  
  Ensures the canvas is always fully covered no black edges, even with cropped sources.

- **Mouse-Driven Focus**  
  Choose where the zoom is anchored: the canvas center, the cursor position at
  trigger time (static), or the cursor position with continuous following.

- **Ultrawide Edge Tracking**
  Optionally keeps the cursor centered until the captured scene reaches an edge.

- **Follow Edge Zone**
  Optionally holds the zoomed view still while the cursor stays in its middle, and
  pans only when the cursor reaches the outer part of the view (a camera dead zone).

- **Idle Freeze**
  Pauses mouse following after a configurable idle timeout and resumes on movement.

- **Click Highlight (Halo)**  
  Optional click-only visual feedback using a configurable halo.

- **Flexible Activation**  
  Toggle or hold behavior with customizable key combinations.

- **Wheel Zoom (Windows and X11)**
  With Mouse X2 in toggle mode and no modifiers, hold the button and scroll to
  change zoom. Release the button to keep the selected level, or click it
  without scrolling to reset. The plugin consumes wheel events during the
  gesture so the application below the pointer does not scroll.

---

## Installation

> **Requirements:** Zoominator 2.1.0 and newer are built against **OBS Studio 33** and
> need OBS 33.0 or later. On OBS 31 / 32 keep using
> [Zoominator 2.0.6](https://github.com/mmlTools/zoominator/releases/tag/2.0.6).

OBS 33 changed where third-party plugins live. The locations below are the ones OBS 33
supports; plugins in the old locations are marked **Legacy** in OBS's plugin manager.

### Windows

1. Download the latest `zoominator-<version>-windows-x64.zip` release.
2. Extract the archive into `C:\ProgramData\obs-studio\plugins\`, so you end up with:
   ```
   C:\ProgramData\obs-studio\plugins\zoominator\zoominator.dll
   C:\ProgramData\obs-studio\plugins\zoominator\data\locale\
   ```
   For a portable OBS, use `<OBS folder>\plugins\` instead.
3. If you are upgrading from an older Zoominator, delete the old files from your OBS folder:
   `obs-plugins\64bit\zoominator.dll` and `data\obs-plugins\zoominator\`.
4. Restart OBS.

> **Troubleshooting:** If Zoominator appears in the OBS `Tools` menu as `Menu.Tools.Zoominator` instead of `Zoominator`, the required localization files may not have been installed. Reinstall the plugin using the complete release archive.

### macOS
1. Download the `.pkg` from releases
2. Install and restart OBS

The installer places the plugin in
`~/Library/Application Support/obs-studio/plugins/zoominator.plugin`.

### Linux (X11)
On Ubuntu 26.04, install the `.deb` from releases. It places the plugin in
`/usr/lib/x86_64-linux-gnu/obs-modules/plugins/` and its data in
`/usr/share/obs/obs-modules/plugins/zoominator/`, which is where OBS from the
[OBS PPA](https://launchpad.net/~obsproject/+archive/ubuntu/obs-studio) looks.

If you use the `.deb` from the OBS releases page (it installs under `/usr/local`), or want to
install for a single user, copy the files to:
```
~/.local/share/obs-studio/plugins/zoominator/zoominator.so
~/.local/share/obs-studio/plugins/zoominator/data/locale/
```
Then restart OBS. If you are upgrading, remove any old copy from
`~/.config/obs-studio/plugins/`.

### Linux (Flatpak, X11)
For OBS Studio installed from Flathub, Zoominator can be built as a plugin extension of
the OBS Flatpak. It is not published on Flathub yet, so build it with `flatpak-builder`:
```bash
git clone https://github.com/mmlTools/zoominator.git
cd zoominator
flatpak-builder --user --install --install-deps-from=flathub --force-clean \
  build_flatpak build-aux/flatpak/com.obsproject.Studio.Plugin.Zoominator.json
```
Then restart OBS. OBS has to run in an X11 session, as with the other Linux packages; see
[build-aux/flatpak](build-aux/flatpak/README.md) for details.

---

## Build from Source

The build follows the official OBS plugin template: `buildspec.json` pins the OBS
sources and the pre-built dependencies (currently OBS 33.0.1 and obs-deps
2026-10-23), and CMake downloads and verifies them on first configure.

### Requirements
- CMake 3.28 or newer
- **Windows:** Visual Studio 2026 with the Windows 11 SDK 10.0.26100
- **macOS:** Xcode 26.5 or newer (macOS 13.0 deployment target, universal binary)
- **Linux:** Ubuntu 26.04 with `obs-studio` 33 from the
  [OBS PPA](https://launchpad.net/~obsproject/+archive/ubuntu/obs-studio) (it includes the
  libobs development files, so do not install Ubuntu's `libobs-dev`), Qt 6 development
  packages, X11 / Xrandr / XInput2 headers

### Steps
```bash
git clone https://github.com/mmlTools/zoominator.git
cd zoominator

# Windows
cmake --preset windows-x64
cmake --build --preset windows-x64 --config RelWithDebInfo

# macOS
cmake --preset macos
cmake --build --preset macos

# Linux
cmake --preset ubuntu-x86_64
cmake --build --preset ubuntu-x86_64
```

The built plugin lands in `build_<arch>/rundir/<config>/zoominator/` in the OBS 33 layout
(on macOS, `build_macos/rundir/<config>/zoominator.plugin`). To test it locally, set
`OBS_PLUGINS_PATH` to the `rundir/<config>` folder before starting OBS, or copy the
`zoominator` folder into `C:\ProgramData\obs-studio\plugins\` (Windows) or
`~/.local/share/obs-studio/plugins/` (Linux).

### Releasing (maintainers)

CI never builds on a plain push; builds are started by hand and the tag reuses them.

1. Bump `version` in `buildspec.json`, commit and push to `main`.
2. In GitHub **Actions → Build → Run workflow**, pick `Release` and run it.
   The run summary prints the exact `git tag` command for that commit.
3. Tag the built commit with the same version and push the tag:
   ```bash
   git tag 2.1.0 <commit>
   git push origin 2.1.0
   ```
4. The **Push** workflow finds the successful Build run for that commit, downloads
   its artifacts and attaches them, with checksums, to the GitHub release
   (created as a draft if it does not exist yet). Nothing is rebuilt. If no Build
   run exists for the tagged commit, it builds once as a fallback.

The tag must match the `buildspec.json` version; the workflow fails otherwise.

## Compatibility Notes

- **OBS Studio:** 33.0 or newer (Zoominator 2.1.0+). Use 2.0.6 on OBS 31 / 32.
- **Windows:** Full support (global input, smooth tracking, and Mouse X2 + wheel zoom)
- **macOS:** Requires Accessibility permissions for input tracking
- **Linux (X11):** Supported via XInput2
- **Wheel zoom:** Supported on Windows and Linux X11. Zoom-in and zoom-out sensitivity, minimum and
  maximum zoom, and animation durations are configurable in the Advanced tab.
- **Wayland:** Cursor tracking uses the cursor position reported by a compatible
  OBS PipeWire screen or window capture. Use the OBS build with the
  `get_cursor_position` procedure, enable **Show Cursor** on the capture, and add
  it directly to the current scene, then select it in Zoominator. Tracking
  pauses when the capture has no
  usable cursor position. Use **Tools → Zoominator: Toggle Zoom** on native
  Wayland, where the XInput2 triggers are unavailable.

---

## Use Cases

- Tutorials & live coding  
- Product demos  
- Gameplay & analysis  
- Vertical / short-form content  

---

## Notes

Zoominator behaves like a **virtual camera system inside OBS**, applying transformations at the scene level for maximum flexibility and reliability.

## Clang format fix

```bash
git add --chmod=+x build-aux/.run-format.zsh build-aux/run-clang-format build-aux/run-gersemi build-aux/run-swift-format build-aux/.functions/*
git add --renormalize .
git commit -m "Make build scripts executable and normalize line endings"
```

```gitattributes
.gitattributes
*.sh text eol=lf
*.zsh text eol=lf
.github/scripts/** text eol=lf
.functions/* text eol=lf
run-clang-format text eol=lf
run-gersemi text eol=lf
run-swift-format text eol=lf
.run-format.zsh text eol=lf
```

```bash
git add --renormalize .
git commit -m "Normalize line endings for Unix scripts"
git push
```

## Pointinator input interface

Pointinator owns `org.arkades.Pointinator` on the session D-Bus. Its object at
`/org/arkades/Pointinator` implements `org.arkades.Pointinator.Input1`.

| Message | D-Bus signature | Behavior |
| --- | --- | --- |
| `Start` | `o` → empty | The caller supplies a unique session object path under `/org/arkades/Pointinator/sessions/`. Pointinator associates it with the caller's unique D-Bus name and starts sending frames after a successful reply. |
| `Stop` | `o` → empty | End that caller's session. Stopping an already-ended session is harmless. |
| `InputFrame` | `tsdda{sv}` | A signal emitted at the session path and addressed only to its caller. The fields are monotonic time in microseconds, output name, output-local logical X and Y, and a dictionary of changes. |

The output name identifies a compositor output, for example `DP-1`. The top-left
corner is `(0, 0)`. Positions use logical pixels before capture scaling or
cropping. The timestamp must be nondecreasing within a session.

| Dictionary key | D-Bus type | Meaning |
| --- | --- | --- |
| `device` | `s` | Required on each frame. `mouse` or `pen`. |
| `button` and `pressed` | `s`, `b` | Optional pair for a button change. Suggested names are `left`, `middle`, `right`, `back`, and `forward`. |
| `tip_down` | `b` | Optional pen-tip contact change. |
| `pressure` | `u` | Optional pen pressure change on a scale from 0 to 65535. |

Absent keys mean no change. Pointinator should include the current tip and pressure
state in the first pen frame and drop the session if its caller disconnects.
Motion-only frames can carry just `device`. Pointinator must continue delivering
normal input to Wayland applications.

In Zoominator, enable **Trigger → Enable Pointinator input** and click **Apply**.
Once Pointinator connects, select **Target → Behavior → Hold**. Pick a **Mouse
Button** under **Trigger** and click **Apply**. Include the capture under
**Sources**. Hold the button for 350 ms to zoom. Releasing it restores the view.
Single and double clicks with short presses do not trigger zoom.
The default **X1** corresponds to the mouse's **Back** button. Hold is
unavailable on Wayland while the Pointinator session is disconnected.

**Advanced → Pressure boost → Zoom boost** adjusts how much pressure adds to an active
zoom, including focus-zone zoom. At the default 50%, full pressure raises a
2× zoom to 2.5×. The boost ramps in and holds briefly across pen lifts between
strokes before easing back to 2×. Set the boost to **Off** to keep magnification
independent of pressure.

Enable **Advanced → Show click halo** to flash a ring on Pointinator mouse
presses. The halo uses the visible PipeWire capture's cursor
position. It works during Focus Zone and manual zoom. Enable **Show halo when
not zoomed** for clicks at the regular view.

**Affect animation duration** lengthens zoom-in and zoom-out. **Affect animation
speed** slows zoom and pointer-follow smoothing as pressure increases.

With **Affect cursor halo** enabled, a smoothed ring follows the pen while it
reports pressure, at normal or zoomed magnification. Its diameter and stroke
thickness grow with pressure, up to five times normal. With the option disabled,
pen pressure suppresses the halo.
