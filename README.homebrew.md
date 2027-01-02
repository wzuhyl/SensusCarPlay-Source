# VoCarplay

An independent CarPlay receiver for Volvo Sensus IHU 3.2 with CarPlay on the centre screen and a separate map on the driver display. Package 0x000000EB can be installed alongside the original CN 0x000000EA and upstream 0x000000E9. Use one receiver at a time and stop the other app's autostart and connection before switching. This is an unofficial project. The first VoCarplay beta is distributed as a Homebrew USB-install VBF on [GitHub Releases](https://github.com/wzuhyl/SensusCarPlay-Source/releases/tag/v1.0.34-vocarplay-beta1).

Based on LIVI by Lasse Heitgres (https://github.com/f-io/LIVI)

This fork also isolates microphone capture across sessions, stops capture after an unsafe driver cleanup, bounds startup and stream recovery, protects the instrument renderer's frame, and retries the separate navigation output after its cooldown. Relative zoom steps require a numbered reply. Whole-screen and tile layouts can be confirmed by a newly rendered frame. It checks instrument video traffic and new rendered pictures independently, retains the vehicle resource locks until cleanup is confirmed, and retries refused audio releases. Normal stop exports application reports only. The screen-program copy action is available in engineering mode.

## iPhone 连不上时

如果应用一直停在“等待 iPhone”，或者车机报 CarPlay 连接错误，可能是原车 CarPlay 先把 iPhone 抢走了。以下步骤帮助过一位 V60（2020 款，IHU 3.2）车主：

1. 在车机设置里关闭“Apple CarPlay 自动启动”。
2. 插上 iPhone，手动打开一次车机自带的 CarPlay。
3. 拔掉 iPhone。
4. 打开 VoCarplay，点击 **连接 CarPlay**。
5. 此时再插上 iPhone。

这只是绕行办法，不一定每台车都有效。如果无效，请带上车型与年份、IHU 版本、iOS 版本，以及 **工程模式 → 保存日志到 U 盘** 的日志报告到 [本 fork](https://github.com/wzuhyl/SensusCarPlay-Source) 反馈。

## 1.1.0-beta — Vehicle test prerelease

USB test prerelease for IHU 3.2, app version 86, package ID `0x000000EB`, deployment part `31667039` version `DY`. This build carries the reviewed navigation, instrument display, audio, media-key and dual-display icon changes under the explicit beta version name. Install through Homebrew and verify the changes while parked.

## 1.1.0 — Initial vehicle test build

USB test release for IHU 3.2, app version 85, package ID `0x000000EB`, deployment part `31667039` version `DX`. It includes the instrument settings, audio tail and media mixing fixes, widened display range, dual-input media keys and new dual-display navigation icon from the subsequent VoCarplay betas. Wheel notifications belonging to an earlier events session are discarded. Install through Homebrew and verify the changes while parked. Vehicle confirmation of the navigation app and audio driver behaviour is still pending.

## 1.0.34-vocarplay-beta6 — Dual-display navigation icon

USB test build for IHU 3.2, app version 84, package ID `0x000000EB`, deployment part `31667039` version `DW`. The launcher, tile, connection view and iPhone CarPlay icon use the new dual-display navigation artwork.

## 1.0.34-vocarplay-beta5 — Instrument geometry, media keys and release packaging

USB test build for IHU 3.2, app version 83, package ID `0x000000EB`, deployment part `31667039` version `DV`.

- The widest instrument display setting now advertises 210 x 158 mm at 960 x 720. The safe rectangle follows the narrower VoCao V84 layout, with its lower edge fitted to our visible instrument plane. The standard setting remains 165 x 124 mm. Reconnect CarPlay to apply the display geometry.
- The receiver and Qt window publish media keys through independent bounded queues. The receiver pairs duplicate inputs from the two paths, rejects stale session events and completes each HID press with a timed release. Genuine successive presses from one path retain their order.
- Includes the previous navigation audio and instrument fixes. The release tool synchronizes version metadata, validates the ARM VBF and builds the installation archive with checksums and notes.

## 1.0.34-vocarplay-beta4 — Media navigation output

USB test build, app version 82 and deployment version `DU`. Navigation mixes directly into the media output when Media audio is selected. Switching audio routes and pausing music retain pending guidance audio. A standalone prompt on the selected media source has a short-audio fallback.

## 1.0.34-vocarplay-beta3 — Complete navigation prompt playback

USB test build, app version 81 and deployment version `DT`. The separate navigation output retains its loan through short pauses and drains submitted audio before returning it. Consecutive navigation streams keep compatible PCM, and a short receive window preserves late final datagrams.

## 1.0.34-vocarplay-beta2 — Instrument settings and music information

USB test build, app version 80 and deployment version `DS`. Instrument scene and display scale changes are advertised together on reconnect. The map can display music information below it; the former real-time tile setting also has a clearer explanation.

## 1.0.34-vocarplay-beta1 — First on-car test build of VoCarplay

Pre-release for Volvo Sensus IHU 3.2 and the Homebrew USB installer. App version 79, package ID `0x000000EB`, deployment part `31667039` version `DQ`.

- Based on CN 1.0.34, with the independent VoCarplay name and icon, instrument layout, V62 area filtering, day/night synchronization, smooth tile/full-screen transitions and EGLImage video support.
- Checks instrument video traffic and new rendered pictures independently. Waits for driver display, audio and microphone recovery, with retry on refused resource releases. Keeps receiver and wireless interlocks until their workers finish.
- Preserves a stop requested while the receiver is starting or draining audio. Ordinary stop exports application reports and the screen-program copy action remains available in engineering mode.
- Parked-car verification is pending, including AMap arrows, arrival time, zoom and navigation audio.

The following notes describe the original CN version history.

## 1.0.34-beta-cn — Test build: car navigation audio restored, audio stability fixes and disconnect handling

**Test build (GitHub pre-release). Not in the Homebrew repository (`spappstore.json` remains at 1.0.28-beta-cn).** Field report: choosing the car navigation audio in the settings did not bring back separate navigation and media volume, and crackling/popping was heard during navigation prompts.

- **Car navigation audio restored (independent knobs).** The settings page has three CarPlay sound outputs again: Car navigation audio / Media audio / Voice assistant audio (default Media audio; probes 15/16/17, saved as `data/music-old`). With Car navigation audio, music stays on `Compress Audio Output` (media knob and icon) and directions are requested as a plain Notice (`GetSoundOutStatus(CarPlay, on, 0, 0x13)`, four arguments with no dB/ms) and written to `RG Output2` at 44.1/48 kHz stereo (navigation knob and icon). While directions speak, the app fades the music locally using the four settings levels (None / Light / Standard / Deep) and does not send the phone's ducking dB/ms values. Media audio and Voice assistant audio keep the 1.0.33 path: navigation source 21 as guidance application 38, `RG Output` at 16 kHz mono. If Notice is refused twice, not answered within 500 ms, or the stream/session ends, prompts fall back into the media mix and the counter resets.
- **Audio stability fixes ported from upstream.** (1) All WaveOut sample buffers now use `alignas(64)` (upstream PR #49): the car's driver rejects misaligned `waveOutPrepareHeader` buffers with error 11, causing silence or partial playback. (2) Sound recovery (upstream PR #36): borrowed sounds are recorded in shared memory (shared area renamed `SensusCarPlayArea30`, `borrowed`), returned on restart, cancellation waits for the worker to finish (`Release`), `shared::hush()` clears sound/mic state at session boundaries; `add()` drops a stray half-sample when stereo stream alignment/channel count changes; silent streams over 20 s are no longer re-requested; output failures reset `soundError` and enter a 10 s rest or wait for a new stream/key event; `unduckAudio` stores `durationMs` and `session::endSession()` clears leftover duck state. (3) Output cleanup protection (upstream PR #41, not yet in upstream main): `outputBlocked`/`outputError()`/`prepareOutput()`/`closeOutput()` only reset/unprepare prepared buffers and only reset when something was written; any cleanup failure locks the output until restart (`soundError=3`) instead of reusing static headers/buffers still held by the driver, and partial prepare failures are cleaned up by the prepared count. These address code-level causes of crackling, popping, dropouts, silence and the continuous buzzing/freeze reported upstream; in-car confirmation is still required.
- **Disconnect handling and Home/tile behaviour (from `b7f4acf`).** Wired disconnect is detected after about 2.2 s of silence (5 s wireless); the app publishes the disconnected state before exiting, bounds cleanup to 3 s, waits on the old instance mutex at start, rebuilds the receiver on host reconnect with debounce, keeps Home/Settings full screen, shows the status card in the car's minimized tile, handles the car icon/back-to-CarPlay full-screen request, and shows "disconnected, reconnect" when the phone drops.
- **Tests.** Host tests under WSL clang++ with ASan/UBSan pass except the pre-existing timing-flaky `bluetooth` case (it also fails on the untouched baseline); `tests/voice.cpp` now covers `voice cleanup` (seven mocked cleanup-failure cases), `voice nav`, `voice notice`, `voice media` and `voice lent` (three routes, plain Notice + `RG Output2`, source-21 `RG Output`, four ducking levels and fallbacks). `preview.py --test` and `tests/qml51.py` pass with Qt 6; the new three-option settings page was verified with preview screenshots. **Not tested in a car yet**; confirm independent volume, knob icons and whether crackling is gone.
- Includes every 1.0.33-beta-cn change (IPI endpoint and navigation source 21 confirmation for directions, 1.0.32 display path work, settings page, live tile, driver display settings) and the VBF/Homebrew notes for this test build.
- App version `78` / `1.0.34-beta-cn`; `31667039` software version letter `DO`; no new cold-start package.

## 1.0.33-beta-cn — Fix: directions not heard and the volume knob showing Voice Assistant

**Test build, not in the Homebrew repository or on GitHub Releases yet.** Field report on 1.0.32: direction prompts were still silent, and the volume knob showed the Voice Assistant channel instead of the navigation one.

- **Root cause.** Since 1.0.31 the app asks the car for navigation source 21 as guidance application 38 (`GetSoundOutStatusWithMute(38, 1, 0, 21, 0)`) before writing a prompt to "RG Output", but it never listened for the car's answer: the HMI reply event (kind 21, result 0) is what actually hands source 21 over, and the older working code logged it as `source 21 is ours (0)`. The 1.0.32 log shows `ask` returning 0 and "RG Output" opening, never the confirmation, so the prompts went to an output that was not ours (silent), and the source stayed owned by another application, which the car shows as the Voice Assistant channel.
- **Fix.** `navsource` in `src/voice.h` now ports the complete IPI endpoint from the working 1.0.22-era code: an event-dispatch thread, an `IPI_Navi` connection, and an `IPI_HMIReplyEventReceiver` whose `on_sound_out` reads the event's kind and result and acknowledges it. After asking for source 21 the app waits up to 800 ms for the confirmation: only a confirmed `0` lets the prompt be written to "RG Output" (16 kHz mono, navigation volume knob). A refusal or no answer closes that output and mixes the prompt into our own media stream instead, and the app does not ask again for 30 seconds. Source 21 is still released with `GetSoundOutStatus(38, 0, 0, 21)` after the prompt; the CarPlay 0x23 identity is never used, the media path ("Compress Audio Output") and the Voice Assistant path ("Voice Output") are untouched, and no software navigation gain is applied. If the IPI endpoint cannot be created (another endpoint already owns the port, or the library does not match the IHU 3.2 layout that was read), nothing is touched and the prompts stay in our own mix. A leftover `data\nav.try` from an interrupted start-up keeps "RG Output" off for that run; choosing an audio channel in the settings clears the marker and retries once.
- Host tests: `tests/voice.cpp` `voice-nav` gained four outcome cases (confirmed grant uses "RG Output"; no answer within 800 ms falls back to the mix; the 30 s cooldown does not ask again; a refusal falls back at once) and all host tests pass under ASan/UBSan.
- Includes every 1.0.32-beta-cn change (display path work, live tile fix, settings page, driver display options, second visual pass).
- App version `77` / `1.0.33-beta-cn`; `31667039` software version letter `DN`; no new cold-start package.

## 1.0.32-beta-cn — Test build: display path work for the low frame rate

**Test build, not in the Homebrew repository or on GitHub Releases yet.** Car logs show the phone delivering about 40+ frames per second while only 15–20 frames per second are drawn: the bottleneck is the Qt Quick / GL display path, not decoding or the phone. This build reduces that path's per-frame overhead.

- Full-screen video now hides the Home/Settings page behind it and the waiting text is shown only when there is no picture; QML `set()`/`setStr()` skip property writes that do not change, GL uniform locations are cached, the tile uploads only its visible 504/252 rows, and video frames get their own 8 ms precise timer while HMI polling stays at 20 ms.
- The FPS badge log now reads `[host] shown frames: N fps, phone X/s, decoded Y/s, dropped Z/s, queue lost L, paint M ms`; the experimental badge switch (engineering mode, probe 29, `data/fps-badge`, off by default) is unchanged.
- Includes every 1.0.31-beta-cn change (cold-start and navigation-sound fixes, four ducking levels, FPS badge, driver display settings, half-screen touch).
- App version `76` / `1.0.32-beta-cn`; `31667039` software version letter `DM`; no new cold-start package.

## 1.0.31-beta-cn — Fix: cold-start silence and directions that could not be heard

**Test build, not in the Homebrew repository or on GitHub Releases yet.** Two field reports from the 1.0.30 test build are fixed.

- **No sound right after start.** The route thread could consume the first play event while the radio's source was not known yet (`quiet::source == 0`); it then never asked for CarPlay, and `mediaReady()` gave up at once when `routed` was still unset. The play event now stays pending until the source is known, and the music waits for CarPlay instead of falling to the directions/short-sound output. If the source is already known to be one we cannot ask for (the driver chose the radio), music still falls back immediately instead of waiting 2 s.
- **Directions ducked the music but were not heard.** Directions were written to `RG Output` without owning the car's navigation source, so the output stayed silent while our own ducking still lowered the music. They now stay on `RG Output` while music remains on `Compress Audio Output`; before writing, the app briefly asks the car for navigation source 21 as the guidance application 38 (`GetSoundOutStatusWithMute(38, 1, 0, 21, 0)`) and gives it back after the prompt, exactly like the radio's own navigation path. It never claims source 21 as CarPlay (0x23), so CarPlay's media ownership is not disturbed; no Notice is requested and `RG Output2` is not used. `RG Output` is opened at 16 kHz mono (the format of that navigation channel), and the mono prompt is taken from the two-channel mix with a clipped average. The car's navigation volume and icon stay in charge; no software navigation gain is used. If `RG Output` cannot be opened or written, or the guidance source is refused, the directions fall back into our media mix. Music is lowered only while directions content is present and returns about 0.4 s after the last content.
- Host tests: new cold-start cases in `tests/route.cpp` (a play with unknown source still asks for CarPlay once the source is known) and `tests/voice.cpp` (`voice media`: start with unknown source / `routed=0`, then route to CarPlay, music ends on the media output). `voice-nav` checks that each prompt asks for navigation source 21 as application 38 and gives it back, uses `RG Output` at 16 kHz mono, opens no `RG Output2` and asks no Notice of CarPlay, that a refused source writes nothing to `RG Output` and falls back to the mix, and that ducking follows directions content and recovers on its own.
- **FPS badge (experimental)**: the engineering page gains a `帧率角标（实验性）` switch (probe 29, persisted as `data/fps-badge`, off by default). When on, a semi-transparent `NN fps` badge is drawn in the top-right corner of the CarPlay picture; the rate is measured from pictures actually drawn each second and logged as `[host] shown frames: N fps` while the badge is on.
- **Driver display settings (upstream `driver-display-options`)**: the settings page is rebuilt into General / Driver display / Test tabs. Driver display choices cover what is shown (map + directions / map only / directions), direction position (auto / left / right / top; available for map + directions and directions, not map only), resolution (640 × 480 / 720 × 540 / 800 × 600, scaled back to the 640 × 480 output), map zoom (−5 to +5, both the 11-dot scale — dots are clickable — and the − / text / + buttons; applied in steps after about 6 s, Waze ignores it) and arrival time. Settings are saved in `data/map-view`; the old `nav-card-off` / `eta-off` flags are migrated on read. Changing an option while connected asks the phone for the driver display again (if the picture does not change, reconnect once). The General tab also keeps the two CarPlay audio routes and the four ducking levels; **Reset to defaults** sits at the bottom beside the note; the Test tab keeps the engineering page functions (CarLife AOA, wireless test, logs/storage); option labels fit narrow buttons with `Text.HorizontalFit` / `minimumPixelSize: 14`.
- **Half-screen CarPlay touch**: the open tile's live picture now receives touches and maps them onto its 504-line picture, so scrolling CarPlay no longer turns the car's own pages; the top 107 lines still stay with the radio. The tile card without a live picture still opens full screen on touch.
- Includes every 1.0.30-beta-cn change (tile title bar, half-screen 748×504 CarPlay, device name, adjustable ducking).
- App version `75` / `1.0.31-beta-cn`; `31667039` software version letter `DL`; no new cold-start package.

## 1.0.30-beta-cn — Test build: tile title bar, half-screen CarPlay height and device name

**Test build, not in the Homebrew repository or on GitHub Releases yet.** The open tile's title bar now takes only the top 72 lines like the car's own tile titles: a small 44 px icon and the device name on one line, with no second title line or subtitle. The live CarPlay picture in the tile is 748×504 (was 397 lines), the same 1:1 width as full screen, so the phone keeps its 2× UI scale instead of dropping to 1.65; touches map to the 504 picture lines only and the title lines stay with the radio. The big icon and title are drawn only on the collapsed tile; the open tile and full screen clear them.

- The title shows the connected phone's name from the AirPlay SETUP `name` key (UTF-8/UTF-16BE), falling back to `CarPlay+`; the collapsed tile's title prefers the playing song (the receiver has no song source yet, so it falls back to the phone name / `CarPlay+`).
- Includes every 1.0.29-beta-cn change (car navigation output, CarLife handshake, live tile, UI).
- Host tests updated: `tests/phone.py` (view area 748×504 with a 107-line safe area, SETUP name not logged), `tests/paint.py`, `tests/decoder.cpp`, `preview.py` (one-line tile title, picture at y=272 height 504); the `tests/run.sh` scenarios pass.
- App version `73` / `1.0.30-beta-cn`; `31667039` software version letter `DJ`; no new cold-start package.

## 1.0.29-beta-cn — Test build: directions on the car's own navigation output

**Test build, not in the Homebrew repository or on GitHub Releases yet.** Redo navigation audio (issue #28): music stays on `Compress Audio Output` (media knob and media icon), and directions no longer ask for Notice `0x13` nor write `RG Output2`. They go straight to the car's own directions output `RG Output` (navigation knob and navigation icon), and only the music is ducked while directions are heard. The music comes back about 0.4 s after the last directions content, no longer waiting for navigation to end or the phone's `duckAudio` window to expire. If `RG Output` is missing or fails, directions fall back into the media stream.

- The settings page sound output has only Media audio and Voice assistant audio; the software navigation volume slider and the music Old way button are gone; `RouteNav` is treated as `RouteMedia`; old `data/audio-nav` and `data/music-old` are removed at start.
- Host tests: `voice-nav` rewritten for the car navigation output, no Notice and no `RG Output2`; `voice` checks that only directions content ducks the music and that it comes back while the directions stream is still open.
- Includes every 1.0.28-beta-cn change (CarLife USB handshake, live CarPlay tile, UI).
- App version `72` / `1.0.29-beta-cn`; `31667039` software version letter `DI`; no new cold-start package.

## 1.0.28-beta-cn — Fix: CarLife USB handshake after the AOA switch

**Test build.** The 1.0.26/1.0.27 car logs show the phone did switch to AOA accessory mode (`REGISTER` ok, re-enumerated `18d1:4e11`) but the CarLife app never answered: the `VERSION_REQ` `WriteFile` timed out after 3 s (error 1460). This build follows the verified fython/wheelplay USB path.

- AOA accessory identity is now `Baidu` / `CarLife` / `1.0.0` (the driver supplies the version), and the CarLife 8-byte outer header and inner message are sent as two separate Bulk OUT transfers, as in the verified phone path.
- An independent `ReadFile` thread keeps a read pending during handshake writes; if the phone answers the 4.1 handshake with an explicit rejection (result 0), the probe automatically retries with the 3.0 plaintext handshake; `aoaprobe.txt` also records the accessory `DEVICE_INFO` bytes.
- Includes every 1.0.27-beta-cn change (live CarPlay tile, navigation-audio fix, CarLife probe).
- App version `71` / `1.0.28-beta-cn`; `31667039` software version letter `DH`; no new cold-start package. The online Homebrew catalogue (`spappstore.json` and `packages/`) is updated to this version.

## 1.0.27-beta-cn — Test build: the upstream live CarPlay tile

**Test build, not in the Homebrew repository or on GitHub Releases yet.** CarPlay can now show live inside the car's app tile; full screen stays as before.

- Ports upstream 1.0.18-beta's Live CarPlay tile (commits `7c4ef1e`, `721e25a`, `9bcdd52`, `4e5a14d`, `2b4604f`): the picture follows the open tile and full screen, the tile gets the title strip with our icon and `CarPlay+`, the tile picture is 912×856, and the main decoder keeps running while the tile is resized.
- Includes every 1.0.26-beta-cn change (CarLife USB probe, still experimental, untested in a car) and the 1.0.25-beta-cn-fix UI (Home / Settings tabs, settings page, light/dark/auto theme).
- CarLife handshake fix from the first in-car log: the opening VERSION_REQ was sent as soon as the phone switched to accessory mode and timed out after 3 s; writes are now sent as one contiguous frame and retried for up to 20 s during the handshake (4 s later), with error/wrote/elapsed diagnostic lines in `aoaprobe.txt`.
- Merges `fix/nav-audio-channel`: choosing the car's navigation audio keeps our music on the media output (`Compress Audio Output`) so the media volume stays independently adjustable, while navigation prompts ask for Notice `0x13` and play on `RG Output2` at the car navigation level; if that is refused, prompts fall back into the media stream. Calls, voice assistant and microphone paths are unchanged; new host test `voice-nav`.
- App version `70` / `1.0.27-beta-cn`; `31667039` software version letter `DG`; no new cold-start package.

## 1.0.26-beta-cn — Experimental: CarLife over USB for Android phones

**Experimental build. The CarLife path has not been tested in a car yet.** The CarPlay behaviour is unchanged from 1.0.25-beta-cn-fix.

- The engineering page now has two Android phone USB tests that use the car's own `aoap.dll` (`AOA1:`) to put the phone into USB accessory mode (the same idea as SensusAndroidAutoPlus):
  - **AOA probe** is the existing passive listener (it records raw data to `aoaprobe.txt`).
  - **CarLife probe** speaks the CarLife USB protocol after switching to accessory mode: outer frames, the CarLife 4.1 handshake with an RSA-2048 seed and AES-128/256-ECB, the 3.0 plaintext handshake, touch/key/heartbeat packet builders, and media decryption. Logs go to `data/aoaprobe.txt` and the usual report.
- The protocol implementation lives in `src/carlife.h` (BearSSL) and is covered by `tests/carlife.cpp`; the PC-side stage-0 reference remains `tools/carlife_probe/probe_carlife_usb.py`. The in-car version still needs a real Android phone (CarWith in CarLife-compatible mode or Baidu CarLife) to validate the handshake.
- Keeps every 1.0.25-beta-cn-fix change: the Chinese font-box fix (no `font.family` in QML), the modern minimal Apple-like UI with Home / Settings tabs, and the settings page (instrument navigation card block, ETA, CarPlay sound output, Light / Dark / Auto theme).
- App version `69` / `1.0.26-beta-cn`; `31667039` software version letter `DF`; no new cold-start package. Log upload over the network is not included yet.

## 1.0.25-beta-cn-fix — Fix: Chinese UI text rendered as boxes in 1.0.25

Fixes the regression in 1.0.25 where all Chinese UI text showed as boxes (□) on the car unit. The 1.0.25 redesign had set `font.family: "Microsoft YaHei"` on the QML text items; Windows CE on the IHU has no such font, and only the system default font has Chinese glyphs. The font family is now left unset again, exactly as in the working 1.0.24 build, and the contributor guide now forbids setting `font.family` in QML.

- Contains every 1.0.25 change: modern, minimal Apple-like UI with a top **Home / Settings** tab switch; the settings page (openable before iPhone connection and from CarPlay after returning to the app via the CarPlay+ home icon); instrument display options (navigation card block, ETA); CarPlay sound output (car navigation audio / media audio (default) / voice assistant audio); appearance Light / Dark / Auto (Auto follows the car headlights via `AppSettingLib` `GetNightMode`; Dark is the default).
- Keeps the 1.0.24 live logs / MTP log export and the 1.0.23 navigation/ducking behaviour.
- App version `68` / `1.0.25-beta-cn-fix`; `31667039` software version letter `DE`; no new cold-start package. Log upload over the network is not included yet.

## 1.0.25-beta-cn — Settings page, light/dark themes and a modern UI

Adds a settings page and a refreshed, minimal interface; keeps the 1.0.24 live logs and the 1.0.23 navigation/ducking behaviour.

- The UI now has a top **Home / Settings** tab switch and a modern, Apple-like look. Settings can be opened before an iPhone is connected, and from CarPlay the CarPlay+ home icon returns to the app's main screen where Settings is available.
- New settings, all persisted on the unit and kept when clearing data:
  - Instrument display: navigation card block on/off; remaining arrival time (ETA) on the map on/off.
  - CarPlay sound output: the car's navigation audio path (`RG Output`), media audio (default) or the voice assistant path (`Voice Output`).
  - Appearance: Light, Dark, or Auto. Auto follows the car headlights through `AppSettingLib` `GetNightMode` (lights on -> dark, lights off -> light). Dark is the default.
- Defaults match the previous behaviour (navigation card on, ETA on, media audio, dark theme). Changes take effect on the next audio playback; instrument display options re-request the cluster UI immediately when connected.
- App version `67` / `1.0.25-beta-cn`; `31667039` software version letter `DD`; no new cold-start package. Log upload over the network is not included yet.

## 1.0.24-beta-cn-logtest — Test build: on-screen live logs and log export to MTP phones

**Test build for log capture (`-logtest` suffix). Do not update if you are a general user.** It keeps the 1.0.23 navigation/ducking and Siri long-press behaviour and changes only diagnostics and log export.

- Engineering page gains **实时日志 ›**: a dedicated log page fed by a 4 KB in-memory ring driven by the SDK's `ihu_log_also` callback (every line written to `view.log`, including `[aoa]`, `[host]` and `[car]`), auto-scrolled to the newest line, with a large save button and live storage status. The bottom action buttons stay reachable.
- Log export now writes the report files (`view.log`, `aoaprobe.txt`, `odbiornik.txt` and others, timestamped) into `SensusCarPlay\` on **every** writable `\UH<digits>` target, not only the first one. A phone in MTP ("File transfer") mode mounted as `\UHxx` therefore gets the logs directly in its own storage, without a USB stick.
- If an AOA probe ends while the phone is still in accessory mode (MTP not mounted yet), export is retried once after 10 seconds so logs land on the phone after it returns to MTP. The save button also shows a clear message when no writable storage exists instead of doing nothing silently.
- Unchanged safety contract: `stick::run()` and `stick::folder` keep their original behaviour, so copying screen libraries/binaries (`复制屏幕程序`) never writes into a phone by mistake. AOA probing itself is unchanged and still passive: it switches accessory mode and listens, it does **not** start CarLife or make CarWith project.
- Also fixes the copyright line overlapping the bottom button row on the engineering page.
- App version `66` / `1.0.24-beta-cn-logtest`; `31667039` software version letter `DC`; no new cold-start package. The online Homebrew catalogue on `main` (`spappstore.json` and `packages/`) intentionally stays at `1.0.23-beta-cn` so Homebrew does not offer this test build to general users. Log upload over the network is not included yet.

## 1.0.23-beta-cn — Test build: navigation prompts via the car's own notice; custom directions-source switch removed

**Test version.** Removes the experimental car directions-source implementation and ports the complete navigation/ducking approach from upstream PR #29.

- The custom **原车导航音** engineering switch, `src/guide.h` and the `data\guide-off` / `data\guide.try` files are gone. On the test car the 1.0.22 build left the overall volume very low and the media volume knob ineffective after navigation prompts; that implementation held the car's own navigation source (information source 21) and gave it back afterwards, disturbing the volume state.
- The phone's `duckAudio` / `unduckAudio` commands (with `durationMs` and `volume`) are now parsed. While our own music output plays, it is lowered and restored as the phone asks. While the car plays its own source (radio and so on), a prompt is played as a notice to the car (`GetSoundOutStatus` kind `0x13` with milliseconds and decibels) on `RG Output2`, so the car handles ducking and keeps its volume control working. If the car refuses the notice twice, the second-output fallback is used.
- Directions still use 44.1 kHz (from 1.0.21); calls, the microphone and the assistant keep their paths. The `[guide]` log lines are gone; `[voice]` / `[lent]` lines describe prompts and ducking.
- The steering wheel assistant button now wakes Siri on the connected iPhone through CarPlay `requestSiri`: holding it about 800 ms sends `siriAction=2`, releasing sends `siriAction=3`; a short press stays with the car's own Bluetooth assistant. First time in a car, not yet car-tested; logs are `[wheel] assistant` and `[events] requestSiri`.
- App version `65` / `1.0.23-beta-cn`; `31667039` software version letter `DB`; no new cold-start package. Log upload over the network is not included yet.

## 1.0.22-beta-cn — Test build: fuel readings fixed, instant fuel instead of unreliable speed

**Test version.** The car card now shows average and instant fuel from `AppSettingLib`; the jumping average-speed tile is replaced by instant fuel.

- Fuel: average and instant consumption now come from `AppSettingLib.dll!APS_UserDataSetting` (0.1 L/100km, converted to the car's fuel unit). On the 1.0.21 test car the trip-computer fuel field was zero, so the card showed "—". If `AppSettingLib` has no reading, the card falls back to `QtVictoriaIF.dll`.
- The car gives no present road speed; `QtVictoriaIF`'s average speed jumped between 4 and 200+ km/h on the test car (1.0.21). The third tile now shows instant fuel instead; the raw average speed is only written to `view.log`.
- `view.log` gains `[car]` diagnostic lines (when raw values/units or shown values change) for further field diagnosis.
- App version `63` / `1.0.22-beta-cn`; `31667039` software version letter `CZ`; no new cold-start package.
- Includes the 1.0.21 changes (music ducking under navigation, directions at 44.1 kHz). Log upload over the network is not included yet.

## 1.0.21-beta-cn — Test build: music ducks under navigation, clearer directions

**Test version.** Music now drops in volume while navigation speaks and comes back afterwards, without stopping.

- While navigation directions play on the car's own directions output (`RG Output`), the main music output is lowered (to level 90, about -9 dB) and keeps playing; after the prompt ends the level ramps back up. An open but silent navigation stream never lowers the music. Calls and the voice assistant keep their old paths.
- The directions stream (`101`) now offers 44.1 kHz only (it offered 8 kHz through 44.1 kHz before and the iPhone chose the lowest, sounding like a telephone). This is the clarity change from upstream PR #29 / issue #16; the prompt is still resampled to 16 kHz mono for `RG Output`.
- App version `62` / `1.0.21-beta-cn`; `31667039` software version letter `CY`; no new cold-start package.
- Log upload over the network is not included yet.

## 1.0.20-beta-cn — Test build: music and directions together

**Test version.** Fixes the sound going silent when navigation is opened while music plays.

- Since 1.0.19 the navigation stream took the single sound thread, so opening navigation (which opens the directions stream, often with silence) stopped music for as long as the stream stayed open. Directions now play on their own thread and their own output (`RG Output`) while music keeps playing on its output, the way the radio's own CarPlay keeps the two apart.
- The directions channel is taken only when the stream really carries sound, and is given back after 1.5 s of silence or 0.6 s without data, so an open but silent navigation stream no longer holds it or stops music.
- The switch **原车导航音：开/关** and the `[guide]` log lines are unchanged; failures still fall back to the old path.
- App version `61` / `1.0.20-beta-cn`; `31667039` software version letter `CX`; no new cold-start package.
- Log upload over the network is not included yet.

## 1.0.19-beta-cn • Test build: the car's own directions channel

**Test version.** Spoken navigation prompts can now use the car's own source for directions (information source 21, wave output `RG Output`, 16 kHz mono) with the car's navigation volume, the way the radio's own CarPlay plays them, instead of the assistant channel. Speech recognition answers also go there while the source is available. Calls, the microphone and everything else keep the old path.

- The switch **原车导航声道** (engineering page: tap the version number five times) is **on by default** in this test build. Turning it off returns to the old way immediately and is remembered in `data\guide-off`.
- If the car's library is not the expected one (IHU 3.2 `IPILib.dll`) or the car refuses the source, prompts fall back to the old way. Attempts, the car's answers and fallbacks are written to `view.log` on lines starting with `[guide]`; use **保存日志到 U 盘** to save the report.
- While a prompt plays on the directions channel, music on the main stream pauses and resumes afterwards. A start that ends with the app closing is marked and not tried again until the switch is turned off and on.
- App version `60` / `1.0.19-beta-cn`; `31667039` software version letter `CW`; no new cold-start package.
- Log upload over the network is not included yet.

## 1.0.17-beta • 更清晰的导航播报，更柔和的音乐

- **导航语音更清晰。** 之前 iPhone 用“电话音质”（8 kHz）发送导航语音，因为它会选择所有可选格式里最低的那个；现在只提供 44.1 kHz，与车机自带 CarPlay 的做法一致。
- **iPhone 的音乐在有人说话期间被压低**，说话结束后立即恢复；此前还会多维持约两秒的低音量。
- **收音机或其他车机音源播放时**，导航播报改为按车机自带 CarPlay 的方式申请车机声音，并把 iPhone 请求的音量压低幅度（dB）一并传入，因此车机是压低而不是静音；如果车机不允许，应用会回退到原来的方式。

## 1.0.16-beta • 整理触摸与无线测试

- **地图双指在车上可用。** 手机断开时仍按在屏幕上的手指，不会再被带到下一次连接。
- **无线测试不再切换车机上网源。** 实车测试表明这样做没有帮助：切换后收音机连热点都连不上。如果 1.0.14 或 1.0.15 的测试中途被打断，下次启动会自动把车机切回自带的 SIM。
- 无线测试的报告不再把同一个错误重复记录几百次。
- 无线 CarPlay 目前仍不可用：iPhone 会加入车机热点，但从那里连不到收音机（接收器）。

## 1.0.15-beta • The app opens again

**1.0.14 does not open in the car: please update.** Its screen used something that the car's Qt 5.1 does not have. The car then waited for the app and did not open others, such as Homebrew, either. If that happened: hold the button below the centre screen until the radio restarts, then open Homebrew first and update.

- The app opens again, with two fingers on the map as described for 1.0.14.
- If the screen of the app cannot be loaded, a plain one with a message is shown, so that the car does not go on waiting.
- **With a USB stick plugged in, the reports are written to it from the start**, in the folder `SensusCarPlay`, as well as in the car. Reports of the same name from before are replaced. Without a stick nothing changes.
- Each version is now checked against what Qt 5.1 has before it is released.

## 1.0.14-beta • Two fingers on the map, and a try at wireless

CarPlay over the cable works as in 1.0.13.

- **Two fingers on the centre screen** are now passed on to the phone, so the map can be zoomed and turned the way it is in a factory CarPlay. One finger works as before.
- **Wireless test** now also, once the phone is there over Bluetooth, asks the car's connectivity module to take its internet from the radio for the length of the test, in case that is what lets the phone reach the radio through the hotspot. It is put back to the car's own SIM when the test ends, and the next start puts it back too, should the test be cut short. The car may be without its own internet while the test runs.
- The report of that test now says whether the car really changed the source, what the radio's routes and network counters are before, during and after it, and what kind of address knocks at the receiver. These are only read; whole addresses are not in the report.

## 1.0.13-beta • Readings for wireless CarPlay and for two fingers on the map

CarPlay over the cable works as in 1.0.12. This version only collects what is needed for the next steps.

- **Copy programs to USB** (Settings, **Test**) now copies the radio's programs that talk to the car's connectivity module, which makes the Wi-Fi hotspot. It only reads them. The files belong to Volvo and may contain the name and password of your hotspot: do not publish them.
- **Wireless test** also reads three more values from the module. They may tell the hotspot's channel and where the car takes its internet from.
- The report says how many fingers the centre screen notices at once. Two fingers do not zoom the map yet.
- **Not tested in the car yet.**

## 1.0.12-beta • The car icon in CarPlay works

- The icon that iOS adds to the CarPlay screen now has the look and the name of SensusCarPlay, instead of an empty placeholder.
- Tapping it does what the car's Home button does: the home screen of the car opens with its tiles closed. The music and the map on the driver display go on.
- **Not tested in the car yet.** If the app does not recognise the Home button in your car's software, tapping the icon does nothing.

## 1.0.11-beta • No more "Loading" on the tile, new look

- New look of the connection screen, the small view and the settings, by KristupasTrr. The whole small view can now be tapped to open the full screen.
- The words “Loading…” no longer stay on the SensusCarPlay tile after you choose **Apple CarPlay** on the driver display while all tiles on the home screen are closed. In that case the music starts and you tap the tile to open CarPlay.
- 1.0.10 was tested in the car: choosing **Apple CarPlay** on the driver display brings the music and the running app back at once, without loading it again.
- **The change to the tile is not tested in the car yet.**

## 1.0.10-beta • The new way of choosing Apple CarPlay now takes effect

- 1.0.9 did not recognise the radio's list of sources, so everything still worked the old way: after choosing **Apple CarPlay** on the driver display the app was sometimes closed and loaded again, or an empty grey tile was left. Both the reading of the list and the reading of the choice are corrected.
- The app takes over **Apple CarPlay** only after it has noticed a choice on the driver display at least once. **After the update, connect the iPhone and choose another source there first**, for example FM. This is needed only once.
- **Not tested in the car yet.**

## 1.0.9-beta • Choosing Apple CarPlay on the driver display keeps the app running

- Choosing **Apple CarPlay** on the driver display should now only start the iPhone's music and bring the running app to the full screen. Until now the radio closed the app and it had to load again, which took about 4 seconds.
- When you choose the radio or another source, the app keeps running in the background, with the map on the driver display.
- The empty grey tile after pressing Home should be gone. It came from the radio's own CarPlay, which is no longer opened.
- If the radio's list is not as expected, the app leaves it alone and everything works as in 1.0.8.
- **Not tested in the car yet.**

## 1.0.8-beta • Icon and name on the small view, the tile after choosing CarPlay from the home screen

- The small view now has a bar at the top with the app's icon and name. That area used to be black.
- If you had left CarPlay with the Home button and then chose **Apple CarPlay** on the driver display, the radio put its own empty CarPlay in place of our tile. The app now asks the radio to bring the SensusCarPlay tile back. Tap it to open CarPlay.
- **Not tested in the car yet.**

## 1.0.7-beta • Better sound for music

- Music now goes to the radio's output for media, the one the factory CarPlay uses. Until now it went to the output for directions and short sounds, probably the reason for the poor quality. Siri and calls are unchanged.
- If the radio refuses that output, the app goes back to the old way by itself. **If you hear no music at all**, disconnect the iPhone, open the settings, choose **Test** and tap **Music output**, so that it says “old way”. Then connect the iPhone again.
- The media tile no longer stays at “Loading…” after you choose **Apple CarPlay** on the driver display. This was a mistake in 1.0.6.
- If you had left CarPlay with the Home button before choosing it on the driver display, its tile now stays as it is. Tap it to open CarPlay.
- **Tested in the car:** music sounds clearly better.

## 1.0.6-beta • Back to CarPlay after choosing it on the driver display

- After you chose **Apple CarPlay** on the driver display, the radio showed an empty tile with the phone's name instead of our window. The app now asks the radio to load the SensusCarPlay tile itself. If that does not work, it opens the window as before.
- The iPhone's music should no longer stop after the app is opened again.
- **Not tested in the car yet.**

## 1.0.5-beta • Start with the car (experimental)

The **Start with the car** switch in the settings works again. It is off by default. **It works in the car (tested with 1.0.6).**

1. Open the app, go to the settings and turn the switch on.
2. Turn the car off, lock it and wait a few minutes until the radio has shut down completely. Then start the car and wait about 2 minutes.
3. Open the app. This has to succeed **once** before autostart is turned on permanently.
4. The next time you start the car, connect the iPhone after about 2 minutes. CarPlay should open by itself.

**If the app does not open** (the spinner keeps turning forever):
- Restart the radio. Autostart turns itself off for the next start until the app's window has opened at least once.
- After two failed starts the switch turns off for good.
- You can also insert a USB drive with a file named `SensusCarPlay-off.txt` (it can be empty). It turns autostart off within about 10 seconds and saves the reports to the USB drive. Then restart the radio and delete that file from the USB drive.

## 1.0.4-beta • Calls started right after connecting

- A call now waits until the car's Bluetooth has let go of the phone (usually about 1 s, at most 2.5 s after connecting). This only affects calls started immediately after the iPhone is connected. This change has not been tested in the car yet.

## 1.0.3-beta • New icon, sound stays after choosing CarPlay on the driver display

- A new, dark and calmer icon. Only the plus is in colour.
- After you choose CarPlay on the driver display, the app no longer closes its own window, because that made the sound disappear.
- An attempt to fix the bottom tile, which turns into an empty “iPhone” after that choice (not tested in the car yet). If it still changes, open the app from the app list.

## 1.0.2-beta • Apple CarPlay back in the source list

- “Apple CarPlay” could disappear completely from the media list on the driver display. The radio builds this list once and remembers it, so if it did so a moment too early, CarPlay never appeared. The app now makes the radio rebuild the list after the iPhone is connected and after it is disconnected.
- **Not tested in the car yet.**

## 1.0.1-beta • The app opens again, the tile after choosing CarPlay on the driver display

- **Important: in 1.0.0, turning on “Start with the car” prevented the app from opening after the car was restarted** (the radio showed a spinner forever). Starting with the car has been removed and the switch is inactive. Disconnect the iPhone, install this version and restart the radio.
- The small view has a **Full screen** button in the middle, with the connection status above it. The iPhone's picture is now shown only in full screen.
- Every time the iPhone is connected, the app asks for full screen, also when the radio has moved it back to a tile.
- After CarPlay was chosen on the driver display, the radio hid the app's window and left the factory CarPlay (“iPhone”) on the fourth tile, where it was empty. The app now returns to the screen by itself, and the tile gets the app's number back.
- The radio assigns numbers to apps itself. To let the app learn its own number, **open it once from the app list** with the phone connected and leave it on the screen for a few seconds.
- When the window has to be reopened, the sound disappears for a few seconds.
- The change is in the radio's memory. The radio saves the tile layout itself when it shuts down, just as it does after you tap an app's icon.
- **Not tested in the car yet, try it only while parked.**

## 1.0.0-beta • New screen

- When the app opens, there is a single **Connect** button in the middle. Disconnect the iPhone, tap the button, then connect the phone with a cable.
- The gear in the top right corner, visible when no phone is connected, opens the settings with two tabs: **Settings** and **Test**. **Test** holds the whole previous screen with the report and the buttons.
- **Do not turn on “Start with the car” in this version.** The app did not open after the car was restarted.

## 0.21.1-alpha • The “iPhone” tile opens our app

- After several source changes on the driver display, the factory CarPlay (“iPhone” with a logo) stayed on the bottom tile while our app kept running out of sight. Tapping that tile should now open our app. The sound may disappear for a moment.
- **Not tested in the car yet.**

## 0.21.0-alpha • Calls the way the factory CarPlay does them

- For calls, the iPhone is offered the same audio formats as by the factory CarPlay (8, 16 and 24 kHz). Previously it chose 32 kHz, which the radio's call output does not accept.
- Before a call, the microphone driver is switched to call mode with echo cancellation, and switched back afterwards.
- While CarPlay is in use, the radio is asked to release Bluetooth, and to restore it after the iPhone is disconnected. **If Bluetooth does not come back by itself, open the app again or turn it on in the radio's settings.**
- The map on the driver display reaches lower, almost to the thin line, and the directions are spaced away from the top edge.
- Tested in the car (V90CC, IHU 3.2): calls and the new map position work.

## 0.20.2-alpha • Choosing CarPlay on the driver display

- Working in the car: “Apple CarPlay” is in the source list and disappears after the phone is disconnected.
- After CarPlay was chosen on the driver display, the radio put its own CarPlay on the fourth tile and closed the app's window, and the sound with it. The app now asks the radio to open the window again. The connection to the iPhone and the map on the driver display are not interrupted.
- The text on the media tile is sent once more after such a choice.
- **Not tested in the car yet, try it only while parked.**

## 0.20.1-alpha • Steering wheel buttons

- Some presses of “next”, “previous” and “play/pause” were lost. The app now reads them more often and does not mistake the start of a new press for the end of the previous one.
- **Not tested in the car yet.**

## 0.20.0-alpha • Apple CarPlay in the source list (attempt)

- The radio adds “Apple CarPlay” to the source list only when its own CarPlay program answers that it has a phone. The app now sets that answer while the iPhone is connected and reverts it at the end.
- The change is only in the radio's memory. No file in the car is changed, and restarting the radio removes it.
- **Not tested in the car yet, try it only while parked.**

## 0.19.0-alpha • Source list on the driver display, another approach

- 0.18.0 in the car: the media tile shows “Media from Apple CarPlay”, but CarPlay is still missing from the source list on the driver display.
- The app sends three more of the factory CarPlay's events, including the one about media for the driver display.
- The **Get screen programs** button copies to a USB drive the two radio programs that draw the tiles and the source list, for analysis at home. It only reads them. These are Volvo's files: do not publish them.
- **Not tested in the car yet, try it only while parked.** If the screen goes dark while copying, remove the USB drive.

## 0.18.0-alpha • Tiles and source list, second approach

- In 0.17.0 the buttons worked in the car, but the text on the tiles and the source list did not change.
- The app now also sends the radio's screen the events the factory CarPlay uses to say: there is an iPhone, playing, paused, disconnected.
- **Not tested in the car yet, try it for the first time only while parked.** If the radio behaves strangely, tap **Stop** and disconnect the iPhone.

## 0.17.0-alpha • Buttons in the car and CarPlay in the source list

- The next, previous and play/pause buttons on the steering wheel and below the screen: when CarPlay is the source, the radio passes them only to the factory CarPlay. The app now reads them from there and passes them to the iPhone.
- After the iPhone connects, the app reports to the radio that CarPlay is running, as the factory one does. “Apple CarPlay” should appear in the source list, also on the driver display. Choosing it in the list on the driver display plays music from the iPhone.
- Source switching from 0.16.0 works in the car.
- **The buttons and the source list have not been tested in the car yet, try them for the first time only while parked.**

## 0.16.0-alpha • CarPlay is the radio's audio source

- When you play music from the iPhone, the app asks the radio to switch the source to “CarPlay”, as the factory CarPlay does. When you choose FM radio, the iPhone should stop.
- After the iPhone is disconnected, and after **Stop**, the app asks for the previous source to be restored.
- If the radio refuses, the method from 0.15.1 is used: the iPhone plays and FM is muted.
- After music is stopped in CarPlay, the radio does not come back by itself: choose it on the media tile. The factory CarPlay behaves the same way.
- The libraries from 0.15.3 were copied in the car without problems.
- **Not tested in the car yet, try it for the first time only while parked.** If the radio behaves strangely, tap **Stop** and choose a source on the radio.

## 0.15.3-alpha • More careful copying of the DiPO libraries

- **0.15.2 froze the radio** after **Get DiPO libraries** was tapped (seen in the car, cause not established). Do not use that button in 0.15.2.
- The app now reads the libraries only from the memory of the running `DiPO.exe`, loads nothing extra and does not look into other programs. It first saves the files in its own folder and then to the USB drive, slowly and at low priority. It stops by itself after 5 minutes.
- **Not tested in the car yet. Try it only while parked.** If the screen goes dark, remove the USB drive.

## 0.15.2-alpha • A button for copying the DiPO libraries

The factory CarPlay (`DiPO.exe`) shows “Media from Apple CarPlay” and “Phone from Apple CarPlay” on the tiles. Finding out how to do the same requires the libraries it uses.

- New **Get DiPO libraries** button: insert a USB drive, tap the button and wait for “Saved … of … DiPO libraries”. The iPhone is not needed. It may take a few minutes.
- The files go to the `SensusCarPlay` folder on the USB drive (`…-pamiec.bin`). The app only reads them and changes nothing in the radio. These are Volvo's files, do not publish them.
- **Stop** no longer saves the radio's libraries, unless the map did not work on the driver display.
- Sound works as in 0.15.1. **Not tested in the car yet.**

## 0.15.1-alpha • CarPlay music after the radio

In the car test of 0.15.0, CarPlay music did not come back after the radio had been turned on: the car refused to give the app audio. **The fixes have not been tested in the car yet.**

- After a refusal, the app asks the radio for audio the way the factory CarPlay does for short sounds. The radio should go quiet, and may play again after music is stopped in CarPlay.
- The app reads which source is playing. When you choose another one, it stops the music on the iPhone.
- **Stop** with a USB drive inserted also saves three of the radio's libraries (`-pamiec.bin` files) for analysis at home. These are Volvo's files, do not publish them.

## 0.15.0-alpha • Siri and call audio, music after the radio

A trial version. **It has not been tested in the car yet**; the results come from tests on a computer.

- **Calls and Siri:** the app asks the radio for audio with the same function as the factory CarPlay. The radio should mute whatever is playing and then resume it. Calls always work this way. Siri does so when something other than music from the iPhone is playing. If the radio refuses, the previous method is used.
- **Music after an interruption:** when another source takes over the audio, the iPhone is told that it is temporary. If the car gives the audio back within 30 seconds, the iPhone should resume the music by itself. After that time the driver starts the music, as with the factory CarPlay.
- **Reports:** those from the three previous runs are kept, so the next start does not erase the traces of an error.

## 0.14.2-alpha • No additional program

The app no longer starts a separate program to read the names of the Bluetooth functions. They are read at the end of **Wireless test**, if someone runs it. **This version has not been tested in the car yet.**

## 0.14.1-alpha • Full screen

It was reported that the app does not switch to full screen. Earlier logs show that the car sometimes loses that request, and the app repeated it only once. **The fixes have not been tested in the car yet.**

- The app asks for full screen up to 8 times, every 2 seconds. After you tap the tile, it starts asking again.
- If the car does not confirm that it has finished moving the app, the app no longer waits forever.
- The one-time reading of the Bluetooth function names no longer puts load on the radio while the app is opening.

The wireless CarPlay test works as in 0.14.0, described below.

## 0.14.0-alpha • The radio looks for the iPhone itself

An attempt at CarPlay without a cable. Until now the radio waited for the iPhone to make contact. Now it looks for the iPhone in the car's hotspot itself and sends it a connection request, as LIVI does. **This version has not been tested in the car yet**, and it is not known whether the car's hotspot will let the radio through to the phone. CarPlay over a cable works as in 0.13.0.

1. Leave the car on the internet connection from its own SIM card. Personal Hotspot on the iPhone is not needed.
2. Turn on the car's Wi-Fi hotspot and connect the iPhone to it.
3. Disconnect the cable, open the app and tap **Wireless test**. Then turn Bluetooth off and on on the iPhone.
4. Unlock the iPhone and wait 3 minutes. Tap **Stop test**, then **Save to USB**.

The app shows whether anything in the hotspot answers the radio, whether it found the iPhone and whether the iPhone agreed to connect.

## 0.13.0-alpha • CarPlay back at the bottom

In 0.12.0 sound after reconnecting and the buttons **worked in the car**, but the app moved to the media section. It now returns to the bottom of the home screen, like the factory CarPlay, and the radio stays in the media section. **This version has not been tested in the car yet.** It is not known whether the car will provide audio and buttons at the bottom the way it does in the media section. If it does not, you can go back to 0.12.1 in Homebrew.

- When the car refuses audio, the app asks for it again sooner than before.
- **Preparation for calls:** when connecting, the iPhone asks the car to disconnect Bluetooth. The app does not do that yet. On its first run it saves the names of the radio's Bluetooth functions, without running them, in order to find the right one.
- **SensusCarPlay Tile** is no longer needed and is removed from the repository. Remove it in Homebrew.

## 0.12.0-alpha • Sound after reconnecting, and buttons

This concerns CarPlay over a cable. **This version has not been tested in the car yet.**

- **Sound:** once audio had been given up to another source, the car refused it to the app until the app was restarted. The app is now registered in the car as a media app, like the radio, and after a refusal it asks for audio again in several ways.
- **The play, next and previous track buttons** reach the iPhone when CarPlay owns the audio. It is not yet known whether the car also passes on the steering wheel buttons this way.

After the update, the app may appear where the media apps are. The method of receiving the buttons comes from SensusAndroidAutoPlus (aaayd, GPL-3.0). The attempts at CarPlay without a cable are on hold for now.

## 0.11.1-alpha • The route from the hotspot to the radio

In the car, the iPhone **reported that it was ready for CarPlay without a cable**, but we gave it the wrong address and it did not reach the radio. A measurement with a computer showed that the car's hotspot lets traffic through to the radio only when the car has internet over Bluetooth. The app now waits for that connection before inviting the iPhone, and when the address changes it invites it again immediately. **This version has not been tested in the car yet.**

1. While parked, turn on **Personal Hotspot** on the iPhone and, in the car, choose internet **over Bluetooth** from that iPhone.
2. Turn on the car's Wi-Fi hotspot and connect the iPhone to it.
3. Disconnect the cable, open the app and tap **Wireless test**.
4. In the iPhone's Settings, disconnect the car in Bluetooth and connect it again. When it asks about CarPlay, agree.
5. Check that internet over Bluetooth has come back. If not, turn it on in the car once more.
6. Finally tap **Stop test**, then **Save to USB**.

## 0.11.0-alpha • An attempt at CarPlay without a cable

The Bluetooth test succeeded completely in the car: the iPhone accepted the car and asked for Wi-Fi. The **Wireless test** button now goes all the way: it gives the iPhone the car's hotspot and the address of our receiver. If the iPhone reaches it, CarPlay starts without a cable, with picture, sound and the map on the driver display. **This version has not been tested in the car yet.** It is not known whether the car's hotspot will let the iPhone through to the radio. CarPlay over a cable works as before.

1. While parked, turn on the Wi-Fi hotspot in the car's settings and connect the iPhone to it, manually this one time.
2. Disconnect the cable, open the app and tap **Wireless test**.
3. Turn Bluetooth off and on in the iPhone's Settings. If nothing happens for a minute, remove the car from the Bluetooth list and pair it again.
4. When the iPhone asks about CarPlay, agree.
5. Finally tap **Stop test**, then **Save to USB**.

If the hotspot is off, the app turns it on and **leaves it on**. The car is then not connected to another Wi-Fi network. Only the iPhone receives the hotspot's name and password; they are not in the report. The method of reading the hotspot comes from SensusAndroidAutoPlus (aaayd, GPL-3.0).

## 0.10.1-alpha • Fix for the Bluetooth test

In a car with IHU 3.2, **the iPhone opened our service and accepted us as a car with wireless CarPlay**. The test stopped at sending the certificate of the Apple chip, because the radio did not accept such a large piece of data. The data now goes in smaller parts. The test itself runs as in 0.10.0, and if the iPhone goes silent it ends after 45 seconds. This fix has not been tested in the car yet.

## 0.10.0-alpha • Bluetooth test

The new **Bluetooth test** button checks whether the iPhone would agree to CarPlay without a cable. **This is only a test: there is no wireless CarPlay yet.** CarPlay over a cable works as in 0.9.0.

1. While parked, disconnect the iPhone from the cable, open the app and tap **Bluetooth test**.
2. When the app asks for it, remove the car from the Bluetooth list on the iPhone and pair it again. You have 5 minutes, and you can leave the app during that time.
3. After the result, tap **Save to USB**. `bluetooth.txt` is also saved to the USB drive, without names or addresses.

For the duration of the test, the app adds two services to the car's Bluetooth and removes them at the end. It does not change the car's services, settings or files. The method comes from SensusAndroidAutoPlus (aaayd, GPL-3.0). The iPhone may show a CarPlay error during the test, because nothing answers its request for Wi-Fi. If Bluetooth behaves strangely after the test, restart the radio.

## 0.9.0-alpha • One kind of content on the driver display

- The driver display always shows what 0.8.0 called **iPhone's choice**. In Apple Maps and Google Maps this shows the map together with route information (tested in the car).
- All buttons are gone from the tile: the choice of content as well as **+** and **−**. Only the CarPlay preview remains, and tapping it opens full screen.
- The app is in English.
- It was also confirmed in the car that suppressing the error message, added in 0.8.1, works.

## 0.8.1-alpha • No CarPlay error message

- While the iPhone is connected to this app, the factory CarPlay skips its own errors, so it should not show the “Apple CarPlay connection error” message. After the app is stopped or the iPhone is disconnected, it reports them again.
- This works only with the version of the factory program that was checked. The change is in memory, disappears when the radio is restarted, and does not touch Volvo's files.

## 0.8.0-alpha • Route information on the driver display

- On the home screen tile, next to the CarPlay preview, you choose what the driver display shows: **Map**, **Map and time** (with the arrival time), **iPhone's choice** or **Turn only**. The change works during a connection and is remembered.
- The **+** and **−** buttons on the other side of the preview zoom the map on the driver display in and out.
- Everything is drawn by the iPhone and applies to Apple Maps. What it shows with other navigation apps has to be checked in the car.

## 0.7.1-alpha • Microphone in ChatGPT and calls

- **ChatGPT:** with its audio format (44.1 kHz), the microphone packets were too large for one network frame. They are now smaller.
- **Phone calls:** when the microphone is silent for a second and a half, the app asks the radio for it in a different way.
- **Home screen:** the tile shows the live CarPlay preview again, and tapping it opens full screen. The attempt to collapse the tile automatically did not work and was removed.

## 0.7.0-alpha • Map without flicker

- **Driver display:** the map has its own memory, and the display reads that instead of the factory map. The navigation keeps drawing into its own memory, which is then not visible. This method comes from [SensusAndroidAutoPlus](https://github.com/aaayd/SensusAndroidAutoPlus) (aaayd, GPL-3.0), where it worked in a car with IHU 3.2. **According to its author, the radio once restarted a few seconds after such a map was turned on, for an unknown reason.** For that reason, test it only while parked.
- After a stop, a crash or the iPhone being disconnected, the factory map returns. If this method fails, the app draws as before, with flicker.
- **Calls:** removed a constant audio delay of about half a second that could appear on a different output.
- Copies of the libraries and the navigation are now saved to the USB drive only if this method fails.

## 0.6.0-alpha • Calls and the small tile

- **Microphone:** it always works the way it did when Siri could be heard, and is amplified up to 10 times. When the phone is speaking, it is turned down so that the other person does not hear themselves.
- **Phone calls:** when the radio is handling the call itself over Bluetooth, our audio is muted. The app then tries other outputs, the next one in each call. Disconnecting the phone from the car in Bluetooth may be more reliable.
- **Home screen:** after you leave with the Home button, the app taps the bar above the tile for you to collapse it. If the radio does not accept this, a low bar remains instead of the large picture. Tapping it opens full screen.
- **Report:** copies of the libraries and the navigation are read from the correct addresses. These are Volvo's files and may contain your location: do not share them.

## 0.5.0-alpha • Replies and full screen

- **Replies from Siri and callers:** they reach the app but cannot be heard in the car, probably because the radio mutes music while we hold the microphone. The first four conversations after tapping **Connect** try four different methods, and from the fifth on the first one is used again: the microphone is released when the phone is speaking.
- **Full screen immediately** after opening. After you leave with the home screen button, a tile with the picture remains, and tapping it opens full screen.
- **Driver display:** the app no longer clears the map by mistake, and delivers its picture just before the display refreshes. The flicker should be less frequent, but it will not disappear.
- The report on the USB drive now also contains copies of the libraries and the navigation from the radio's memory (`*-pamiec.bin` and `*-dane.bin` files, up to 150 MB in total). These are Volvo's files and may contain your location: do not share them.

## 0.4.1-alpha • Clearing data

**Clear data** removes everything the app has saved from the radio: reports, pairing keys for phones, and `mapa.h264` from version 0.2.x. You have to tap it twice, and the receiver must be stopped. The iPhone pairs again at the next connection. The app does not delete files on the USB drive.

## 0.4.0-alpha • Sound

- **Sound from the car's speakers:** music, navigation and calls. When you choose the radio, the iPhone is told to pause. Navigation prompts then try to play on a second output.
- **The car's microphone** for calls and Siri.
- **Small view:** instead of text it shows CarPlay live, with touch and a **Full screen** button.
- **Driver display:** the factory navigation (`Navi.exe`) draws in the same place as we do, hence the flicker. Our map is now drawn at every display refresh, which should reduce it but will not remove it.
- After you tap **Stop**, the app copies to your USB drive, next to the report, `GraphicsLib.dll`, `Navi.exe` and the libraries it draws with, plus a dump of its memory (`Navi-pamiec.bin`), to work out how to stop that second map. These are Volvo's files, and the dump may contain your location or destinations: do not share them.

Sound works until the radio closes the app. The audio and microphone code is based on SensusAndroidAutoPlus (aaayd, GPL-3.0).

## 0.3.0-alpha • Picture

The connection and both pictures were tested in the car in version 0.2.3. This version displays them:

- **Centre:** CarPlay at 748 × 856 with single-finger touch.
- **Driver display:** a 640 × 480 map, independent of what is on the centre screen. The app can be hidden and the map stays. It disappears 3 s after the iPhone stops responding. The 12.3" digital display is required.
- **Sound:** the receiver tells the iPhone that it does not play audio. Music and navigation voice should stay on the phone or go over Bluetooth.

While parked, disconnect the iPhone, tap **Connect** and connect it with a cable when the app asks for it. The receiver runs without a time limit. To turn it off, disconnect the iPhone and tap **Stop**. Until then the factory CarPlay does not work. The `odbiornik.txt` report no longer contains a sample of the map.

## 0.2.3-alpha • Signature from the Apple chip

In 0.2.2 the iPhone entered our receiver and paired with it, but the Apple chip did not sign the connection because the app asked it for the result too early. It now waits 300 ms, like the factory program.

A new icon, in a size that matches the Homebrew icon.

## 0.2.2-alpha • Why the iPhone does not come in

In 0.2.1 the iPhone accepted the call but did not connect. The report now records the radio's firewall rules, the packets it rejected, the connections on the ports of both receivers and how both are announced. Read only, without addresses. If the iPhone does not come in within 40 s, the app calls it to the factory receiver, whose port is closed, and after 65 s it poses as that receiver: it uses its number until the end of the attempt, in memory only.

## 0.2.1-alpha • Fixed firewall

In 0.2.0 the radio rejected the rules that were meant to let the iPhone in but accepted the block, so the app cut itself off. Each port now has its own rule, and the block is turned on only when letting the iPhone in works. The report gives the time of each step.

## 0.2.0-alpha • Connection

While parked, disconnect the iPhone, tap **Connect** and connect it with a cable when the app asks for it. Unlock the phone and agree to CarPlay. The attempt lasted at most 3 minutes.

The app announces its own receiver, calls the iPhone, pairs with it, signs the connection with the radio's Apple chip and asks for two pictures: 748 × 856 for the centre and 640 × 480 with the map. The 0.2.x versions only counted the frames.

- During the attempt, the radio's firewall does not let the iPhone into the factory receiver (port 7000). The rules disappear when the attempt ends.
- The app does not change the radio's files or settings. In its own folder it keeps the receiver's key and the keys of paired phones.
- The `odbiornik.txt` report goes to the `SensusCarPlay` folder on the USB drive, without names, addresses or keys. The 0.2.x versions also saved `mapa.h264`, which may show where you are.

After the attempt, disconnect the iPhone and connect it again, and the factory CarPlay should return. If it does not, restart the radio.

License: GPL-3.0-or-later. Components: `NOTICE.txt`.

Source code: https://github.com/klusekP/SensusCarPlay-Source (a copy of this version is in the `source` folder).
