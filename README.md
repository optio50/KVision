<p align="center">
  <img src="images/512.png" width="320" alt="KVision logo">
</p>

<h1 align="center">KVision</h1>

<p align="center">Personal Linux CCTV client for live Hikvision and RTSP camera walls, playback, and PTZ control.</p>

**KVision is primarily for Hikvision equipment.** That includes Hikvision cameras and recorders sold under another brand, when they still speak Hikvision's own protocol. Discovery, the camera list, playback, PTZ, detection, and smart search all use that protocol. A saved RTSP, HTTP or HTTPS stream address, including an HLS `.m3u8` playlist, can still show a picture on a tile but will not have the ability to do smart events / tools.

**AI image search.** Ask KVision in natural language what you are searching for and KVision looks through the event pictures it has already saved on this computer and shows them below, best match first, and offers to play the saved video. Nothing is uploaded. Index the pictures once: Settings, Detection, Picture tools, Index saved pictures.

**YOLO bounding boxes.** Right-click a Hikvision tile, choose VCA, and tick YOLO26n Boxes. Light blue boxes, with the name just outside, are drawn on the live picture. Up to four cameras can be on at once. A discrete AMD or NVIDIA card is asked during install. Answering no leaves that row off until Settings, Detection, Picture tools installs it. The card holds the model only while the boxes are on. Closing KVision lets it go. Nothing is uploaded.

<p align="center">
  <a href="https://paypal.me/optio50"><img src="images/donate.svg" width="300" alt="Support KVision: donate with PayPal"></a>
</p>

## Screenshots

| Twenty cameras | Large camera and five small |
| :---: | :---: |
| <a href="images/screenshot_wall.png"><img src="images/screenshot_wall.png" width="350" alt="Twenty cameras"/></a> | <a href="images/screenshot_large.png"><img src="images/screenshot_large.png" width="350" alt="Large camera and five small"/></a> |

| Camera menu | Cycle |
| :---: | :---: |
| <a href="images/screenshot_menu.png"><img src="images/screenshot_menu.png" width="350" alt="Camera menu"/></a> | <a href="images/screenshot_cycle.png"><img src="images/screenshot_cycle.png" width="350" alt="Cycle"/></a> |

| One camera | Presets |
| :---: | :---: |
| <a href="images/screenshot_one.png"><img src="images/screenshot_one.png" width="350" alt="One camera"/></a> | <a href="images/screenshot_presets.png"><img src="images/screenshot_presets.png" width="350" alt="Presets"/></a> |

| Recorders | Detection |
| :---: | :---: |
| <a href="images/screenshot_recorders.png"><img src="images/screenshot_recorders.png" width="350" alt="Recorders"/></a> | <a href="images/screenshot_detection.png"><img src="images/screenshot_detection.png" width="350" alt="Detection"/></a> |

| Camera tools | Archive |
| :---: | :---: |
| <a href="images/screenshot_tools.png"><img src="images/screenshot_tools.png" width="350" alt="Camera tools"/></a> | <a href="images/screenshot_archive.png"><img src="images/screenshot_archive.png" width="350" alt="Archive"/></a> |

| Smart search |
| :---: |
| <a href="images/screenshot_smart.png"><img src="images/screenshot_smart.png" width="350" alt="Smart search"/></a> |

These screenshots are of this version. The camera pictures are fictional, and the controls, menus, and settings are the current interface.

This repository is a personal fork of the upstream KVision/cctv-viewer project. It keeps the original application and adds the fixes and features I use on my own system, shared in case they are useful to others.

