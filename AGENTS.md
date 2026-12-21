# KVision

Linux-only Qt 5 / QML client for a Hikvision camera wall, playback, PTZ, and detection. A saved RTSP, HTTP, or HLS address can show a picture and nothing more. This fork starts from Arkanista/KVision 2.7.5 and does not track upstream. Do not merge histories, add Windows or packaging, or add the Hik-Connect phone app.

This file is for coding agents. The program does not read it. The in-app manual is `INSTRUCTIONS.md` (compiled in through `kvision.qrc`). User-facing history is `CHANGELOG.md` and the `changelogData` list in `src/SideBar.qml`. Both must move together.

## Before editing

Write the change as a numbered item in `docs/TODO.md` before editing code for it. That file is gitignored. One heading, then steps, then a `Check:` line that says what proves it. A direct request to make the change is the go-ahead. Do the asked change only.

Do not describe what a camera shows. Do not open the wall to look at a picture. Do not write the live layout or edit `~/.config/KVision/KVision.conf` unless asked. Settings live there and survive uninstall.

## Build and check

QML, `INSTRUCTIONS.md`, and translations are compiled into `build/kvision`. A source edit is invisible until that binary is rebuilt and the open window is started again. `./kvision` runs the existing binary and does not rebuild when one is already there. There is no system copy in `/usr/bin`. Use this checkout.

```bash
cmake --build build
cd build && ctest --output-on-failure
```

`ctest` from the repo root finds no tests. `kvision_tests` needs GTest and talks to no camera and no window. Name a new test after the behavior and add it to the `kvision_tests` sources in `CMakeLists.txt`.

Do not run `diagnose_live`, `diagnose_archive`, or `diagnose_compression` against a real recorder. They are SDK probes. Passwords go through `src/diagnosepass.h`, never on the command line and never in the environment.

Replacing `build/kvision` makes the user unit `kvision-events.service` drop the deleted binary and start the new one. An open window keeps the old inode until it is closed. The logger yields while the window holds `~/.config/KVision/kvision-ui.lock`, and it watches cameras only while the window is closed. Parser changes need that unit restarted. A toolbar-only QML change does not.

`./install.sh --update` pulls, rebuilds, and restarts the logger. It refuses a dirty tree. Do not use it as a way to compile a local edit.

## Logins and secrets

Recorder passwords live in `~/.config/KVision/recorders.secrets`. Do not print them, log them, put them on a command line, or commit them. Do not dump `KVision.conf`. Parse that secrets file as JSON. A camera with no entry of its own uses the recorder's secret. Try a login once. `LoginGuard` (`src/loginguard.h`) refuses a rejected password for the rest of the process. HTTP 401 and SDK errors 1, 26, 153, and 2193 are refusals. SDK 47 and 152 mean the username is missing and block every password for that user. A timeout or HTTP 403 is not a refusal. These PTZ cameras return 403 for one ISAPI address while the same password still opens the picture and the SDK.

A still of a recorder channel comes from the camera behind that channel (`src/snapshotpicture.h`), not from the NVR picture API. Do not change a camera's image, stream, NTP server, or a recorder's video settings unless asked.

## Where to look

| Area | Start here |
| --- | --- |
| Wall, tiles, layouts | `src/RootWindow.qml`, `src/ViewportsLayout.qml`, `src/viewportslayoutmodel.cpp` |
| One camera picture | `src/Player.qml`, `src/qmlav/` |
| Detection, tracking stills, picture rules | `src/hikvisionevents.cpp`, `src/eventalert.cpp`, `src/picturerules.h` |
| Playback and download | `src/PlaybackWindow.qml`, `src/hikvisionarchiveplayer.cpp` |
| Settings | `src/SideBar.qml`, `src/context.cpp` |
| Background logger | `src/headlessevents.cpp`, `src/eventservice.cpp` |
| Passwords | `src/recordersecrets.cpp`, `src/loginguard.cpp` |
| Hardware decode | `src/hwdecode_decision.h`, `src/vaapi_handoff_lock.h` |
| Watch TV | `src/tvguide.h`, `src/TvGuide.qml`, `src/youtubempv.cpp`, `src/youtube.h` |

`src/qmlav/` is the FFmpeg path for non-Hikvision streams and stays. `src/hikvision_sdk/` is the vendor SDK. Apt does not provide it. Link it with RPATH, not RUNPATH.

