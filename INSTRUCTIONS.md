# User Manual for KVision

**KVision** is a Linux desktop viewer for Hikvision cameras and NVR/DVR recorders. It shows many live video streams (RTSP/ONVIF) at once, plays back recordings from the recorder, and listens to the cameras' detection reports (people, vehicles, line crossing, intrusion and more) to draw a frame on the tile and keep a log with pictures.

**Support KVision:** if you find it useful, you can support its development by [donating with PayPal](https://paypal.me/optio50).

This manual describes KVision 3.13. The Changelog tab in the options window lists what changed in each release.

---

## Table of Contents
1. [Description of Button Actions](#1-description-of-button-actions)
2. [Installation and Launching](#2-installation-and-launching)
3. [Managing NVR/DVR Recorders](#3-managing-nvrdvr-recorders)
4. [Live View and Viewport Overlays](#4-live-view-and-viewport-overlays)
5. [Screen Layouts, Presets, and Toolbar](#5-screen-layouts-presets-and-toolbar)
6. [System Statistics Panel (System Stats)](#6-system-statistics-panel-system-stats)
7. [Playback Archive Player](#7-playback-archive-player)
8. [Downloading Recordings (Downloader)](#8-downloading-recordings-downloader)
9. [Advanced Settings and Customization in Options Window](#9-advanced-settings-and-customization-in-options-window)
10. [Keyboard Shortcuts and Mouse Controls](#10-keyboard-shortcuts-and-mouse-controls)
11. [Taking Snapshots and Path Configuration](#11-taking-snapshots-and-path-configuration)
12. [The Right-Click Menu and Quick Tools](#12-the-right-click-menu-and-quick-tools)
13. [Detection Events: Frames, Log and Pictures](#13-detection-events-frames-log-and-pictures)
14. [Camera Tools (Backup, Clock, Firmware, Reboot)](#14-camera-tools-backup-clock-firmware-reboot)
15. [Watch TV](#15-watch-tv)

---

## 1. Description of Button Actions

This section describes the meaning of all graphical icons and buttons used in the application.

### Top Tool Bar
* {ICON:quit} **Close Window**: Closes the active window or application. It asks first when **Ask for confirmation before closing** is on.
* {ICON:pin} **Pin Bar**: Locks the top bar in an expanded state or enables auto-collapsing.
* {ICON:fullscreen} **Full Screen**: Toggles the active window into fullscreen mode.
* {ICON:minimize} **Minimize**: Minimizes the application window to the system taskbar.
* {ICON:options} **Options**: Opens or closes the configuration options window (settings and recorders).
* {ICON:playback} **Playback**: Opens the playback screen from the main toolbar. No camera is selected. The window is sized for the timeline controls.
* {ICON:new_window} **New Window**: Opens a new, independent auxiliary window for camera streams.
* {ICON:instructions} **Instructions**: Settings has a Manual row that fills this page. An extra window uses the same page.
* {ICON:stats} **Stats**: Toggles the sliding system statistics panel (CPU, RAM, GPU, Net).
* **Recorder status**: Green when the last recorder check was clean, red when a recorder reported a problem. A later check tries the connection again, and the button goes green when that connection succeeds. Opens the NVR Status window. Shown while recorder monitoring is on and at least one recorder is saved.
* {ICON:lock} **Grid Lock**: On an extra window. Disables grid division adjustments to protect the layout that window is showing.
* {ICON:hamburger} **Grid Tools**: Opens the sliding toolbox for advanced division sizes, ratios, and cell merging.

### Viewport Overlays (Cameras)
* {ICON:snapshot} **Snapshot**: On a live Hikvision tile, asks that camera for its own snapshot. A recorder channel asks the camera behind it. Quick playback saves the picture on screen.
* {ICON:play} **Camera Archive**: Opens this camera's recordings. The timeline shows the half hour ending now, and playback starts half an hour before the current time.
* {ICON:quick_play} **Quick Playback (Miniplayer)**: Initiates an in-viewport archive playback of the last 30 minutes, allowing you to quickly review recent footage directly in the camera tile without leaving Live view.
* {ICON:grid_1x1} **Try 1:1**: Displays the video stream in its original, native resolution without stretching.
* {ICON:zoom_in} **Interactive Zoom**: Toggles click-and-drag magnification for a selected marquee region.
* {ICON:zoom_out} **Reset Zoom**: Resets the digital magnification and restores the full camera field of view.
* {ICON:speaker_unmute} **Mute Audio**: Represents an unmuted audio stream; clicking it mutes the stream.
* {ICON:speaker_mute} **Unmute Audio**: Represents a muted audio stream; clicking it unmutes the stream.

### Playback Window Controls

**Top Bar Controls:**
* {ICON:close} **Close**: Closes the playback archive player window.
* {ICON:pin} **Pin Bar**: Locks the top bar in an expanded state or enables auto-collapsing.
* {ICON:fullscreen} **Full Screen**: Toggles the playback window into fullscreen mode.
* {ICON:sidebar} **Show/Hide Sidebar**: Toggles the visibility of the left sidebar containing cameras and recorders.
* {ICON:timeline_show} / {ICON:timeline_hide} **Show/Hide Timeline**: Shows or hides the bottom panel containing the timeline and playback controls.
* {ICON:video_folder} **Video Folder**: Opens the local system folder containing downloaded video clips.
* {ICON:photo_folder} **Snapshot Folder**: Opens the local system folder containing captured snapshots.
* grid buttons `1x1`, `1x2`, `2x1`, `2x2`: Switches the camera display layout of the playback window to 1, 2 (vertical/horizontal) or 4 concurrent views.

**Bottom Bar & Timeline Controls:**
* {ICON:prev_day} **Previous Day**: Navigates to recordings of the previous calendar day.
* {ICON:calendar_select} **Date Picker**: Opens a calendar dialog to select a specific date for playback.
* **Smart**: Click a recorder in the list on the left to search every camera on it, or click one camera to search only that camera, then Smart. The line at the top of the window says every camera on the recorder, or that camera's name. Tick Human, Vehicle, Face or Other under Target Type, and Line crossing, Intrusion or Region entrance under Event Type. Nothing is ticked until you tick it. An event tick keeps only that event. With no event ticked, every event for the chosen target is listed. Human lists up to the newest 1000 Detection-event pictures, plus up to 300 from the recorder. Vehicle and Other each list up to the newest 400. The text under each picture shows the camera, the target, the event, YOLO26n when that model changed the picture, and the time. Clicking a result starts five seconds before that moment. A camera that only keeps event recordings on its card, and not smart-search pictures, lists those recordings instead. Click one and playback starts at that time. The note also says KVision's Detection events may have the properly tagged event for the video timestamp. Playback sound starts at one tenth of full volume.
* {ICON:next_day} **Next Day**: Navigates to recordings of the next calendar day.
* {ICON:today} **Today**: Shifts playback to the current calendar day, at the same clock time when that time has already happened. When that clock time is still ahead, playback starts just before the current time. The timeline ends at the current time, so the right side is not future time.
* {ICON:refresh_recordings} **Refresh recordings**: Refreshes and re-queries available recording segments from the device.
* {ICON:zoom_1h} / {ICON:zoom_8h} / {ICON:zoom_24h} **Timeline Zoom Presets**: The 1 hour and 8 hour buttons show that many hours ending now and play from the middle. The 24 hour button shows the calendar day and plays from its middle.
* {ICON:timeline_center} **Center Timeline**: Centers the timeline view precisely around the current playback timestamp.
* {ICON:speed_1x} / {ICON:speed_2x} / {ICON:speed_4x} / {ICON:speed_6x} **Playback Speed**: Sets the archive playback speed to 1×, 2×, 4×, or 6×. 1× plays the sound. 2×, 4×, and 6× are silent.
* {ICON:download} **Download**: Opens the download tool to export a defined video segment from the device.
* {ICON:jump_back_60} / {ICON:jump_back_45} / {ICON:jump_back_15} **Jump Backward**: Rewinds the playback timestamp by 60, 45, or 15 seconds.
* {ICON:play} / {ICON:pause} **Play / Pause**: Initiates or pauses the archive video stream playback.
* {ICON:jump_forward_15} / {ICON:jump_forward_45} / {ICON:jump_forward_60} **Jump Forward**: Advances the playback timestamp by 15, 45, or 60 seconds.

**Other Diagnostic & General Icons:**
* {ICON:calendar} **Calendar**: Represents calendar/scheduling configurations.
* {ICON:clock} **Time**: Represents clock or temporal status indicators.
* {ICON:zoom} **Zoom**: Represents scaling or digital zoom configurations.
* {ICON:timeline_toggle} **Timeline Toggle**: Represents toggling or refreshing of chronological views.
* {ICON:trash} **Delete**: Safely removes configured recorders or layouts with confirmation.
* {ICON:warning} **Warning**: Displayed in dialog boxes for irreversible actions or delete warnings.

---

## 2. Installation and Launching

### Manual Compilation (from source code)
If you want to compile the program manually (for example on another Linux distribution):

1. Install the required build and runtime dependencies using your package manager. For Arch Linux / CachyOS:
   ```bash
   sudo pacman -S base-devel cmake qt5-declarative qt5-multimedia qt5-quickcontrols qt5-quickcontrols2 qt5-svg qt5-graphicaleffects qt5-tools ffmpeg git qt5-wayland
   ```
2. Configure the project using CMake:
   ```bash
   cmake -B build -S . -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
   ```
3. Compile the code:
   ```bash
   cmake --build build -j$(nproc)
   ```
4. Install the application in the system:
   ```bash
   sudo cmake --install build
   ```

### Installing on Ubuntu / Debian / Linux Mint

The installer does everything: it installs the required packages, builds KVision and adds it to your applications menu.

```bash
git clone https://github.com/optio50/KVision.git
cd KVision
./install.sh
```

It asks for your password once, to install packages. The first build takes a few minutes. When it prints "Done", open **KVision** from your applications menu.

* **Help:** `./kvision --help` lists the program switches. `--remove-upscayl` removes Upscayl, `--remove-picture` removes natural language picture search, `--remove-other` removes the Other picture detector, and `--remove-yolo-live` removes YOLO26n live boxes. Each one runs the installer for that tool and does not open the window. Two remove commands at once are refused.
* **Update:** `./install.sh --update`. Settings has **Update KVision** on the left. It switches to master, downloads the latest files, and builds. The terminal output opens in its own window while the files are gathered and while it builds. The build percentage stays on one line and climbs. Close KVision and open it again when it finishes. A folder with local changes is left as it is. When a package is missing, a dialog asks for the password. The password is not shown in the output.
* **Remove:** `./install.sh --uninstall` (your settings in `~/.config/KVision` are kept). Settings, Detection, Picture tools puts Upscayl, natural language picture search, the "Other" picture detector, and YOLO26n live boxes each on one row. **Install** or **Update**, **Reinstall**, and **Remove** sit on that row. **Update** for natural language picture search stops when the installed copies are already the ones KVision asks for. **Update** for Upscayl asks which program is current and leaves a model file that is already present. **Update** for the "Other" picture detector asks whether a newer package exists and leaves an installed model in place after its checksum is checked. **Update** for YOLO26n live boxes asks for the pinned packages and leaves model files whose checksums match. **Reinstall** downloads that tool again. Each button changes only that tool. `./install.sh --remove-upscayl`, `--remove-picture`, `--remove-other`, and `--remove-yolo-live` do the same from a terminal. KVision, settings, and saved pictures stay. When a file needs administrator permission, the Picture tools screen asks for the password in a dialog. A terminal command asks at the prompt.
* **Picture tools:** After KVision is installed, the installer says when Upscayl, natural language picture search, or the "Other" picture detector is missing and asks to install them. YOLO26n live boxes are a separate question, asked only when a discrete AMD or NVIDIA card is present and those boxes are not installed yet. When natural language picture search is missing, the installer and the Picture tools row say AI search stays off. Smart search stays available. The detector is offered so pictures are not left labeled "Other". Answering yes installs whichever are missing. That places the x86-64 Upscayl program and the Standard, High fidelity, and Fast models in `~/.local/share/kvision/upscayl`, installs natural language picture search and starts it on this computer only, at `127.0.0.1` port 3003, and installs the detector. A picture the camera called "Other" is then sorted into Human, Vehicle, or Animal when the detector can tell. A person is Human. A bicycle, car, motorcycle, airplane, bus, train, truck, or boat is Vehicle. A bird, cat, dog, horse, sheep, cow, elephant, bear, zebra, or giraffe is Animal. Anything else stays Other. The detection line is written after that. A very small target box is scored on a wider piece of the picture around it, and the whole picture is scored if that piece stays Other. A large enough box is the camera's rectangle plus 8 pixels on each side, with the red stroke taken off. Vehicle or Animal from that rectangle is kept. A Human from the scored piece is kept when the whole picture also contains a person, a vehicle, or an animal. When the whole picture contains none of those, that Human stays Other. When the piece stays Other, the whole picture is scored. A picture it cannot tell stays "Other". A picture the camera already called human, vehicle, or animal is not scored. A no, or a run that cannot ask, leaves them out and says to install them later from Settings, Detection, Picture tools. A failed install still prints the manual steps. Cameras are unaffected. The graphics driver is not installed. Settings, under Picture tools, has **Index saved pictures**. Every 15 minutes, KVision describes up to 200 event pictures it has already saved, newest first, and does not ask a recorder. The first pass is about a minute after the program starts. Find reuses a saved description. While a pass runs, the terminal prints one line every thirty seconds, and that line says which picture it is on. A problem is printed when it happens. On the Smart search window, **AI search** looks through every saved picture that already has a description. The button is disabled when Immich is not installed, and hovering it says so. The text box and Find sit under that button. **Update Index** sits beside Find. It describes saved pictures that are not in the index yet, the same job as Index saved pictures. It does not ask a recorder. It waits while an index or a picture-tool update is already running. Find still shows the pictures already described while that runs, and it waits to add pictures until natural language picture search is free. The installer reads the published English test, lists the models that are not beaten on recall, time, and memory, and marks the recommended one. Enter downloads that model. The name is saved in `~/.config/KVision/picture-model` and a later update keeps it. A missing choice uses ViT-B-16-SigLIP2. Descriptions from another model are left unused. AI search needs those pictures indexed before it can be used. The installer says to open Settings, choose Detection, and under Picture tools press Index saved pictures. The words are compared to the whole picture and to the target in the detection box. A picture with both shows two cards, the whole picture and the rectangle, each in its own place in the list. The rectangle card is a temporary crop. The saved picture file is not changed. Find shows the described pictures for the chosen days immediately, highest ranking first. When those days include today, Find describes up to 200 pictures still waiting, newest first, and then stops. A line under the list gives the count and the earliest and latest time of pictures in those days that are not in the search yet. That line goes away when none of those days are still waiting. Find says Find again when those pictures are described. A pass that was waiting can still say Indexing. Find does not stay on Finding while that pass runs. A search of earlier days uses the descriptions already saved and does not show that line. Start and End limit that search to those days. All leaves every day. One side can stay All. The highest ranking pictures in that search come first.  Smart search itself stays a real-time search of the pictures it just found. Cameras and tags are not used. A picture asked from another camera, and a still whose file name has no event type, shows the camera that took it and plays that camera. The file name is left as it is, so Detection events still lists it. A picture older than 90 days with no detection line says so, and does not open a recording. A picture whose line is already gone says there is a picture and no video. Right-click a picture in Smart search or AI search and choose **Open picture** or **Save picture**. Save picture copies that same file into the snapshot folder. A cropped card stays cropped in the list, and the window shows the original picture. The mouse wheel zooms, and a double-click zooms in on that spot and again shows the whole picture. Double-click on the card still plays the recording. **Install extras** puts each missing tool on its own row, with **Install** on that row. Installing one does not install the others. If Python's virtual environment is missing, the install names the python3-venv package. From Settings it cannot ask for your password, so it tells you to run `sudo apt install python3-venv` and press Install again. A half-made folder is removed. An installed tool has **Update** and **Remove** on its row. **Update** changes only that tool, and only when it is already installed. An update does not install a missing tool, and it does not install a graphics build. **Remove** removes only that tool. KVision, settings, and saved pictures stay. The words from Install, Update, or Remove stay under the buttons until **Close**. That box stays at least twenty lines tall until Close, and it grows with the output, up to the settings page. A longer result scrolls in that box. When a file needs administrator permission, a dialog asks for the password. From a terminal, `./install.sh --remove-upscayl`, `--remove-picture`, `--remove-other`, or `--remove-yolo-live` asks for the password at the prompt.
* **Upscayl by hand:** Download the Linux command-line build from https://github.com/upscayl/upscayl-ncnn/releases, unpack `upscayl-bin`, and copy it to `~/.local/share/kvision/upscayl/` (`chmod +x` that file). Download `upscayl-standard-4x.param` and `upscayl-standard-4x.bin` from https://github.com/upscayl/upscayl/tree/main/resources/models into `~/.local/share/kvision/upscayl/models`. High fidelity (`high-fidelity-4x`) and Fast (`upscayl-lite-4x`) are optional and go in that same folder.
* **Natural language picture search by hand:** Install Python 3 and the `python3-venv` package. On Debian that package is separate from Python, and it also installs the matching `python3.X-venv` package. If a previous attempt left a half-made folder, delete it with `rm -rf ~/.local/share/kvision/immich-ml`. Then run `python3 -m venv ~/.local/share/kvision/immich-ml/venv`, and in that environment install `immich-model` from `https://github.com/immich-app/ml-models.git` at `0de5234e6cc35ebc24edf6251e151df784559cb9` and `immich-ml[cpu]` from `https://github.com/immich-app/immich.git` at `a88c60d46e8140536407656fd89468d0e66c9266` in the `machine-learning` directory. Start it with `MACHINE_LEARNING_MODEL_TTL=0` and `python -m uvicorn immich_ml.main:app --host 127.0.0.1 --port 3003`. Use the `cpu` extra. Do not install a graphics build of that library.
* **YOLO26n live boxes:** After KVision is installed, a discrete AMD or NVIDIA card is asked whether to install live boxes. No card skips the question. Answering yes installs them. Answering no, or a run that cannot ask, leaves them out. The right-click YOLO26n Boxes row, and the Score row under it, stay off until they are installed. Settings, Detection, Picture tools has a row for them, with **Install** or **Update**, **Reinstall**, and **Remove**. `./install.sh --yolo-live` installs them without rebuilding. `./install.sh --remove-yolo-live` removes only that tool. The card holds the model only while the boxes are on. Closing KVision lets it go. Turning every camera off lets it go after a few seconds. Do not install a CUDA build or ROCm. The Other detector stays on the CPU.
* **YOLO26n live boxes by hand:** The right-click tick needs a Python virtual environment at `~/.local/share/kvision/yolo-live/venv` with `ncnn==1.0.20261020`, `pillow==13.0.0`, and `numpy==2.5.5`, and the files `models/yolo26n.ncnn.param` and `models/yolo26n.ncnn.bin` in that same `yolo-live` folder. Those files ship in `tools/yolo-live-model`. An AMD or NVIDIA graphics card runs them through Vulkan. A discrete AMD card is used when one is present. Do not install `onnxruntime-gpu`, a CUDA build, or ROCm. If the files are missing, the right-click row stays off. If no AMD or NVIDIA card is found, turning the boxes on says so.
* **"Other" picture detector by hand:** Install Python 3 and the `python3-venv` package. If a previous attempt left a half-made folder, delete it with `rm -rf ~/.local/share/kvision/other-score`. Then run `python3 -m venv ~/.local/share/kvision/other-score/venv` and in that environment install `onnxruntime` and `pillow`. Do not install `sparrow-engine-gpu`, `onnxruntime-gpu`, or `onnxruntime-rocm`. Download `yolo26n.onnx` from https://github.com/ultralytics/assets/releases/download/v8.4.0/yolo26n.onnx into `~/.local/share/kvision/other-score/models/yolo26n/yolo26n.onnx`. A person is Human. A bicycle, car, motorcycle, airplane, bus, train, truck, or boat is Vehicle. A bird, cat, dog, horse, sheep, cow, elephant, bear, zebra, or giraffe is Animal. Anything else stays Other. It keeps pictures from being labeled "Other".
* Keep the KVision folder where it is, because the menu entry points to it.
* Do not run KVision or the installer as root.

### Launching

From the repository directory:

```bash
./kvision
```

A system-wide install is optional:

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j"$(nproc)"
sudo cmake --install build
kvision
```

### 🔧 Troubleshooting: Video Streams & Ubuntu Setup

#### Cameras are discovered, but Live View shows a black screen or exclamation mark
If KVision connects to your NVR, retrieves the camera names, but the video feeds fail to play:

1. **Missing QtMultimedia runtime plugins (Ubuntu/Debian):**
   Make sure runtime multimedia plugins are installed (these are separate from development headers):
   ```bash
   sudo apt update
   sudo apt install -y libqt5multimedia5-plugins qml-module-qtmultimedia
   ```
   Without `libqt5multimedia5-plugins`, Qt Quick's `VideoOutput` engine cannot render decoded video frames onto the screen.

2. **RTSP Transport Protocol (UDP vs TCP):**
   By default, RTSP stream negotiation may attempt UDP. Most network firewalls, routers with port forwarding (NAT), and many Hikvision units drop UDP packets.
   * In KVision, open **NVR Settings** (gear icon) and edit your recorder.
   * Set **RTSP Transport** to **`TCP`** (instead of Auto or UDP).

3. **Run from the repository or install it:**
   `./kvision` from the repository directory is the normal way to run this copy. A system install with `sudo cmake --install build` is optional.

4. **Verify RTSP stream outside KVision:**
   You can verify whether your camera's RTSP feed is reachable on your system by running:
   ```bash
   ffplay -rtsp_transport tcp "rtsp://USER:PASSWORD@IP:PORT/Streaming/Channels/101"
   ```
   If `ffplay` streams video properly with `-rtsp_transport tcp`, but KVision displays a black screen, verify that `libqt5multimedia5-plugins` is installed.

5. **Isolate Network/Router vs Local Issues using the Mock NVR Server:**
   You can run a local simulated Hikvision NVR to test streaming and custom ports in a completely isolated environment (no external network, router, or physical NVR needed):
   ```bash
   python3 tools/mock_hikvision_server.py --http-port 17080 --rtsp-port 17554
   ```
   Then in KVision, add a new NVR with:
   * **IP:** `127.0.0.1`
   * **HTTP Port:** `17080`
   * **RTSP Port:** `17554`
   * **Username:** `admin`
   * **Password:** `12345`
   * **RTSP Transport:** `TCP`
   
   Click **"Discover Cameras"** and add. If video plays with the mock server, KVision and custom port handling are functioning properly on your system, and any streaming failure with your real NVR is due to network/NAT/firewall routing or physical device configuration.

### Troubleshooting System Scaling (KDE Plasma)

KVision automatically detects and correctly applies fractional desktop scaling (e.g., 125%, 145%, 150%) configured in KDE Plasma settings by enforcing native High DPI pass-through policies in Qt. The user interface should scale correctly out-of-the-box without any manual intervention.

#### Native Wayland Support

To ensure the best scaling experience and performance under Wayland, make sure you have the optional `qt5-wayland` package installed on your system. This allows KVision to run natively on Wayland instead of falling back to XWayland.

For Arch Linux / Manjaro / CachyOS:
```bash
sudo pacman -S qt5-wayland
```

For Debian / Ubuntu / Linux Mint:
```bash
sudo apt install qtwayland5
```

#### Manual Scaling Override (Legacy/Fallback)

If you are running an unusual configuration, or simply wish to manually force a different scaling factor than the rest of the system, you can still override the application scaling using environment variables.

For example, to force **150%** scaling, launch the application from the terminal with:
```bash
env QT_FONT_DPI=96 QT_SCALE_FACTOR=1.5 kvision
```

*(You can permanently apply this by editing the application launcher `kvision.desktop` in the KDE menu editor and adding these variables to the "Environment variables" field).*

---

## 3. Managing NVR/DVR Recorders

To configure the connection to a Hikvision recorder:
1. Open the options window and go to the **Recorders** tab (server icon).
2. **Optional: find the device.** Click **Scan network**. KVision asks every network this computer is connected to for Hikvision devices (about 4 seconds) and lists what answers, with the model, address, serial number and which of your networks heard it. Click a row to fill in the name, IP address and ports, then type the user name and password. A row can carry notes: *Already added*, *Not activated: set a password on the device first*, and *Different subnet from this computer* (the device cannot be reached until its address is changed or a route exists). On a small network the same inquiry is also sent to each address, so a recorder that ignores the multicast still shows up. If nothing is found, the device may be on another subnet or VLAN, or it may have discovery turned off; enter its address by hand. A camera that sits behind a recorder you have already added is not listed, because that recorder already gives you the camera. The scan only listens for answers and sends no password.
3. Enter the device access details:
   * **IP Address**: The network address of the recorder.
   * **Port**: The SDK network port (default is `8000`).
   * **Username**: User name (e.g., `admin`).
   * **Password**: Password to access the recorder.
   * **Recorder Password.** To the right of **Scan network** and **Add Stream** there is a **Recorder Password** box, and beside its label a **Use Recorder Password** tick (on by default). With the tick on and a password typed, each recorder you add logs in with that password, and the Password field on the form says *Using recorder password*. The box is cleared when KVision closes and is not written to the settings. Each added recorder still keeps its own password, and that saved password is what KVision uses the next time it opens. Leave the box empty, or untick it, to type a password on the form for that one device.
4. Click **Connect & Discover** (or **Save & Update**). The pencil on a recorder or a LAN camera fills this form and scrolls the page up to it. The pencil on a saved stream opens that stream's window and does not scroll. KVision then checks that it can log in with the SDK, read the web page, and reach RTSP. When all three answer, the line under the button says so. When one does not, a warning names it. HTTP, SDK Service, and RTSP are under Configuration, Network, Advanced Settings, Network Service. Hikvision-CGI is under Integration Protocol, as Enable Hikvision-CGI. Leave Enhanced SDK Service off. That is the encrypted SDK, and KVision does not use it. A refused password is reported as a password and is not sent again until KVision is closed and opened. The recorder is still saved when its camera list was read.
   **Add Stream.** Next to Scan network, **Add Stream** saves a camera that is only an `rtsp://`, `http://` or `https://` address. Type a name, paste the address, and an optional description, then Save. HTTP Live Streaming (HLS) `.m3u8` playlists are accepted and play through the existing FFmpeg player. The stream is stored with the recorders as a one-channel camera, so it stays after a restart and after Import / Export, and it shows in **Add camera** and **Replace camera**. A password in the address that contains `@`, `#` or `%` is kept. Edit and delete are the pencil and the trash can on its card. KVision does not log in to it and does not contact it at startup, so an address that is down does not stop the program from opening. PTZ, detection, playback and smart search stay on Hikvision cameras.
5. Upon successful connection, the application will automatically detect all active cameras (channels) connected to the NVR/DVR and add them to the list.
5. **Generate Grid**: On each recorder card, click the four-squares icon (tooltip *Generate Grid*). It creates a new, separate layout containing every camera of that recorder in the smallest square-ish grid that fits them (for example 17 cameras give a 5x4 grid), names it after the recorder, and switches to it. It can be used any number of times, and each click makes another layout, so delete extras in the **Presets** tab. A layout is also created automatically the first time you add a recorder.
6. **Displaying Camera Lists (NvrCamerasWindow)**: Clicking the computer monitor icon button on any recorder's card opens a dedicated window showing all detected camera channels as interactive tiles.
7. **Generating Thumbnails (Generate thumbnails)**: In the NVR cameras list window, a *„Generate thumbnails”* button is available. Clicking it commands the application to pull single frames from each channel's Sub Stream in the background, setting them as the tile background thumbnails. This provides a quick visual preview of each camera without launching full live feeds.
8. **Adding a Camera**: Right-click an empty viewport and choose **Add camera**. A picker lists the configured recorders. A standalone camera is a recorder with one channel, so clicking that row assigns it immediately. A saved stream is one of those rows, and choosing it puts that address on the tile. A multi-channel recorder has an arrow; expand it and click one channel to place that camera in the cell you right-clicked. Right-clicking a viewport that already has a camera offers **Replace camera**, which uses the same picker. The green **"+" (Assign to active viewport)** button in the NVR camera list still works as a secondary path: left-click a viewport to focus it, then click **+** on a camera tile. Dragging tiles from the camera list onto the grid is not supported.
9. **SDK Session Status (Dot indicator)**: Beside each recorder's IP on the list, there is a colored status dot:
   * **Green (LOGGED IN)**: Represents an active Hikvision SDK session, which is required for PTZ control, timeline archive requests, and downloading.
   * **Red (NOT LOGGED IN)**: No active SDK session is currently established (e.g. before the first SDK request or after manual/automatic logout). Note that camera RTSP live feeds will continue to play independently of the SDK session status.
10. **Local Camera Renaming**: On any camera tile in the NVR cameras list, click the **Edit** (pencil) icon. This opens a dialog allowing you to set a custom name for the camera. This name is saved locally and instantly updates across the live players, timeline, and tile views without modifying the physical NVR device. You can reset it to the default name at any time.
11. **Removing a Recorder from List**: Beside each configured recorder on the list, there is a red trash can button. A dialog titled *“Confirm NVR Deletion”* asks if you are sure you want to delete the recorder. Accepting it logs out from that NVR in the background and deletes its entry from the application configuration. Saved layouts stay, including tiles that used this recorder.

---

### 3D badge (PTZ cameras)

A PTZ camera with a close-up lens and a fixed wide lens can be pointed by drawing on the wide view:
1. On a PTZ tile, find the small **3D** badge with the other badges at the bottom right. It appears on the wide lens and on the close-up lens of a two-lens PTZ, and on a single-lens PTZ, after the pointer has been over the tile for a moment. Fixed cameras do not have it.
2. Press **3D**, either the badge at the bottom right or the **3D** button on the PTZ pad (the empty slot between Zoom out and Zoom in). It stays lit, like the zoom button, and a note at the top of the tile says it is on. Both buttons work the same and light together.
3. Drag a box on the picture. On the wide lens the close-up lens turns to that spot; on the close-up lens (or a single-lens PTZ) the lens re-centers on the box. Either way the camera zooms in: the smaller the box, the closer the zoom. Draw as many boxes as you like.
4. Press **3D** again to turn it off.

It also turns off if the tile is zoomed in or put at 1:1. The tile shows what happened at the top. The badge is dimmed while the tile is zoomed in or at 1:1; reset the zoom first. It does not need the PTZ pad. Nothing is saved on the camera.

---

### Camera status

**Settings > Camera Tools > Camera settings (read only)...** (or right-click a camera > Quick tools > Camera settings) has a **Status** section for each camera: how long it has been up, how busy its processor and memory are, how often it has restarted, how long it has run in total, how much its moving parts have worked (a PTZ's zoom, focus, iris, pan and tilt, and the day/night filter), and whether its fan or heater is on. Values are green when fine, grey for a note, orange for a warning and red for a problem. The **All cameras** table has **Up**, **CPU** and **Memory** columns with the same colors, so you can compare cameras at a glance. **Right-click a camera > Quick tools > Camera settings** opens the same window already on that camera and reads it at once, so the Status section is one of its sections.

A restart in the last hour is a warning and a restart in the last day a note. A processor at 95% or more is a warning, and so is memory at 97% or more or under 12 MB free (most cameras sit at 80 to 95%, so a lower limit would flag nearly all of them). Most fixed cameras do not keep a restart count or running time and the row says so. The running time is in minutes. The processor figure changes from second to second, so one reading is not a trend. The camera's status is read first, before the other settings, so it shows the camera at rest. It only reads; nothing on a camera is changed.

---

## 4. Live View and Viewport Overlays

The main window of the program displays the live feed:
* **Camera Grid**: Displays RTSP streams or feeds directly from the Hikvision SDK.
* **Stream Quality Selection**: By right-clicking a camera viewport, you can select the **Main Stream** for highest resolution, or the **Sub Stream** to reduce network and graphics card load.
* **Hardware decode**: Settings, General, System Media Configuration. Auto uses the graphics chip's decoder when it answers. Off is the software decoder. A camera that cannot use the chip stays on software. The choice stays on this computer and is not part of a layout. Auto asks through VA-API. Intel and AMD answer with their normal driver. An NVIDIA card answers after two pieces from the distribution's own repositories are installed: the proprietary NVIDIA driver, and the package `nvidia-vaapi-driver`. On Debian, Ubuntu, and related systems the package command is `sudo apt install nvidia-vaapi-driver`. Log out and back in afterwards. Do not use the driver file from NVIDIA's website. The normal NVIDIA driver does not include that package, and the open-source NVIDIA driver does not answer, so without them the pictures stay on the processor. A computer that also has Intel or AMD graphics does not need the NVIDIA package when that other chip already answers. The installer says this when it sees an NVIDIA card and the package is missing. It does not install either piece.
* **Double-Click Fullscreen Toggle**: Double-clicking with the left mouse button on any camera viewport instantly maximizes it to fill the entire active window area (single-viewport fullscreen). Double-clicking again restores the original multi-camera grid layout.
* **Auto-hiding Top Bar**: The top options toolbar (topToolBar) can automatically collapse to the top edge of the screen when the mouse cursor leaves its area (this option is configurable in Settings -> *„Automatically collapse top bar”* or directly using the pin icon on the top bar).
* **Multi-Monitor & Auxiliary Windows**: You can open independent additional (auxiliary) windows to run different grid layouts simultaneously on multiple screens or monitors. To open a new window, use the `Ctrl+N` keyboard shortcut, or click the **"New Window"** button on the hover-slide top toolbar. Each window can be configured with its own grid size and selected preset layout. Settings > User Interface Settings > **Auxiliary window size** chooses the scale of the next auxiliary window: same as the main window, Normal (1) for a 1080p or 720p screen, Medium (1.5) for 1440p, or Large (2) for a 4K screen. Normal is the default.

### Viewport Overlay Buttons
In the bottom-right corner of each camera tile/viewport, a control panel with five functional icons is displayed when hovering the mouse cursor over it (depending on UI preferences). A camera that supports them also shows a **microphone** button (hold it to talk through the camera's speaker; right-click it for the speaker volume, which is saved on the camera). A camera that can pan and tilt also shows a **PTZ** button that opens the pan/tilt/zoom pad with presets. A menu button to the left of the preset box lists up to 30 presets stored on the camera. A preset with a name shows that name. A preset without a name shows its number. Choosing one goes to it. The list stays open while the pointer moves. It closes when a preset is chosen, Escape is pressed, or the pointer clicks outside it. Below Go and Save, < and > go to the previous and next preset stored on that camera. Save asks for a name, which starts as the number you typed. Press Enter to store the view. Escape puts the name away and does not store it. That button appears after the pointer has been over the tile, once the camera has said it can move. The panoramic lens of a two-lens camera does not show it. That lens keeps the **3D** button. A fixed camera shows neither.
1. **Camera Icon (Snapshot)**: On a live Hikvision tile, asks that camera for its own snapshot. A channel on a recorder asks the camera behind that channel. Quick playback saves the picture on screen, and so does a camera that does not answer. A successful save flashes the camera icon orange (`#ff7a00`) for 1 second.
2. **Play Icon (Archive)**: Opens this camera's recordings. The timeline shows the half hour ending at the current time, and playback starts half an hour before the current time.
3. **Circular Arrow Icon (Quick Playback / Miniplayer)**: Activates a quick in-viewport playback of camera archive recordings from the last 30 minutes directly inside the camera tile without leaving the live grid or launching the full archive window.
   * **Control Panel**: When active, a sliding control panel appears at the bottom of the viewport containing:
     * **Play/Pause**: Pauses or resumes the playback stream.
     * **Time & Offset Display**: Displays the current playback timestamp and its relative age compared to real time (e.g., `-12:34` represents 12 minutes and 34 seconds ago).
     * **Interactive Timeline Slider**: Allows clicking or dragging to seek anywhere within the 30-minute buffer. Available recording segments are highlighted with a teal background, and a red playhead marks the current position.
     * **Speed Multiplier**: Cycles through playback speeds (`1x`, `2x`, and `4x`) to scan footage rapidly.
     * **Close (✕)**: Closes the miniplayer and instantly returns the viewport to the live feed.
   * **Pannable Zoom support**: Just like in Live view, you can use the magnifying glass tool to zoom in on a region of the miniplayer, or hold the middle mouse button and drag to pan around.
4. **1:1 Icon (Native Scale)**: Toggles pixel-to-pixel video display mode. When enabled, the video is not stretched or distorted to fill the tile boundaries, but is instead centered and shown in its original native resolution. When this mode is active, the button background and "1:1" text are highlighted in bright neon light-turquoise.
5. **Magnifying Glass Icon (Interactive Zoom)**: Allows you to magnify any specific region of the video feed:
   * **Activation**: Clicking the icon toggles it into an active state (turquoise highlight). The cursor changes shape, and a tooltip instructs: *“Click and drag on camera feed to zoom”*.
   * **Wheel**: With the magnifying glass selected, the mouse wheel zooms in and out around the pointer. Left-drag still draws a box, and Shift-drag still draws the matched box.
   * **Operation**: Left-click and drag a rectangular marquee region over the live feed. The viewport will automatically crop and scale the selected area to fill the entire tile.
     * **Proportional Zoom**: Hold down the **Shift** key while drawing the zoom rectangle to force the selection to lock into a 16:9 aspect ratio, strictly constrained to the viewport boundaries.
     * **Panning the Zoomed Image (Pan Zoom)**: Once zoomed in, you can hold down the **middle mouse button (scroll wheel)** and drag the cursor to freely pan the magnified view around the video field of view. This works in Live view, the Playback Archive, and the Mini-player.
   * **Reset**: When zoomed, the magnifying glass icon changes its icon (red border with a minus sign). Clicking it immediately resets the zoom, returning to the full camera feed.

---

## 5. Screen Layouts, Presets, and Toolbar

Layouts allow you to organize the arrangement of cameras on the screen. From the **Presets** tab (star icon) you can:
* **Create New Presets**: Add your own layout with any configuration of columns and rows (e.g., 2x2, 3x3, 4x4).
* **Assign Cameras**: Right-click an empty viewport and choose **Add camera**, then pick a recorder or expand it and pick a channel. On a filled viewport, **Replace camera** does the same. You can also focus a viewport and use the green **"+" (Add)** button in the NVR cameras window. Drag a tile onto another tile to swap those cameras when swapping is allowed.

### Cycling a group
Type the same name in the **Group** box on at least two layouts. **Cycle view** on one of them turns the cycle on for the whole group. Each layout has its own seconds box. The shortest wait is 5 seconds, and a new layout starts at 15. Changing one layout's seconds leaves the others as they are. A layout that joins a group takes that group's Cycle switch and starts with that group's wait. Its seconds can be changed afterwards. The countdown uses real seconds. A drag, a held PTZ button, or aiming the camera pauses the remaining wait. The group's button on the toolbar opens a menu. **Cycle** turns that group's cycle on or off. **Pause** holds the layout on screen, and **Resume** continues the wait.

### Cycling one camera
While one camera fills the layout, the top bar shows **Cycle** and a seconds box. It starts at 5 seconds. The shortest wait is 5. Turning **Cycle** on waits that long, then shows the next camera in that layout. That is the same step as the mouse wheel. Empty cells are skipped, and the camera stays full. Scrolling still moves one camera at a time. A drag, a held PTZ button, or aiming the camera pauses the remaining wait. Typing in the seconds box pauses it too. Watch TV on that tile holds the wait. A recording open on that tile holds it, so the recording stays up. Leaving the single camera hides **Cycle** and stops the wait. Opening one camera again continues if **Cycle** was left on. The group's Cycle, which changes whole layouts, is separate.

### Top Bar Buttons (Top Tool Bar)
The top sliding toolbar provides a comprehensive set of navigation and application control buttons:
1. **Close Window (Red ✕ Button)**: Closes the active window. When **Ask for confirmation before closing** is on (Settings, General), it asks before it exits. With that option off, it closes immediately. An extra window follows the same option.
2. **Pin Button**: Controls the auto-hiding behavior of the top toolbar. When the pin is pointing vertically (pinned state), the bar is locked in place and remains permanently visible. When the pin is rotated by -45 degrees (unpinned state), the bar automatically slides upward out of view when the mouse leaves its area.
3. **Full Screen (Green Arrows Icon)**: Instantly switches the active window into fullscreen mode and back. In fullscreen mode, the arrows point inward (collapse), and in windowed mode, they point outward (expand).
4. **Minimize (Cyan Minimization Icon)**: Minimizes the application window to the taskbar. Restoring it returns the window to its exact previous state (e.g. maximized or fullscreen).
5. **⚙️ OPTIONS**: Toggles the configuration options window. If the window is already open, clicking this button closes it.
6. **Playback**: A play button on the main toolbar. It opens the playback screen, sized for the timeline controls, with no camera selected. An extra window does not have this button.
7. **📺 NEW WINDOW**: Opens a new, independent, and fully configurable `Auxiliary Window`, perfect for expanding your camera layouts across multiple monitor setups.
8. **📊 STATS Switch**: Toggle switch to slide out the System Statistics monitoring panel from the left screen edge.
9. **Recorder status**: A round button, green when the last check was clean (tooltip *NVR status: OK*) and red when a recorder reported a problem (tooltip *NVR errors detected!*). It is shown while recorder monitoring is on and at least one recorder is saved. Clicking it opens **NVR Status**. Each row shows the recorder, OK or ERROR, the time of the last check, and the problem. **Check now** runs the check again. A later check tries the connection again, the same as Check now. If it connects, the button goes green. The first check runs a few seconds after KVision opens. A clean result is checked again in five minutes. A result with an error is checked again in 15 seconds, then 15 seconds, then 30 seconds, one minute, two minutes, and five minutes from then on. A clean result returns to five minutes. Live pictures use a separate connection, so a camera can stay on screen while this check fails. When a status read fails, KVision drops that login and tries once more. A camera with one or two channels that still fails stays off the red button. A recorder with more channels still turns it red. **Offline** on a row stops video, detection, logging and this check for that recorder's cameras until you untick it. What is checked is chosen under **Settings > NVR**.
10. **Recent detections**: A clock button. It opens the newest detections. A camera whose detection frame is turned off is left out of this list, and the window says so. A line under that says to double-click the row to play the video. Those detections still appear in Detection events. The list starts at 20. **Show** opens a short list: 10, 20, 25, 50, 100 or 200. KVision remembers the choice and reads the log once. Each row has the time, the target, the type, YOLO26n when that model changed the picture, the camera, and a picture when one was kept. The picture is larger than the first version of this list, and those words fit on the row. The list scrolls. A bar stays on the right when there is more to see. Page Up and Page Down move one page of that list. Home and End move to the top and the bottom. The row you click stays highlighted until you click another. Click a picture to open it. The camera button on that picture saves the part of the picture on screen, at that picture's own size, in the snapshot folder. Stretching the window does not change the size. Zoom keeps the part that is on screen. An enhanced picture is kept at the enhanced size. A picture already enhanced was fitted to the window, so enhance it again. The camera's picture is left as it is. Older and newer buttons on that picture step through the events that have a picture, and the Left and Right keys do the same. The highlighted row follows the picture. On any of those pictures, including a scene picture or a later snapshot that has no target box, **Standard**, **High fidelity**, and **Fast** enlarge the whole picture four times. When the picture is zoomed, the same buttons cut out the part in the window, enhance that crop, and keep the size on screen. A note on the picture says to zoom to the item of interest first, which makes the enhancement faster. Standard is for everyday photos, High fidelity keeps more detail, and Fast is quicker and a little softer. It can take a minute, and the picture may pause while the graphics chip is busy. The camera's file is unchanged. After an enhancement finishes, **Original** and **Enhanced** appear. Each shows that picture and does not run Upscayl again. Original returns to the zoom and position from when the enhancement was started. The same names are on the right-click menu. Closing Recent detections deletes those copies. Upscayl is the `upscayl-bin` program on the program path, beside KVision, or in `.local/share/kvision/upscayl`, with the Standard, High fidelity, and Fast model files beside it. If that program or that model is missing, the picture says so. The installer says detection picture enhancement will not be available, and section 2 says how to add them. The mouse wheel zooms the picture in and out. Drag it while it is zoomed. Double-click goes back to the whole picture. Double-click a row to play the recording 10 seconds before that moment. **Play this event on another camera** is on the right of each row, above the play mark. It opens a list of the other cameras. A camera on a recorder is listed as that recorder's name, its channel, then the camera name. A camera on its own is listed by its name. Choosing one plays that camera from 10 seconds before the same moment. Double-click still plays this event's camera. The play mark under that label is that camera. When this is the only camera, that list is not shown. **Refresh** reads the log again.
11. **Grid Tools**: Button opening the sliding `Layout & Grid Tools` toolbox for advanced grid tuning, geometry adjustments, and debugging options (detailed below). The mark is a grid, two lines across and two lines down. The tip says Grid Tools. Grid size is typed there as columns x rows, such as 6x6 or 2x3. An extra window still has 1x1 through 4x4 for the layout it is showing.
12. **Preset/View Buttons**: Buttons on the right side of the toolbar for the layouts whose Toolbar tick is on. They follow the order of the Presets list. Clicking a button switches to that layout. The active view highlights in bright light-turquoise.

**Manual** is a row in Settings, under the gear, with the book. It fills this page. An extra window uses the same page.

### Advanced Grid Customization & Ratios (Layout & Grid Tools)
Opening Grid Tools brings up the layout toolbox. One line under the title names the cell grid the layout on screen is derived from, such as 18×18 or 6×6. Joined tiles do not change that number. The window stops at Merge Highlighted Cells. To use the controls:
1. **Unlock tools pane**: Toggle the "Unlock tools pane" switch under the layout name. This is an explicit safety measure to prevent accidental changes to complex layouts. **New layout** adds an empty 1x1 and selects it. The name box edits that layout, and Settings edits the same name.
2. **Window division**: One box. Type columns x rows, such as `6x6`, `2x3`, or `18x18`, and press Enter. Each side is 1 to 99. Enter applies that size to the layout that is open. A smaller size drops cells past it. A wrong entry leaves the layout as it is. The box waits while the pane is locked, while a tile is full screen, or while grid size is locked.
3. **Hero layouts**: Each button shows a small picture of that shape, then its name. Cyan is a 16:9 cell. Orange is a span twice as wide as it is tall (32:9). The labels are P+2, 1+5, 3P+3, 1+P+3, 1+7, 1+12, 2+8, 3+4, P+8, 2P, 2+4P, 1+2P+8 and 1+16. A 4:3 picture is force-fit into a 16:9 cell. The shape is written on the layout that is open. The name stays. Cells past the new size are dropped. The buttons wait while the pane is locked, while a tile is full screen, or while grid size is locked.
4. **Geometry Ratios**: Allows forcing the grid display to specific aspect ratios:
   * **16:9 Aspect Ratio**: Locks and scales the grid container to widescreen 16:9 format (standard for modern IP cameras).
   * **4:3 Aspect Ratio**: Adapts the grid container to the traditional 4:3 ratio (common in legacy analog/IP cameras).
5. **Grid Operations (Merge Highlighted Cells)**: Access the asymmetric cell merging feature (detailed in Section 9, item 2).

---

## 6. System Statistics Panel (System Stats)

Sliding out from the left edge of the Live View screen, this panel monitors the computer's health and the load generated by the application:
* **Monitored Parameters**:
  * **CPU / RAM**: Usage of the main processor (in % of all cores) and the RAM used directly by the `kvision` process and its related downloader subprocesses.
  * **GPU / VRAM**: Graphics card core utilization (in %) and the amount of VRAM graphic memory occupied by rendering and hardware decoding (supports full listing of GPU processes using the XML parser from `nvidia-smi`).
  * **NETWORK (Net)**: Actual download transfer speed of the application from all active live players, archive players, and recording download processes.
  * **STREAMS / DECODE**: The number of live FFmpeg streams and Hikvision SDK playback sessions open right now; the busiest CPU core of the machine; the GPU decode-engine load (NVIDIA); and, added up since KVision started, the frames thrown away because a decoder's queue was full, and the demux or decode hiccups.
  * **HISTORY**: One sample a second is kept in a rolling window — 5, 15, 30 or 60 minutes, switched with the small button in the panel's title bar — even while the panel is closed. The charts open with the whole window already drawn (averaged over their slots when the window is longer) instead of starting from zero.
* **Multithreading (Stutter-Free)**: Process and GPU data collection runs on a separate system thread (`StatsWorker`). This prevents any micro-stuttering in video rendering (no frame drops).
* **Pin Feature**: Clicking the **"Pin"** button (pin icon) locks the panel in its expanded state.
* **Aesthetics**: The charts feature bright, neon-green borders, a gradient fill under the chart curve, and a balanced 35% background transparency to ensure text readability.

---

## 7. Playback Archive Player

Available by clicking the clock/play icon next to a specific camera or recorder. It allows for simultaneous viewing of archived recordings from multiple Hikvision cameras in full time synchronization.

### Timeline & Controls:
* **Opening from a camera**: Right-click **Playback** shows the 24 hours ending now, from the same clock time yesterday to the current time, and playback starts one hour before the current time. A panoramic recording opens maximized, with the title bar and the border. A normal camera still sizes the window to its picture. The play icon on the tile shows the half hour ending now, and playback starts half an hour before the current time. Another way of opening the archive uses the timeline length and the start offset saved in Settings. A camera that is not on a recorder, and that has no SD card and no remote storage, says "No SD card or remote storage." and does not look for recordings.
* **Navigation**: The timeline can be scrolled left and right by dragging it with the left mouse button.
* **Zoom (Scaling)**: You can smoothly change the timeline scale with the mouse scroll wheel (or Zoom buttons) – from viewing the entire day down to a precise 10-minute precision view.
* **Quick Zoom Shortcuts**: The bottom control bar features dedicated circular icon buttons to instantly scale the timeline view:
  * **„1h” icon**: Shows the last hour, ending now, and plays from the middle of that hour.
  * **„8h” icon**: Shows the last 8 hours, ending now, and plays from the middle of that span.
  * **„24h” icon**: Shows the calendar day, midnight to midnight, and plays from the middle of that day. When midday is still ahead, it plays from the middle of the hours already passed.
  * **Center (Target) icon**: Immediately centers the timeline so that the red playback indicator is exactly in the middle of the screen (replacing the old text button).
* **Date Navigation (Calendar & Days)**: Controls beside the displayed date allow rapid jumps:
  * **„<” (Previous Day)** and **„>” (Next Day)** buttons: Let you jump 24 hours back or forward instantly without opening the calendar dialog.
  * **Calendar icon**: Opens the calendar popup to select a specific date.
  * **Refresh icon**: Forces a fresh search of recordings. Clicking it sweeps the local cache of recording availability segments for all active channels and submits new queries to the NVR, which is highly useful to load files recorded just a few moments ago (replacing the old text button).
  * **Today (Today's date/number) icon**: Instantly jumps back to the current day (replacing the old text button).
* **Playback Speed Shortcuts**:
  * **„1x”, „2x”, „4x”, and „6x” icons**: Set the playback speed. 1× plays the sound. 2×, 4×, and 6× are silent. A new recording file starts at 1×, and the speed you chose is put back when that file's header arrives.
* **VCR Jump Buttons**:
  * **„15”, „45”, and „60” icons with circular arrows**: Let you quickly skip backward or forward by the specified number of seconds.
* **Recording Availability Bars**: Colored bars representing the found video segments on the recorder's disk are rendered below the timeline. A caching system prevents them from flickering while dragging. A mark the NVR saved is the full height of the bar. A mark that only the detection log has is half that height, in the lower half. When one of those is on screen, the note says tall = from the NVR. The timeline sits under the picture, and the picture fits in the space above it.
* **Auto-follow (Indicator tracking)**: The playback indicator (vertical red line) is constantly monitored. If the indicator goes outside the visible range of the timeline, the view will automatically scroll to center it. This option is intelligently locked during manual indicator dragging by the user.

### Camera Side Panel in Playback Window
A vertical side list on the right edge of the player lists all configured NVRs and their camera channels:
* **Toggling Channels**: Clicking any camera channel on the list adds it as an active playback slot on the timeline (spawning a video player). Clicking it again removes the channel.
* **Channel Context Menu**: Right-clicking an active video slot in the playback grid opens a menu to:
  * Toggle video quality (Main Stream / Sub Stream).
  * Close/remove the active player from the archive playback.

---

## 8. Downloading Recordings (Downloader)

From the Playback Archive window, you can download selected segments of recordings directly to your computer's drive as MP4 files:
1. Click the download icon (downward arrow) next to the selected camera.
2. Select the time range (start and end of the recording).
3. Select the destination file save location.
4. Click **Download**.

### Advanced Download Features:
* **Sequential Segment Downloading (1GB parts)**: The program automatically splits your time range query into physical file segments (roughly 1GB each on the NVR drive) and downloads and converts them one by one (using temporary `.pspart` files that are converted directly to `.mp4` format). This ensures highly stable downloads of long duration ranges without memory overflow or FFmpeg conversion hangs.
* **Overall Progress Visualization**: The progress bar (bright teal color) displays the overall download progress for the camera across all segments. The status text overlaid on the progress bar shows the current part and percentages, e.g., `Downloading part 1 of 3... 45% (Overall: 15%)`, with an outline styling to guarantee legibility on any background.
* **Filename IP Cleaning**: Video filenames (and live/archive snapshots) are automatically stripped of NVR/DVR IP addresses to keep them clean and human-readable (e.g. `4_Wejscie_glowne_2026-06-15.mp4` instead of `<RECORDER_IP>_4_Wejscie...`).

---

## 9. Advanced Settings and Customization in Options Window

The Options window, opened with the **Options** button, opens on **Settings**. It shows five tabs: **Recorders**, **Presets**, **Settings**, **Import / Export** and **Changelog**. The two items numbered 1 and 2 below are not tabs: the viewport settings are a dialog opened from a tile's right-click menu (**Quick tools > Change settings**), and the layout tools are the window opened by the grid button on the top bar.

### 1. Viewport Settings (right-click a tile > Quick tools > Change settings)
A dialog for the selected tile. It has:
* **Active Stream Connection**: the **Primary Stream URL** (RTSP/ONVIF) and a **Secondary Backup URL** for manual configurations. A camera that came from a recorder fills these in for you.
* **Channel Options**: the **FFmpeg options** for this tile, and a tick box that leaves this tile out of global FFmpeg changes.
  * **Tip:** for the fastest stream connection and maximum stability over RTSP, the recommended parameters are:
    ```ini
    -analyzeduration 100000 -probesize 500000 -fflags +nobuffer -flags low_delay -rtsp_transport tcp
    ```
    Do not set `-analyzeduration` to `0` on a stream with no audio. The Settings note below says why.
* Muting and unmuting a tile is done with the **M** key or the speaker button on the tile, not in this dialog.

### 2. Layout & Grid Tools (grid button on the top bar)
A window with four groups: **Window Division**, **Hero layouts**, **Geometry Ratio** and **Grid Operations**. Turn on its unlock switch first. See Section 5 for the details.
* **Asymmetric Cell Merging (Merge Highlighted Cells)**: Hold **Ctrl** or **Shift** and click to select several adjacent tiles, or hold **Shift** and use the **Arrow keys**, then click "Merge Highlighted Cells" to join them into one larger tile. This allows asymmetric layouts, for example one large camera with smaller feeds around it.

### 3. Recorders tab (Server Icon)
Full configuration manager for connections to Hikvision NVR/DVR devices (described in detail in Section 3). **Add Stream** on this tab saves an `rtsp://`, `http://` or `https://` address as a one-channel camera in that same list.

### 4. Presets tab (Star Icon)
One list of your saved grid layouts. A tile on any layout can hold a camera from any recorder. You can add an empty layout, rename one, show or hide it on the top bar (the Toolbar tick), or switch to it. Click a layout to select it, then use the round up and down buttons on the left of the list to move that one row. The layout buttons on the top bar follow that list order. Moving a row past the layout on screen still switches that picture.

### 5. Settings tab (Gear Icon)
This page has six sections, chosen with the buttons along its top: **Detection**, **NVR**, **Cameras and display**, **Audio**, **General** and **Camera Tools**. Detection is described in Section 13 and Camera Tools in Section 14. Global application settings include:
* **Allow running multiple instances**: Checking this box allows launching multiple parallel copies of the KVision process (by default, it restricts runs to a single active instance).
* **Auto-collapse settings**: Customizes sliding animation timing for the top bar and statistics panel.
* **Allow swapping viewports**: The checkbox *„Allow swapping viewport places”* lets you drag one tile onto another to swap those cameras.
* **Right-click permissions**: Switches to lock/unlock interactive controls in the right-click context menu (Enable context menu, Allow swapping viewports, Enable 'Remove camera' option, Allow changing viewport settings, Enable stream Main/Sub quality selection).
* **Hide Cursor in Full Screen**: The checkbox *„Hide cursor in full screen mode”* automatically hides the mouse cursor after a brief inactivity period during fullscreen viewing to ensure an unobstructed view.
* **Language selection**: Interface language. English is the only language shipped in this version, so the choice has no other effect.
* **UI Preferences**: Hide/show viewport status labels or control badges (such as auto-hiding the control overlays in the bottom right corner of tiles unless hovering).
* **Default FFmpeg Options & Bulk Update**: Allows configuring global FFmpeg options applied to new viewports (recommended: `-analyzeduration 100000 -probesize 500000 -fflags +nobuffer -flags low_delay`).
  * **Recommendation:** if your streams are slow to switch, or you are carrying settings over from an old KVision, change `-analyzeduration 0` to `-analyzeduration 100000` in the global settings and click "Update all cameras". Setting `0` on streams without an audio track causes delays in switching because FFmpeg will block for a hardcoded 5-second timeout waiting for audio packets. Setting a very low value (e.g., 100000 microseconds = 0.1s) completely resolves this issue while maintaining instant switching.
  * **Update all cameras button**: The **Update all cameras** button applies these global options to all configured viewports.
  * **Low-latency flags (`nobuffer`, `low_delay`)**:
    * `-fflags +nobuffer` adds the flag that disables internal demuxer packet buffering, so the picture does not lag behind, and leaves FFmpeg's other flags in place. It might cause stuttering if your network connection to the camera is unstable.
    * `-flags low_delay` tells the decoder to output frames immediately, but can cause brief artifacts/smearing in streams that use B-frames under rapid movements.
  * **Override checkbox**: You can exclude specific viewports from global updates or dynamic defaults by ticking the option that leaves out global FFmpeg changes in the individual Viewport Settings dialog. Useful for troubleshooting stuttering cameras.

**Settings > NVR** chooses what the recorder-status button looks for:
* **Check Hikvision NVR error status**: turns the check and the toolbar button on. The button is hidden when this is off.
* **Monitor offline status and login errors**, **Monitor CPU overload (>85%)**, **Monitor recorder hardware errors**, **Monitor hard disk faults/abnormalities**, **Monitor unformatted hard disks**, and **Monitor full hard disks (loop coverage disabled)**.

**Settings > Audio**:
* **Disable audio entirely**: KVision does not open the audio track. No tile has sound, and the dropped-audio message cannot appear. Muting a tile only turns that tile's speaker off, so the message can still appear while tiles are muted.
* **Repair Hikvision live audio**: **Choose cameras...** lists the cameras. Tick a camera whose live sound was dropped. **Find broken audio** reads each camera's live audio description and ticks only a broken AAC line. A correct description, and a camera with no audio, stay unticked. The result lists the encoding and marks a broken line in red. Only a ticked camera is repaired, and only on this computer. Every other camera stays as it is. The cameras and their recordings are not changed.
* If a camera's live audio keeps failing, KVision shows **Live audio was dropped** once during that run and names the camera. One brief failure does not raise it. **Choose cameras** opens the same list. **Not now** leaves the list unchanged.
* **Maximizing camera to full screen does not unmute**: unticked by default, so maximizing a camera turns its sound on. Tick it to leave the tile muted.
* **Turn off the Talk button (two-way audio)** hides the microphone button on the tiles. **Talk microphone** chooses which microphone that button uses. While the button is held, the other person's voice is played steadily from the talk channel and the picture goes quiet. This computer's speaker is removed from the microphone. If that voice does not arrive and the removal cannot be done, the tile is silenced. About one second of speech from the press is sent when the camera accepts, one packet at a time. A quiet microphone sends nothing, so the camera can keep its own microphone open.

### 6. Import / Export tab
Saves your recorders, layouts and settings to a configuration file (`.conf` / `.ini`) and loads one back. Snapshot and video paths are adapted to this computer on import. **Open configuration folder** opens the folder where KVision keeps its settings, logs and event pictures (`~/.config/KVision`).

### 7. Changelog tab (Clock/Document Icon)
Presents an interactive timeline showing the complete release history, updates, bug fixes, and feature additions of KVision, ensuring you have direct access to program updates details.

---

## 10. Keyboard Shortcuts and Mouse Controls

### Keyboard shortcuts:
| Key / Shortcut | Action |
|---|---|
| **F** / **F11** | Toggle Full Screen mode. |
| **M** | Mute / unmute audio (works for the active camera with audio). |
| **Space** | Play / Pause playback in the Playback Archive window. |
| **Alt + 1** to **Alt + 9** | Quick switch to a preset/layout at indices 1 to 9. |
| **Alt + Left Arrow** | Quick switch to the previous preset/layout in the collection. |
| **Alt + Right Arrow** | Quick switch to the next preset/layout in the collection. |
| **Arrow keys (Up/Down/Left/Right)** | Navigate and move the active focus/selection between camera viewports. |
| **Shift + Arrow keys** | Select multiple adjacent camera viewports simultaneously (used for cell merging, etc.). |
| **Ctrl + N** | Open a new, independent auxiliary window. |
| **+** / **-** | Zoom in / Zoom out (PTZ-capable Hikvision cameras). |
| **Shift** (drag marquee) | Force marquee selection to lock in a 16:9 aspect ratio during interactive zoom. |
| **Esc** | Exit Full Screen mode / cancel active viewport selection. |
| **Page Up** / **Page Down** | Move one page in the list under the pointer. While Recent detections is open, they move that list. |
| **Home** / **End** | While Recent detections is open, move to the top or the bottom of that list. |

### Mouse interaction:
* **Left mouse button**:
  * **Double-click** on a camera viewport in the grid maximizes it to full screen. Another double-click restores the grid view.
  * Drag the timeline in the Playback window to navigate.
* **Middle Mouse Button (Scroll wheel click & drag)**:
  * Drag to pan and move the digitally zoomed/magnified image around the viewport field of view (works in Live, Archive, and Mini-player).
* **Right mouse button (Context Menu)**:
  * Opens a quick settings menu for the selected viewport (allows removing the camera from the grid, changing between Main/Sub streams, or accessing individual display parameters).
* **Mouse Scroll Wheel**:
  * A list, the manual, and settings follow the wheel and stop when the wheel stops.
  * On the live camera page, scrolls between the saved layouts shown on the top bar (the same views as the preset buttons). Scrolling up moves to the next view on the right, scrolling down moves back, and the list wraps around. Hidden presets are skipped. A short label shows the layout name. Hold **Ctrl** while scrolling over a camera to zoom that view instead. While a camera is maximized (double-click), the wheel stays on that layout and moves to the next or previous camera in it, skipping empty cells. Scrolling up moves to the next camera, scrolling down to the previous, and the list wraps around.
  * Adjusts scale (Zoom) of the timeline in the playback archive player.

---

## 11. Taking Snapshots and Path Configuration

A snapshot can be taken from a live tile or from playback.

### Taking Snapshots:
1. A camera icon overlay button is available in the bottom-right corner of each viewport (detailed in Section 4).
2. On a live Hikvision tile, the button asks that camera for its own snapshot. A channel on a recorder asks the camera behind that channel. Quick playback saves the picture on screen. If the camera does not answer, the picture on screen is saved instead.
3. A successful capture is confirmed by the camera icon flashing orange (`#ff7a00`) for exactly 1 second.
4. **Playback**: In the archive window, the snapshot is the picture on screen, at the stream's own resolution, whatever size the tile is on the monitor.
5. **Folder and filename**: Snapshots use the same layout as downloaded video. They are saved under the snapshots folder in a `yyyy-MM-dd` directory, named `Recorder_Channel_Camera_yyyy-MM-dd_HHmmss.jpg`. Archive snapshots use the playhead time. Live snapshots use the current time.

### Saving Path Configurations:
1. Go to the **Settings** tab (gear icon in the options window).
2. Under the **Saving** section, you can configure the default paths:
   * **Default snapshots path**: Folder where snapshots will be saved (defaults to `~/Pictures/CCTV`).
   * **Default recordings path**: Folder where downloaded MP4 videos will be saved (defaults to `~/Videos/CCTV`).
3. Clicking the `...` browser button opens your operating system's native folder selector (Breeze in KDE).
4. **Browser Button Behavior**: The directory picker opens precisely at the path typed in the text field (if it exists). If the field is empty, invalid, or pointing to a folder you don't have access to, the dialog falls back and opens at your home directory (`~/`).

### User Interface Settings (UI):
1. Go to the **Settings** tab (gear icon in the options window) or open the **Options** window.
2. In the **User Interface Settings** section, you can customize the visibility of elements overlaid on the camera tiles:
   * **Show channel status in the top left corner of the viewport** (default enabled) — Displays stream loading, playing, and connection status information. The small badge reads like `MAIN | RTSP | H.265 | 30 FPS | 4.2 Mbps`: which stream the tile plays, how it is fetched, **the video encoding (H.265, H.264 and so on)**, the frame rate and the bit rate. The encoding is read from the stream KVision plays, so it shows once the video is up, and is left out for a tile that plays through the Hikvision SDK player or for a quick playback, which do not report it.
   * **Show camera info in the bottom left corner of the viewport** (default enabled) — Displays the camera name retrieved from the Hikvision recorder.
   * **Show control icons in the bottom right corner of the viewport only when hovering** (default enabled) — Automatically hides the control button panel (snapshot, archive, 1:1 pixel-to-pixel, region zoom) when the mouse cursor is outside of that specific camera viewport. The icons appear instantly as soon as you move your mouse over the viewport (no click required) and disappear when leaving, maximizing the visibility of your camera streams.
   * **Show info fields only when hovering** (default disabled) — Analogous option that hides the status on top-left and name on bottom-left of viewports, displaying a completely clean camera stream unless the cursor is moved over that specific camera tile. A hidden full-screen cursor hides the name too. The name stays off a tile with no picture, unless that tile is a Hikvision camera.

---

## 12. The Right-Click Menu and Quick Tools

Right-click a camera tile to open its menu. Some entries show only when they apply (for example, the web page entry shows only for a Hikvision camera) or when the matching permission is on in Settings. A 4:3 picture in a 16:9 tile fills the tile on its own, so there are no black bars beside it. A picture only a little wider than its tile, such as a panoramic that does not match the tile exactly, fills the tile the other way, so there are no bars above and below. A picture more than about a third wider than the tile keeps those bars. A 16:9 picture in a matching tile is left at its own shape, and a 4:3 layout is left alone.

* **Replace camera / Add camera**: put a different camera on this tile (see Section 3).
* **Remove camera** and **Stream selection** (Auto, MAIN only, SUB only). The snapshot button on the tile still saves a picture. Dragging a tile still swaps cameras when that is allowed.
* **Playback**: opens this camera's archive with the 24 hours ending now on the timeline. The same clock time yesterday is at the left, and the current time is at the right. Playback starts one hour before the current time.
* **Open camera web UI**: opens the camera's own web page in your browser (the browser can be chosen in Settings > General > Web browser).
* **Detection frame**: turns the frame and label on or off for this camera only. It works only when the detection frame is switched on in Settings > Detection.
* **Detection sound**: plays the sound chosen in Settings > Detection on this camera. It starts off. The sound plays when the report would draw a frame, and it still plays when that frame is off. The same camera waits 10 seconds before it plays again.
* **Detection events...**: opens the detection log for this camera (Section 13).
* **Quick tools**: a sub-menu with:
  * **Reload**: restarts this tile's stream.
  * **Check detection setup...**: a read-only check of what the camera reports about detection (metadata, zones, rules, where each rule lives, whether it notifies the Surveillance Center). It changes nothing and lists what is missing.
  * **Change settings**: the Viewport Settings dialog (Section 9, item 1).
  * **VCA > Show VCA Line Rules**: KVision draws that camera's rule lines and zones on the picture, in blue, and red while that rule is in alarm. They are read from the camera's smart data, so they show on the main stream and the sub-stream, including a panoramic camera that has no switch for drawing lines into the video. The camera is not changed. The tick is remembered for that camera. Lines are not drawn while the tile is zoomed or at 1:1.
  * **VCA > Target Boxes**: draws a box on every person or vehicle the camera is tracking, green, and red while that target sets off a rule. A small green dot stays tight in the top-left corner of a tile that has this on, including when nothing is tracked. The blue YOLO dot is the same size and sits tight in the top-right corner. A small name sits on the box in that same thin colour: Human, Vehicle, or Target. A camera that can tell an animal also says Animal. Playback draws the same name. There is no filled label. Same smart data, and the camera is not changed. The tick is remembered per camera.
  * **VCA > YOLO26n Boxes**: draws a light blue box, with the name just outside it, around what YOLO26n sees in this camera's picture. A small blue dot stays tight in the top-right corner of a tile that has this on, including when nothing is detected. The green target-box dot is the same size and sits in the opposite corner. A person, a truck, a chair, and the rest of the eighty names are included. A score under 0.20 is left off. Right-click the tile, VCA, Score. That row sits under YOLO26n Boxes and starts further to the right. Choose a higher score for that camera. It cannot be set under 0.20. Another camera keeps its own score. The next look on that camera uses the new score. Four cameras can be on at once. Turning a fifth on turns the oldest off. The tick is remembered for that camera. KVision asks that camera for a still a few times a second. A camera on a recorder is asked through the recorder. A standalone camera is asked on its own address. The tile's main or sub stream does not choose that still: the sub stream still is tried first, and the main still is used only when the sub stream does not answer with a picture. An AMD or NVIDIA graphics card reads the still. A discrete AMD card is used when one is present, and a discrete NVIDIA card is used ahead of a built-in AMD chip. The camera is not changed. Boxes are not drawn while the tile is zoomed or at 1:1, or while the archive window has paused the live pictures. The dot stays.
  * **Noise filter (camera sound)**: the camera's own "Environmental Noise Filtering" switch. A tick shows when it is on. It is an on/off switch only.
  * **Activate Flashing Light**: makes the camera's built-in light flash. The camera stops it after its own programmed time. Some newer cameras (a G3 was tried) accept the command but have no on-demand strobe, so nothing flashes; the tooltip says so.
  * **Play Warning Message**: opens this camera's own warning messages. Choosing one plays it once. **It is loud.** The warning saved on the camera stays as it is. If Audio Alarm is off, that switch is turned on for the message and then put back.
  * **Reboot Camera**: restarts this one camera after you confirm. The camera is offline for a minute or two and records nothing meanwhile. A recorder is never restarted from here.

The camera controls in Quick tools show only on a camera that reports the feature, and each one changes only the camera you right-clicked.

---

## 13. Detection Events: Frames, Log and Pictures

Cameras and recorders tell KVision when they detect something. KVision uses those reports in three ways: a **frame and label on the tile**, a **log line**, and a **picture**. They are set up in **Settings > Detection**.

### What the tile shows
When a camera reports a target, the tile shows a frame with a label, for example **HUMAN - INTRUSION**. The first word is what the camera thinks it saw. The second is which rule fired.
* **Target words:** HUMAN, VEHICLE, ANIMAL, or **OTHER** when the camera could not classify the target.
* **Rule words:** LINE, INTRUSION, ENTER, EXIT or SMART (another smart event).
* **MOTION** alone is plain motion: something moved, and the camera named neither a target nor a rule.
* **FACE DETECTED** (a purple frame) shows when a camera with face detection reports a face.
* A new line, intrusion, entrance or exit report holds the label for about ten seconds against plain motion, so a motion report does not replace it.
* The frame stays for the number of seconds you choose (Settings > Detection) after the last report.

### Settings > Detection
* **Detection frame**: turns the frames on, sets how long they stay, and lets you pick which kinds of report and which targets draw a frame. A frame is drawn when the kind of report and the target are both ticked. An empty kind row draws no frame. Face detection follows only its own tick. These choices change **only the frame and label on the tile** (and the Frames.log file). They do **not** change what the detection log or the saved pictures hold.
* **Detection sound**: the clip and its volume. The clips are Pop, Ping, Tick, Drop, Chime, Delete, Bell, Bubble, Alarm, Warning, Whoop Whoop, Motion, and Other Alarm. Ping is the one it starts with. The volume is KVision's own, and it starts quiet. The computer's main volume still applies, so a muted output stays silent. Each camera is switched on from its right-click menu, or from the detection frame window, and the sound starts off. A camera plays it when a report would draw a frame, and it still plays when that frame is off. The same camera waits 10 seconds before it plays again. Two pictures of that camera share the wait. The background logger does not play it.
* **Where detection events come from**: for a camera behind a recorder, take its reports from the camera itself or through the recorder. The list can mix the two per camera. Each camera is read from one place only, so nothing is logged twice.
* **Plain motion**: some cameras (a panoramic camera, for example) can only say that something moved. Two tick boxes choose whether to write it to the log (one line when movement starts, the next only after 10 seconds of stillness) and whether to show a MOTION frame. Both are off by default.
* **Detection log and pictures**: keep logging after KVision is closed (a small background service), and how many event pictures are kept per camera (the newest ones; older ones are deleted). Detection, frame, and other-event lines are kept for 90 days.

### The detection log window
Open it from a tile's right-click menu (**Detection events...**). Each line shows the time, the target, the type, the zone beside the type when the camera named one, the camera, a YOLO26n column, its address, the source (Camera or NVR), a picture button and a play button. The YOLO26n cell says Yes when that model changed the picture to Human, Vehicle, or Animal. The score sits beside Yes as a percentage. A line saved before that score still says Yes. The window opens with the newest 10 entries. **Load 25 more** adds the next 25 older ones.
* **Top row (what to show):** *Only this camera*, a time range, and **Targets** and **Types** buttons that open lists of tick boxes. Tick one or several to show only those; nothing ticked shows everything. Each button shows how many are ticked, and **Clear** unticks them all. The lists stay open while you tick, and the log is changed once, when you close a list.
* **Bottom row (what to leave out):** **Targets** and **Types** buttons that open lists of tick boxes. Tick what you do not want in the list. For example, tick *Unnamed motion* to hide motion that did not say what moved. The list stays open while you tick several; press Escape or the button again to close it, and the log is changed once, when the list closes. Each button shows how many items are ticked, and **Clear** unticks them all. The ticks reset when the window is opened again.
* **Picture button:** shows the picture saved for that event. That row is highlighted, and the next and previous picture move the highlight to the row of the picture on screen. A report of plain motion with no target has no picture, and a labelled motion report gets a still asked for from the camera (at most one every 30 seconds per camera). **Standard**, **High fidelity**, and **Fast** are on the picture, including a scene picture and a later snapshot with no target box. They enlarge the whole picture four times. When the picture is zoomed, the same buttons cut out the part in the window, enhance that crop, and keep the size on screen. A note on the picture says to zoom to the item of interest first, which makes the enhancement faster. Standard is for everyday photos, High fidelity keeps more detail, and Fast is quicker. It can take a minute. The camera's file is unchanged. After an enhancement finishes, **Original** and **Enhanced** appear. Each shows that picture and does not run the enhancement again. Original returns to the zoom and position from when the enhancement was started. The snapshot button asks which picture to save. **Camera picture** is the file the camera took. **On screen** is the view in the window. **Enhanced picture** is the last enhancement, and that choice appears after one has been made. Closing Detection events deletes those copies. If Upscayl or that model is missing, the picture says so. The installer says the same when it cannot find them, and section 2 says how to add them. The mouse wheel zooms in and out. Drag the picture while it is zoomed. Double-click returns to the whole picture.
* **Who draws the box on that picture.** On the camera's own page, under VCA (or Event) > Smart Event > General Settings > Metadata, the switch **Overlay Rule Frame and Target Frame on Background Picture** chooses. Leave it **off** when you look at pictures in KVision. The saved photo stays plain, and KVision draws the red target box and the orange zone. **Target and zone** on the picture hides or shows that drawing. Turn the switch **on** only when those same pictures are also opened outside KVision (an email, FTP, or the camera's own page). The camera then burns its outline into the file, KVision sees that outline and adds nothing, and the tick is hidden. KVision's own **VCA > Show VCA Line Rules** draws the live lines on the tile and does not use that switch.
* **Play button:** opens the recording about 10 seconds before the event. It is dimmed when the recorder no longer has video that old.
* **Log words:** "Other" in the log means the same as OTHER on the tile: the camera named a target KVision could not class as human, vehicle or animal.

### Log files
These are kept in `~/.config/KVision/logs` (**Open configuration folder** in the Import / Export tab opens it):
* `Detection.log`: the detection log shown in the window.
* `OtherEvents.log`: events a camera sent that KVision has no type for (written with the camera's own type name). Heartbeats and port changes are left out.
* `Frames.log`: each frame the tile showed, with its words and tile number.

---

## 14. Camera Tools (Backup, Clock, Firmware, Reboot)

**Settings > Camera Tools** works on one camera at a time, using that camera's own address (not the recorder's). A camera uses the recorder's login unless you give it its own username and password. KVision tries a login once and never with a blank password.

* **Target boxes and VCA lines**: *Choose cameras...* opens a list with a tick for target boxes and a tick for VCA lines. A tick takes effect at once and is the same tick as right-click > VCA on a tile. KVision draws them. A tile with target boxes on shows a small green dot tight in the top-left corner. The blue YOLO dot is the same size in the top-right corner. Each target box has a small name in the same thin colour: Human, Vehicle, or Target. A camera that can tell an animal also says Animal. The camera is not changed.
* **Video stream**: *Choose streams...* sets **Auto**, **Main**, **Sub** or **Third** for each camera. The choice is used on every layout that shows that camera, including a layout it is added to afterwards. Auto uses the sub-stream on a multi-camera layout and the main stream when that tile is alone. Each layout that already shows the camera is listed under it with **Exclude**. A ticked layout keeps its own stream. Right-clicking a stream on a tile sets that tile and ticks Exclude for that layout. Clearing the tick puts that layout back on the camera's choice.
* **Camera backup**: *Back up* saves the picked camera's configuration to the `backups` folder next to the settings file, with a small `.json` file beside it. *Back up all cameras* does every camera in turn. *Restore* puts a chosen backup back on the camera it came from only: the serial number must match, a fresh backup is taken first, and nothing is sent if that fails. The camera restarts afterwards.
* **Camera settings (read only)...**: reads a camera's device and firmware, the number of live view connections when the camera reports it (and the highest number that camera will accept), time and network, video streams, picture settings, detection rules and what each does, the hours of its speaker and light, memory card, recording and users (names only). When the image parameter schedule is switched on, that read shows each scene's hours as a 7 day strip, the same way the speaker and the white light are shown. A camera with all twelve months also shows that year once, beside this month, with each hour in that scene's color. The heading names the month. Each scene's hours sit above that scene's bars in the same color. Basic is blue and Low Illumination is orange. The speaker and the white light stay blue. A schedule that is saved but not in use stays one line. A two-lens camera is read once per lens, and those sections are named with the lens. *All cameras* reads every camera into one table, and each camera's row appears as soon as that camera has been read. The Live views column is that connection number. A two-lens camera's Motion, Intrusion and Line crossing cells name each lens. Closing the window stops that read. Nothing in it can change a camera.
* **Camera clock and firmware**: *Check* shows one camera in the box. It compares that camera's clock with this computer's and shows its firmware version, build date and model. A clock more than two minutes off is flagged. The date at the end of the firmware line is the day the camera was read. The version is compared with the note you typed for that model, not with a Hikvision list. That box also shows a note about the newest firmware for that model and a button that opens Hikvision's own page for it. *Check all* opens a table of every camera: the name, the address, and the firmware version, filled in as each camera answers. Click a heading to sort the rows. Click that heading again to reverse the order. A camera that does not answer shows that in the firmware column. KVision never installs firmware.
* **Reboot a camera**: restarts a camera that is not on a tile (the right-click **Reboot Camera** does the same for a tile). You are asked first.

---

## 15. Watch TV

Right-click a tile and choose **Watch TV**. That tile lists free-TV groups such as News, Sports, and Movies. **Live**, at the top, fills the layout with every channel and what is on now and next. Picking a channel plays it and returns the tile to the size it was. The other tiles stay on their cameras. **Camera** or **Close TV** puts the tile back. The channel address is read when you pick the channel and is not saved with the layout. The channel can include its commercials. The tile asks for one lighter picture instead of every size the channel offers. The TV has its own volume, starting at half. The cameras keep the volume saved on the layout. The volume bar hides after a few seconds and comes back when the pointer is over the picture. The mouse wheel on that tile does not change the layout or zoom. Without a public internet connection the Watch TV entry is not in the menu. A VPN that leaves the United States can keep the guide from loading.

### YouTube
Watch TV also offers YouTube. Settings, under Watch TV, lists news channels, and a tick chooses which of them appear on the tile. The tile uses yt-dlp to open the picture. `./install.sh` downloads that program when KVision does not already have a copy. A channel's videos link opens that channel's videos, twenty-five at a time. Load More fetches the next twenty-five. That address is not saved. On a video, the bar can pause, jump ten seconds, and move to a point on the line. Low, Med, and High ask for a picture near 360p, 480p, and 720p, starting at Med. A live channel can be paused and the picture size changed. Cameras stay on the camera player.