KVision is an independent, Linux-only fork. It starts from [Arkanista/KVision](https://github.com/Arkanista/KVision) release 2.7.5 and no longer tracks upstream. See [What this fork adds](#what-this-fork-adds-to-upstream-kvision) for the short list, and `CHANGELOG.md` for the full history.

## Get it

For Debian, Ubuntu and Linux Mint. Open a terminal and run:

```bash
git clone https://github.com/optio50/KVision.git
cd KVision
./install.sh
```

The installer asks for your password once (to install the packages KVision needs), builds the program, and adds **KVision** to your applications menu. The first build takes a few minutes. When it says "Done", open KVision from the menu.

- **Keep the KVision folder where it is.** The menu entry points to it.
- **Update:** `cd KVision && ./install.sh --update`. A new release shows as a green notice in the settings window. It also restarts the background detection logger if that is running, and it updates the yt-dlp copy KVision installed. Close and reopen KVision afterwards.
- **Remove:** `./install.sh --uninstall` removes the menu entry, KVision's yt-dlp, and the build. Your settings in `~/.config/KVision` are kept, and so is a yt-dlp program you installed yourself. Delete the folder to remove everything. Settings, Detection, Picture tools puts each tool on one row, and Remove on that row removes only that tool. `./install.sh --remove-upscayl`, `--remove-picture`, `--remove-other`, and `--remove-yolo-live` do the same from a terminal. KVision, settings, and saved pictures stay. When a file needs administrator permission, the Picture tools screen asks for the password in a dialog. A terminal command asks at the prompt.
- **YouTube:** the installer downloads the official yt-dlp program into `~/.local/share/kvision/` when that copy is missing. `./kvision` adds that folder at the end of PATH, so a yt-dlp you already have is used first. `./install.sh --no-youtube` skips the download. If the download fails, KVision still installs and YouTube stays off.
- **Picture tools:** After KVision is installed, the installer says when Upscayl, natural language picture search, or the "Other" picture detector is missing and asks to install them. When a discrete AMD or NVIDIA card is present, it also asks about YOLO26n live boxes. Answering no leaves that right-click row off. Settings can install, update, or remove them later. No CUDA build and no ROCm are installed. The detector is offered so pictures are not left labeled "Other". Answering yes installs whichever are missing, and starts natural language picture search on this computer only. A no, or a run that cannot ask, leaves them out and says to install them later from Settings, Detection, Picture tools. A failed install still prints the manual steps. Cameras are unaffected. The graphics driver is not installed. If Python's virtual environment is missing, the installer names the python3-venv package and removes a half-made folder. The installer then asks which picture model to download and says that AI search needs an index from Settings, Detection, Picture tools, Index saved pictures. Settings can index the saved event pictures. Each tool has its own row, with Install or Update and Remove on that row. The result stays until Close, and a long result scrolls in that box. An update does not install a tool that is missing. Smart search can also look through every saved picture that already has a description, without the recorder's cameras, days, or tags.
- **Do not run it as root.** Run it as your normal user.
- Tested on Linux Mint 22.3. Other Debian-family systems with Qt 5 should work. On other distributions, see the manual steps below.

### If something goes wrong

- **The build failed:** the last lines are shown on screen and the full log is saved as `install.log` in the KVision folder.
- **Packages not found:** enable the Ubuntu `universe` repository (`sudo add-apt-repository universe`), then run `./install.sh` again.
- **A camera shows no video or stutters:** edit the recorder and set **RTSP Transport** to **TCP**.
- **Black picture on one camera:** try the camera's other stream (Main, Sub or the third stream) from its right-click menu.

## Manual install

Use this if you prefer to install the packages yourself, or you are not on a Debian-family system. Install the Qt 5 (Quick, Multimedia, Controls 2, SVG, Wayland) and FFmpeg development packages, plus CMake and a C++ compiler. On Debian-family systems the exact list is the `PACKAGES` array at the top of `install.sh`.

Then run it straight from the clone:

```bash
git clone https://github.com/optio50/KVision.git
cd KVision
./kvision
```

The first run configures and builds the application in `build/`, then launches it. Later runs start the already built program immediately. Do not run KVision as root. YouTube needs yt-dlp on PATH. `./install.sh` downloads a copy into `~/.local/share/kvision/`, and `./kvision` finds it.

## What this fork adds to upstream KVision

Starting point: [Arkanista/KVision](https://github.com/Arkanista/KVision) release 2.7.5 (29 Oct 2026). Everything below was added after it.

**Detection and audio**

- AI image search of the event pictures already saved on this computer. Ask KVision in natural language what you are searching for and the pictures are listed best match first. Nothing is uploaded.
- YOLO26n bounding boxes on a live Hikvision tile. Right-click the tile, choose VCA, and tick YOLO26n Boxes. Up to four cameras can be on. Nothing is uploaded.
- On-screen event detection: a tile frame and caption such as `HUMAN - LINE` when a camera reports a human, vehicle or animal.
- Smart events (line crossing, intrusion, region entrance and exit) show the detection frame as well as labelled motion.
- Detection also works for cameras behind an NVR, switched on one camera at a time from the right-click menu.
- A setting chooses whether those cameras report directly or through the NVR (one connection, every channel), and which
  kinds of report and which targets show a frame, so motion can be switched off on a windy day.
- The frame label shrinks with the tile, so it stays in proportion in small cells.
- Detection log (`logs/Detection.log`) with the camera's own time, target, event type and recorder, plus `logs/Frames.log` of what tiles showed.
- Detection events window (right-click a tile) with load-more paging, a camera filter, and click-to-play from 10 seconds before the event.
- Hold-to-talk two-way audio through a camera's speaker, including cameras behind an NVR.

**Playback**

- NVR smart events shown on the playback timeline, with previous and next event buttons.
- One-frame advance, 6x speed, and quick-playback seek, event and frame-step controls.
- Mark a range on the timeline and download it.
- Playback of a standalone camera's SD card through the Hikvision SDK search.
- Snapshots of the full image or the zoomed view, named with the camera/NVR time in per-date folders.

**Live view**

- Mouse-driven PTZ pad with double-digit presets and focus near/far controls.
- Right-click camera picker to add or replace a camera, and an **Open camera web UI** entry.
- Third Hikvision stream with the picture aspect ratio kept.
- Mouse-wheel zoom inside a box-zoomed viewport, in live view and playback.
- Mouse-wheel paging between saved layouts.
- Drag a camera from one cell to another to swap them (this did not work in upstream), with the cursor hidden in windowed mode and a startup size guard.
- Merged cells for Panovision cameras work, including resizing and swapping them (they did not work in upstream).
- Per-tile fullscreen badge, channel resolution badge, info badges that hide when idle, and grids up to 18x18.

**Watch TV**

- **Watch TV** on one tile: right-click a tile and choose Watch TV. That tile lists free-TV groups, and a channel plays there only. The other tiles stay on their cameras. The entry stays out of the menu without an internet connection.

**Recorders**

- **Generate Grid** button on recorder cards, and thumbnails that reject corrupt or flat frames.

**Install and build**

- One-command `./install.sh` for Debian, Ubuntu and Linux Mint (install, `--update`, `--uninstall`), including yt-dlp for YouTube, and a clone-and-run `./kvision` launcher.
- Builds on Debian 10 (GCC 9, Qt 5.11).

**Removed from upstream:** Windows support (Linux only), the Debian, Arch and Snap packaging recipes, and every translation except English.

## Build and run

`./kvision` from the repository root is the normal way to run this copy after the dependencies above are installed.

### Manual build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
./build/kvision
```

### Optional system install

```bash
sudo cmake --install build
kvision
```

System installation is optional. `./kvision` from the repository root is the normal way to run it.

## Details of the additions

The same changes as the list above, in more detail. The original application already had live grids, playback, snapshots, downloads, auxiliary windows, layout presets, per-recorder RTSP transport, custom HTTP and RTSP ports, local camera names, settings import and export, and the system statistics panel.

### Live view and PTZ

- **Mouse-driven PTZ:** a pad that stays usable in small and large cells, an on-screen keypad for double-digit preset recall and save, and focus near/far controls with tooltips. The entered preset number clears after a successful save.
- **Cell drag-and-swap:** drag cameras between cells, including merged Panovision cells. The right-click swap action remains. The cursor hides in windowed mode, and a startup size guard stops the main window reopening at a tiny saved size.
- **Right-click menu:** right-click an empty cell and choose **Add camera**. The picker lists recorders. A standalone camera is a one-channel recorder and assigns immediately. A multi-channel recorder expands so you can pick one channel. A filled cell offers **Replace camera**, and the green **+** in the camera list still assigns to the focused cell. There is also an **Open camera web UI** entry.
- **Hold to talk (two-way audio):** hold the microphone badge on a live Hikvision tile to speak through the camera's speaker, release to stop. Works for standalone cameras and for cameras behind an NVR (KVision asks the NVR for the camera's address and talks to the camera directly, so this computer must be able to reach the camera). While you hold it, the other person's voice is played steadily from the talk channel and the picture goes quiet so the two do not stack. Echo cancellation removes what this computer plays from the microphone before the voice is sent. If that voice does not arrive, the picture stays audible when echo cancellation is running, and is silenced when it is not. About one second of speech from the moment the button goes down is kept and sent when the camera accepts, one packet at a time at the camera's own pace. A longer wait keeps the newest second. A quiet microphone sends nothing, so the camera can keep its own microphone open while you are not speaking. Right-click the badge to set the camera's speaker volume (0-100, stored on the camera). The settings window has a microphone picker, a microphone gain slider, an output boost slider and a switch to turn the button off. KVision reads the audio format each camera asks for and encodes to match: G.711 u-law or A-law at 8 kHz, or AAC (for example older doorbells). Other formats are refused with a message on the tile. Needs a camera with a speaker and two-way audio support.
- **On-screen event detection (optional):** when a Hikvision camera reports a human, vehicle or animal, its tile gets a coloured frame and a caption that names the target and the kind of report, for example `HUMAN - MOTION`, `HUMAN - LINE`, `VEHICLE - INTRUSION`, `ANIMAL - ENTER` or `HUMAN - EXIT`. The frame stays up for a hold time you choose (3 to 30 s), and further reports restart it. It listens to what the camera reports (labelled motion, line crossing, intrusion, region entrance and region exit) and does not draw boxes around people. Off by default: turn it on in the settings window under User Interface Settings. Right-click a tile and choose **Detection frame** to switch it on or off for that camera; all tiles of that camera follow. Standalone cameras are on by default once the feature is on. Cameras behind an NVR start off and are switched on one at a time, because KVision connects to each camera directly using the NVR's login.

  > **Important: this depends heavily on the camera's own detection settings.** KVision only shows what the camera decides to report, so the result is only as good as the setup inside each camera. Motion detection with the target types ticked, smart events (line crossing, intrusion, region entrance and exit) with their rules drawn, enabled and saved, arming schedules, sensitivity and the false alarm filtering levels all change what is reported, and a different camera model or firmware can behave differently. Getting it right takes attention to detail and patience: expect to adjust, save, test with someone walking through the view, and adjust again, camera by camera. A setting that looks switched on in the camera's web page may not have been saved, and a camera may report a target only once while it stays in view. If a camera shows nothing in KVision, check the camera first. Cameras need reasonably recent firmware to label targets; some older firmware reports plain motion only.

- **Where detection reports come from, and which ones show.** In the settings window under User Interface Settings:
  - *Each camera directly* (default) opens one connection per camera. *Through the recorder* opens one connection to the
    NVR, which relays every camera's events with the channel number, and each tile takes its own channel. A standalone
    camera, a dual-lens camera and a recorder with one or two cameras always use their own connection. Through the
    recorder needs, for each camera, the smart-event metadata switched on in the camera, its detection rule and zone
    set up, and "Notify Surveillance Center" on the recorder's trigger for that event.
  - Tick the kinds of report that may show a frame (Motion, Line crossing, Intrusion, Region entrance, Region exit,
    Face detection, Other smart events) and the targets (Human, Vehicle, Animal, Other). A frame is drawn when the
    kind and the target are both ticked. An empty kind row draws no frame. Face detection follows only its own tick.
    The detection log keeps every report.
  - The frame label and border scale with the tile's height, down to a floor that stays readable.

- **Detection log and log window:** every labelled report is written to `logs/Detection.log` in the configuration folder, one line each, in the order received, for example `10 Nov 2026 08:52:24, Human detected, Line crossing, Front door, 10.0.0.17, recorder 10.0.0.2 ch 17`. The time is the camera's own time for the event; a line ends with `received HH:mm:ss` when KVision read the report 10 seconds or more late (for example after a stall). `logs/Frames.log` records each frame a tile showed. Right-click a Hikvision tile and choose **Detection events...** to open a small window with the newest 10 entries, a **Load 25 more** button, a Refresh button and an **Only this camera** filter. Double-click an entry, or press its play button, to open playback for that camera starting 10 seconds before the event. A moment with no recording (for example a standalone camera without an SD card) simply shows no video.
- **Per-tile fullscreen badge:** in a 1x1 grid it toggles the window to fullscreen.
- **Mouse-wheel zoom:** zoom in and out of a box-zoomed viewport, in live view and playback. The zoom selection offset and panning for scaled video are fixed.
- **Third Hikvision stream:** in addition to Main and Sub, with the picture aspect ratio preserved instead of stretching the feed.
- **Channel resolution badge:** info badges hide when idle.
- **18x18 grid:** the grid size goes up to 18x18.
- **Add camera window:** it is always on top and shows added markers.
- **Merged cells:** resizing is fixed, and Panovision merged-cell support is documented.
- **Layout paging:** scroll over the live view to move between saved layouts. Hold **Ctrl** to zoom that camera instead. Layouts can be chosen for the top toolbar instead of showing every preset.
- **Overlay text from MQTT:** an optional feature in the settings that puts a value from an MQTT broker (an outside temperature, for instance) into a camera's on-screen text overlay and refreshes it every few minutes, in Celsius or Fahrenheit. It is off by default, writes only the text of the one overlay slot you choose, and works while KVision is running. The camera needs a character overlay setting; if the slot you choose is not set up, KVision creates it (or switches it on), and its old text is replaced. A *Remove from camera* button takes the overlay off the camera again. Plain MQTT (no TLS) is supported.
- **Audio:** per-camera mute and volume controls are restored.

### Watch TV

- **Watch TV on a tile:** right-click a tile and choose **Watch TV**. That tile lists the usual free-TV groups, such as News, Sports, and Movies. **Live**, at the top, fills the layout with every channel and what is on now and next. Picking a channel plays it and returns the tile to the size it was. Pick a channel from a group and it plays on that tile. The other tiles stay on their cameras. **Camera** or **Close TV** puts the tile back. The channel address is read when you pick the channel and is not saved with the layout. The channel can include its commercials. The tile asks for one lighter picture instead of every size the channel offers. The TV has its own volume, starting at half; the cameras keep the volume saved on the layout. The volume bar hides after a few seconds and comes back when the pointer is over the picture. Without a public internet connection the Watch TV entry is not in the menu. A VPN that leaves the United States can keep the guide from loading. Watch TV also offers YouTube. Settings, under Watch TV, lists news channels such as Sky News, and a tick chooses which of them appear on the tile. The tile uses yt-dlp to open the picture. A channel's /videos link opens that channel's videos, twenty-five at a time. Load More fetches the next twenty-five. `./install.sh` downloads that program when KVision does not already have a copy. That address is not saved. On a video, the bar can pause, jump ten seconds, and move to a point on the line. Low, Med, and High ask for a picture near 360p, 480p, and 720p, starting at Med. The tile plays that page with mpv, so the picture and the sound stay together. A live channel can be paused and the picture size changed. Cameras stay on the camera player.

### Playback

- **NVR smart events on the timeline:** previous and next event controls jump the playhead between them.
- **Frame advance and speed:** step one video frame at a time for both Hikvision archive playback and RTSP recordings. The speed buttons are 1×, 2×, 4×, and 6×. 1× plays the sound. 2×, 4×, and 6× are silent.
- **Quick playback controls:** seek, event markers, previous/next event and frame step.
- **Timeline range download:** click the timeline twice to set the start and end, then download that range. The download dialog can be closed after a finished transfer. A spinner timer is shown, and the shared session is kept after an event search.
- **Snapshots:** save the full image or the zoomed view. Files are named `Recorder_Channel_Camera_yyyy-MM-dd_HHmmss.jpg` and stored in per-date folders. The time in the name is the camera/NVR time of the frame shown (the recorder's clock in live view), not the PC clock, so it matches the on-screen camera time even when that text is zoomed out of view.
- **Standalone SD-card playback:** falls back to the Hikvision SDK search when the camera stores recordings on its own SD card, and its timing is fixed.
- **Fullscreen playback:** improved.

### Recorder and camera management

- **Recorder cards:** a **Generate Grid** button and working hover text.
- **Recorder cameras window:** tile width is capped.
- **Thumbnails:** grabbing waits for a keyframe and rejects corrupt or flat frames.

### Platform and settings

- **Clone and run:** `./kvision` configures, builds, and launches the application. The project also builds on Debian 10's GCC 9 and Qt 5.11.

## Features

- Live multi-camera grids for RTSP and Hikvision recorders.
- Camera assignment, removal, swapping, and drag-and-drop cell exchange, including merged cells for Panovision cameras.
- Per-camera audio mute and volume controls.
- PTZ pan, tilt, zoom, and mouse-driven preset recall/save.
- Playback with one-frame advance, snapshots, downloads, and auxiliary windows.
- Local camera names and layout presets stored in the application settings.

## Detailed Application Features

### Live View Grid & Viewport Interactions

* **Camera Assignment**: Right-click an empty viewport and choose **Add camera**. The picker lists recorders; a single-channel recorder assigns immediately, and a multi-channel recorder expands so you can pick one camera. Right-click a filled viewport and choose **Replace camera** to change it. The **"+" (Add)** button in the NVR/DVR camera list still assigns to the focused viewport.
* **Viewport Swapping**: Drag one camera tile onto another to exchange those cameras, including merged cells. Swapping follows the Allow swapping viewports setting.
* **Camera Removal**: Quickly clear/remove a camera stream from any grid viewport using the right-click context menu (**"Remove camera"**) with a safety confirmation dialog.
* **Double-Click to Maximize**: Double-click any camera viewport in the grid to maximize it to full screen. Double-click again to restore the grid layout. While that camera fills the layout, the mouse wheel moves to the next or previous camera. **Cycle** on the top bar repeats the next-camera step after the number of seconds in the box beside it. The shortest wait is 5 seconds, and it starts at 5. A drag, a held PTZ button, or aiming pauses the remaining wait.
* **Individual Viewport Settings**: Customize RTSP transport protocols, volume levels, and display properties for each viewport individually via the context menu (**"Change settings"**).
* **Multi-Monitor & Auxiliary Windows**: Spawn multiple independent auxiliary viewport windows (via the **"New Window"** button or `Ctrl+N` shortcut) to display different camera grid layouts simultaneously across multiple screens or monitors.
* **Real-Time Bidirectional Configuration Sync**: Instantly synchronizes NVR settings, local camera names, and layouts collection definitions bidirectionally in real-time between the main window and all open auxiliary windows using high-performance file watching (`QFileSystemWatcher`). Window positioning and active layout selection indices remain strictly isolated per window via dynamic, automatic unique window ID allocation.

### Advanced Image Controls & Zooming

* **Interactive Viewport Zooming (Region Selection)**: Enter zoom mode by clicking the magnifying glass icon on any viewport. Click and drag a rectangular marquee over the video stream to crop and zoom into that specific region. Click the icon again to reset the zoom.
* **Proportional Zoom Selection**: Hold the `Shift` key while drawing the zoom rectangle to lock the selection to a 16:9 aspect ratio, preventing distorted crops.
* **Pan Zoom**: Click and hold the middle mouse button (scroll wheel) and drag to freely pan the zoomed-in video stream around the viewport.
* **1:1 Pixel Mapping Mode**: View camera streams in their native pixel-to-pixel resolution without any scaling distortion.
* **Mouse Wheel Zoom (Fullscreen)**: Scale the stream dynamically in fullscreen mode by holding the `Ctrl` key and scrolling the mouse wheel.

### Hikvision NVR/DVR Deep Integration

* **Auto-Discovery**: Enter your NVR/DVR IP address and credentials to automatically discover and list all active camera channels.
* **Zero channel:** If your Hikvision NVR supports a zero channel, add it as an RTSP stream with **Add Stream**, using `rtsp://USER:PASSWORD@IPADDRESS:554/Streaming/Channels/001`.
* **Automatic NVR Preset Grid**: Click **"Generate Grid"** in the recorders panel to automatically generate a tailored viewport layout (preset) mapping all discovered cameras to an optimal grid size.
* **Dynamic Quality Selection**: Manually toggle between **Main Stream** (high resolution) and **Sub Stream** (low bandwidth/CPU load) for any viewport via the context menu to save system resources and network bandwidth.
* **Local Camera Renaming (Custom Names)**: Clicking the edit icon (pencil) on a camera tile in the recorder channel list allows setting a custom, local name for that camera. The name update is immediately reflected on the tile, live players, and playback timeline. Custom names are saved locally in the settings JSON and do not alter the physical NVR device. The custom name can be reset to the NVR default at any time.
* **PTZ Control**: A scalable, mouse-driven PTZ pad works in both small and large camera cells. Double-digit presets are entered with an on-screen keypad, with Go and Save actions.

### Synchronized Playback Archive

* **Multi-Camera Synchronization**: Play back archived video recordings from multiple Hikvision recorders/cameras simultaneously in perfect time synchronization.
* **Interactive Timeline**: Drag the timeline horizontally to navigate through time. Scale the timeline smoothly with the mouse wheel (from a full 24-hour view down to a 5-minute view).
* **Recording Segment Caching**: Recording segments on NVR storage are cached dynamically to eliminate flickering during timeline manipulation.
* **Timeline Auto-Follow**: The timeline view automatically scrolls to keep the red playback indicator centered, pausing intelligently when the user drags the timeline manually.
* **Manual Re-Center**: Click the **"Center"** button to instantly snap the timeline back to center around the active playback indicator.
* **15-Min Quick Check**: Click the archive icon next to a camera or recorder in the live view to automatically start playback starting **exactly 15 minutes before the current system time**, allowing you to instantly inspect recent events.

### Snapshot Capture & Path Configuration

* **Live snapshot**: On a live Hikvision tile, the camera icon asks that camera for its own snapshot. A channel on a recorder asks the camera behind that channel. Quick playback saves the picture on screen. If the camera does not answer, the picture on screen is saved instead. A successful save flashes the icon orange (`#ff7a00`) for 1 second.
* **Archive snapshot**: In the archive window, the snapshot is the picture on screen, at the stream's own resolution, whatever size the tile is on the monitor.
* **Snapshot folders match downloads**: Snapshots stay in the pictures folder, but use the same date folder and name as downloaded video: `~/Pictures/CCTV/2026-06-11/Yard_1_Front_Door_2026-06-11_143005.jpg`. Archive snapshots use the playhead time.
* **Custom Paths Configuration**: Configure default storage paths for snapshots and downloaded videos in the Settings panel. This copy defaults to `~/Pictures/CCTV` and `~/Videos/CCTV`.
* **Native Directory Browser**: Click the `...` browser buttons to open a native directory selector. The dialog opens at the folder currently shown in the text input, falling back to the user's home folder (`~/`) if the field is empty or points to a non-existent path.

### Archive Recording Downloader

* **Direct MP4 Downloader**: Download segments of archived footage directly to your local drive.
* **Flexible Timeframe Range**: Select precise start/end points for the export.
* **Visual Progress Bar**: Track the download process in real-time, with download bandwidth correctly accounted for in the System Statistics panel.

### Multi-Threaded System Statistics Panel

* **Slide-Out Overlay**: Hover and slide the left edge of the screen to reveal a diagnostic monitoring overlay.
* **Metrics Tracked**:
  * **CPU & RAM**: Total system CPU load (%) and the memory consumed by `kvision` and its download subprocesses.
  * **GPU & VRAM**: Core graphics card utilization and video memory usage (real-time XML parsing of `nvidia-smi` data, filtering only relevant process allocations).
  * **Network Bandwidth**: Live download speed aggregated from all active video players and download subprocesses.
  * **Streams & Decode Health**: how many FFmpeg streams and Hikvision SDK playback sessions are open right now; the busiest CPU core; the GPU decode-engine load (NVIDIA); and, added up since start, the frames dropped at a decoder queue overflow and demux/decode errors.
  * **History**: one sample a second is kept in a rolling window (5, 15, 30 or 60 minutes, switched with the small button in the panel's title bar) even while the panel is closed, so the charts open with the recent past instead of starting from zero; longer windows are averaged down to the charts' slots.
* **Pin Feature**: Click the pin icon to keep the stats panel locked open, or let it slide away automatically.
* **Stutter-Free Video Rendering**: Calculations are performed on a separate thread (`StatsWorker`) to guarantee zero frames are dropped during 60 FPS video rendering.

### Global Application Settings & UI

* **Auto-Collapsing Top Bar**: The top options toolbar automatically collapses when the mouse leaves its boundary to maximize video workspace. This behavior is toggleable in Settings or directly using the pin icon on the top bar.
* **Top Bar Controls**: Compact layout controls on the top bar: fullscreen button (with green visual state), window minimize button (with cyan/blue icon), grid locking switch, options, and a grid button for advanced options.
* **Close Confirmation**: Intercepts both system window close buttons and exit button actions, requesting confirmation before quitting.
* **Custom Layout Presets**: Create custom layout presets with configurable row and column counts (e.g., 2x2, 3x3, 4x4).
* **Global Shortcuts**: Complete control via keyboard hotkeys:
  * `F11`: Toggle fullscreen.
  * `M`: Mute/unmute active viewport audio.
  * `Alt + Left` / `Alt + Right`: Switch layouts.
  * `Alt + 1` to `Alt + 9`: Instant preset switching.
* **Language**: English only. The other translations and the language picker were removed.
* **Settings Import / Export**: Dedicated **Import / Export** tab in the side panel (below Settings) allowing one-click backup and migration of configuration files (`*.conf` / `*.ini`) for Linux (`~/.config/KVision/KVision.conf`).
* **Cursor Auto-Hide**: In windowed mode, the cursor and viewport buttons hide automatically and return when the mouse moves.

## Upstream

The original cctv-viewer project was created by Evgeny S. Maksimov. This fork is maintained separately, mainly for my own use, and is not a request for changes to the upstream project.