Live decode must keep working on other machines. Do not force the graphics chip on every computer. Auto probes VA-API and draws through that surface. Do not add an NVDEC or CUDA drawing path. An NVIDIA machine uses the chip after `nvidia-vaapi-driver` is installed. The normal NVIDIA driver does not provide VA-API. The installer warns when that package is missing. It does not install the package or the proprietary driver. Mute and "Disable audio entirely" share `generalSettings.disableAudio` and must not reload a live stream. AAC repair is per camera, off until ticked, and only for live view (`src/rtspaudiocompat.cpp`).

Confirmation dialogs stay `modal: true` and `dim: false` so the wall behind them is not tinted.

## Detection frame

A frame is drawn when the event kind and the target are both ticked (`classifyEventAlert` in `src/eventalert.cpp`). An empty kind list draws no frame. Face detection follows only the Face tick, and a face alert carries no human, vehicle, or animal label. Plain motion that names no target matches the Other target. The detection sound plays on a report that would draw a frame, including when the frame itself is switched off. The same camera waits 10 seconds (`detectionSoundGapMs`). Do not treat a ticked target as every event of that target.

## Watch TV

One tile. The other tiles stay on their cameras. Xumo and YouTube share that tile, and Close TV closes either one.

Xumo reads public list `10006` (`tvGuideChannelListUrl`, `geoId=us`). List `10032` is used only after `10006` fails. There is no device registration. Skip a callsign that ends in `-DRM` or `DRM-CMS`. Keep every other live channel, including two that share a number. A new channel starts at one picture at or under `tvGuideSubstreamMaxBits` (2.5 Mbit/s), or the smallest picture when every size is heavier. The play address is fetched when the channel is chosen and is not written onto the saved layout. `~/.config/KVision/tv-guide/channels.json` is a cache, not the source.

The menu row appears only when a public reachability check returns HTTP 204 (`tvGuideWanReachable`), or that tile is already watching so Close TV remains. A hidden Qt Quick menu item still takes a row unless its height is 0. The wheel on a Watch TV tile is a no-op (`tvTakesWheel`): it does not change the layout, zoom, or page the guide. While a channel is open the tile probe is `analyzeduration` and `probesize` of 5000000. Closing puts the camera probe back (`analyzeduration` 100000, `probesize` 500000). Do not mark HTTP or HLS realtime, do not set an `rt` option, and do not run an HLS segment through the realtime frame coalescer. Pace a recording from the stream start. Do not clamp a long timestamp wait to zero.

YouTube is libmpv drawn into the tile (`src/youtubempv.cpp`). Cameras and Xumo stay on QmlAV. Do not use a web view or a separate window. X11 and Wayland use `hwdec=vaapi-copy` and do not pass a native display. Do not pass `MPV_RENDER_PARAM_WL_DISPLAY`. Keep `config=no` and `ytdl-raw-options=ignore-config=,no-playlist=`, so a user yt-dlp config cannot remux a download into `~/Videos` and a signed address is not logged. Call `installKvisionFfmpegLog()` after `mpv_initialize` and after `mpv_terminate_destroy`. mpv 0.37 puts FFmpeg's default logger back. Leave `video-timing-offset` at mpv's own value. `LC_NUMERIC` has to be `C` before `mpv_create`.

In a header that Qt compiles, do not name a local `slots`. The `slots` macro eats the declaration. The now/next hash is `guideSlots`.

The `kvision` wrapper keeps a `qt-openssl` directory of plain `libssl.so` and `libcrypto.so` links to system OpenSSL 3, ahead of the camera SDK on `LD_LIBRARY_PATH`. Without those names Qt can bind the SDK's OpenSSL 1.1 and the guide stops. The SDK still opens `libssl.so.1.1` by its own name. Do not remove that directory.

## Leave out of commits

Do not stage `analysis/`, `legacy/`, or `modernized/`. They are local notes and trees, and `analysis/` holds secrets. Do not stage `docs/TODO.md`, `docs/IDEAS.md`, `build/`, or `Testing/`.

Commit only when asked. One behavior per commit, described as what the user sees. Split unrelated fixes. Do not add a `Co-authored-by` trailer unless asked. Do not commit firmware for the GNSS clock or any other ESP32. That sketch lives outside this repository.
