# How it works

All of this was found out on one IHU 3.2 and with one iPhone. The code is the reference.

## Two programs

| | |
|---|---|
| `VoCarplayReceiver.exe` | talks to the phone, decodes the map and draws it on the driver display. It goes on when the radio closes the app |
| `VoCarplay.exe` | the app with its Qt window: decodes and draws the centre picture, passes on touches, plays and records |

They share a piece of memory ([shared.h](../src/shared.h)): the centre pictures, the finger, the sound both ways, and the state.

## 1. The phone comes to us

[finder.h](../src/finder.h), [wall.h](../src/wall.h)

The cable gives a network between the phone and the radio. Over Bonjour the receiver announces itself as `_airplay._tcp`, looks for the phone's
CarPlay service, and asks it over HTTP (`/ctrl-int/1/connect`) to connect to our number.

The radio's firewall (Windows Filtering Platform) lets nobody in to an unknown port. Our rules let the phone in to the fork's listening ports, from 52400
on, and keep it from port 7000, the car's receiver. The session with the firewall is a dynamic one: the rules are gone when the program ends,
also after a crash. The door of the car's receiver is shut only if ours is open.

## 2. Pairing and Apple's authentication

[pairing.h](../src/pairing.h), [crypto.c](../src/crypto.c), [chip.h](../src/chip.h)

Pairing is SRP-6a, X25519, Ed25519 and ChaCha20-Poly1305. The keys of paired phones stay in the app's folder.

Then the phone wants a proof that this is a car. The radio has a chip for that, behind the driver `IPD1:`. It gives a certificate and signs 20
bytes. It has to be left alone for 300 ms while it signs. Neither the certificate nor a signature is ever written to a file.

## 3. The session

[session.h](../src/session.h), [plist.h](../src/plist.h)

An encrypted control line (RTSP with binary property lists), a line for events, a clock, and one stream for each screen and sound. We tell the phone
of two displays:

| | Size | |
|---|---|---|
| centre | 748 × 856 | with a touch screen |
| driver display | 960 × 720 by default (640 × 480 / 720 × 540 / 800 × 600 also available, scaled to 640 × 480) | `maps:/car/instrumentcluster…`; the default address is `maps:/car/instrumentcluster?showETA=yes&maneuverLayout=topAligned&showSpeedLimit=no` |

The address is built from the driver display settings (section 5). With the default address the phone chooses the driver display's content itself; Google Maps brings its own picture there, with its information.

The TCP send path uses non-blocking writes with a two-second limit on each write operation. A failed encrypted event send, receive or reply parse ends the current session. The receiver ties control requests, event and picture streams to the authenticated owner. The wired silence timeout is 2.2 seconds and the wireless timeout is 5 seconds. A lost main video connection has 2.5 seconds to reopen and deliver a keyframe before the session is ended, even if timing traffic continues. Replacing a session invalidates its queued and rendered frames.

The CarPlay theme setting follows upstream 1.0.21 ([night.h](../src/night.h)). The window samples the car's QVICIFCarSignal day/night field with the existing car status reader. Auto uses the stored vehicle mode at startup until a valid live signal arrives, then requires three seconds of stable signal to change. Light and Dark can be chosen manually and are saved in `data/theme`. The initial display descriptions contain the mode. The receiver sends `setNightMode` and `uiAppearanceUpdate` for a live change, and a scoped `setNightMode` for the instrument UUID following VoCao's documented command. Each command is tracked by CSeq, with bounded retries on rejection or timeout. The navigation app's response to the live instrument update remains to be checked in the car.

## 4. The pictures

[decoder.h](../src/decoder.h), [paint.h](../src/paint.h)

Both streams are H.264 and go through the car's decoder, Renesas OpenMAX IL. The centre picture is drawn with OpenGL ES over the app's Qt window.

On a supported RGX driver the centre renderer imports the decoder's padded NV12 memory as an EGLImage. The decoder retains the buffer until the GPU has finished reading it. The renderer checks imported pixels and restores Qt's texture bindings after drawing. Unsupported drivers, interrupted initial imports and failed pixel checks fall back to CPU upload. The instrument display uses packed frames for the driver's own plane.

Live tile/full-screen transitions follow upstream 1.0.21 ([animation.h](../src/animation.h)) with CN's 748 × 504 and 748 × 856 areas. Received VideoConfig layout changes are stamped on the pictures and carried through the decoder timestamps. The renderer fits the previous layout into the radio's granted rectangle and fades to the matching frame over 100 ms. The movement easing takes 250 ms. Two ordinary texture pairs keep the pictures during the move, including a decoder size restart, and EGLImage handles regular presentation. The receiver checks the VideoConfig rectangle and a matching new frame, including the renderer's confirmation while visible. After 800 ms without a matching picture it requests a keyframe. After 2.5 seconds it attempts to recover the whole layout, or ends the session if recovery fails. Touches are gated until the layout is usable, and a cancelled early layout request is reconciled with the radio.

## 5. The driver display

[plane.h](../src/plane.h), [dim.h](../src/dim.h)

The car's navigation draws its map into two buffers, and does so whenever it likes. Drawing into the same two flickers. So the display is told to read
from two buffers of our own: the driver `DTD1:` has the two addresses in its registers `0x1B6` and `0x1B7`. The navigation goes on with
its own buffers, unseen. This way is aaayd's, from SensusAndroidAutoPlus.

* The registers are changed only if they hold exactly the addresses that the radio's library gives.
* The car's addresses are put back at the end, after a crash, and at the next start if the program could not do it any more.
* The map goes away three seconds after the phone was last heard or its map decoder gives up. Two consecutive interrupted initializations disable the plane until its startup marker is cleared.

According to aaayd, the radio once restarted a few seconds after such a map was switched on, for an unknown reason. We have not seen it.

The settings page has a **Driver display** tab, ported from upstream's `driver-display-options` ([cluster.h](../src/cluster.h)):

* what is shown: `Map + directions`, `Map only` or `Directions` — changes the path of the driver display address (`/car/instrumentcluster`, `/map` or `/instructioncard`);
* where the directions go: `Auto`, `Left`, `Right` or `Top` — adds `maneuverLayout=leftAligned`, `rightAligned` or `topAligned` for `Map + directions` and `Directions`, and is not sent for `Map only` (which has no directions to place);
* resolution: 640 × 480, 720 × 540, 800 × 600 or 960 × 720 (default). The phone draws at up to 30 frames per second and the picture is scaled back to 640 × 480;
* map display range: −5 to +5. At the next connection the physical display dimensions are adjusted between about 127% (−5, widest view) and 80% (+5, closest view) of the standard dimensions, with the selected pixel resolution and safe area preserved. This affects the phone-rendered viewport and interface scale. A navigation app that accepts `changeMapZoomLevel` can also follow live relative changes, starting six seconds after the first map frame and spaced 600 ms apart. The negotiated level is the initial baseline. Rejected steps are retried up to the failure limit; a missing reply pauses relative steps until the next stream or connection;
* arrival time: `showETA=yes` or `no`;
* song under the map: Off, On change or Always (default). The setting is applied during the connection.

`data/map-view` retains the six-byte beta1 prefix and appends the song setting and a format marker. Existing five-byte and beta1 files retain saved choices. The former AMap preset becomes Map + directions with a top-aligned card and its saved resolution. The older `nav-card-off` and `eta-off` flags are also read. The receiver reads the stored settings after the UI announces a successful write and preserves the active values on a temporary read failure. Display layout, directions position, ETA, resolution and the physical scale belong to the negotiated display; they take effect at the next connection. This keeps the native instrument scene open during guidance. The General tab shows a summary, and **Reset to defaults** is available under Driver display.

The instrument display uses the geometry from [VoCao WH/V75](https://github.com/317241647/VoCao-Carplay/blob/3ae7ff3/docs/cluster-map-and-cards.md) with the extended physical dimensions and narrower safe area of VoCao XL/V90 (V84). The default is the complete instrument cluster scene, a top-aligned navigation card, ETA, and a 960 × 720 display at 165 × 124 mm. Map display range −5 describes 210 × 158 mm. At 960 × 720 the safe rectangle (258, 54, 444, 564) corresponds to x=172–468 and y=36–412 in the 640 × 480 output, keeping its bottom inside the visible DIM band. The optional 800 × 600 display at 138 × 104 mm uses 30.6% fewer input pixels. After the first map frame, the receiver re-asserts `showUI`, the instrument theme and `updateViewArea` for the instrument UUID at most three times, 1.2 seconds apart. The navigation app draws the map and cards. Vehicle verification in VoCarplay is pending.

The music information uses the original 1.0.20 metadata path ([title.h](../src/title.h)). It asks the car's original device library to request Now Playing information and reads the song only from the recognized DiPO process. In Always mode, [under.h](../src/under.h) uses the known DIMManager message layout to write the title, artist and optional thumbnail below the map. The native navigation directions take priority, and the original function table is restored before the receiver releases its resources. Unknown firmware checksums disable this path. The phone's own information supplies the text; song and street names are kept out of the diagnostic logs.

The private driver plane uses [cluster_scale.h](../src/cluster_scale.h) to integrate the full source pixels over each output sample on both the luma and interleaved UV grids. For 960 × 720, groups of three source samples become two with 2:1 and 1:2 weights, and a single exact division by nine after both axes. The 800 and 720 profiles use the corresponding 5:4 and 9:8 area weights. Adjacent output samples reuse their vertical sums, and each 2 × 2 luma block shares one scaled UV pair and its RGB offsets. This uses the existing full-range BT.601 conversion, with the visible band placed at rows 34–413. The fallback EGL renderer uses its GPU texture sampler. In the private plane's log, `[plane]` reports the actual decoded size and the time spent painting every 300 frames at that size.

## 6. The sound

[voice.h](../src/voice.h)

The car gives its loudspeakers to an app that asks for them as a media source. Asked for the microphone as well, it silences the music output, so the
microphone is opened without asking. That works for Siri. In a phone call it is nearly dead, because the car holds the same call over Bluetooth.
Then the app asks for it in two other ways. This is still open.

Calls, and the assistant while the radio plays, use the way of the car's own CarPlay since 0.15.0 ([lent.h](../src/lent.h)): the car quiets its own
sound until we say that it is over. The phone is told in the same words as well: sound that another source gets is borrowed for 30 seconds,
then taken. At first the voice output took no sound in a call; that was solved in 0.21.0, see "Calls" below. Once the driver has chosen the radio,
the car refuses us its media sound, so since 0.15.1 music went the same way as short sounds. In the car that works, but the music sounds poor.

Since 1.0.23 the phone's own ducking messages are followed (upstream PR #29): `duckAudio` carries how many milliseconds and decibels the rest is to be lowered, `unduckAudio` says it is over; our music output is ramped to that level while navigation speaks. While the car plays a source of its own, a prompt is a notice to the car ([lent.h](../src/lent.h)): `GetSoundOutStatus` is called with kind `0x13`, the milliseconds and the decibels, and the prompt is written to "RG Output2" at 44.1 or 48 kHz, so the car's own ducking and volume control stay in charge. After two refusals the second-output fallback is used. The experimental source-21 switch of 1.0.19–1.0.22 was removed for this: on the test car it left the overall volume low and the volume knob ineffective after prompts.

From 1.0.29-beta-cn (issue #28) until 1.0.33-beta-cn, the sound route did not ask the radio for a Notice while our music played on the media output: the music stayed on "Compress Audio Output" (media volume knob), while directions were written by `navWorker` straight to the car's own directions output "RG Output" (navigation volume knob), and the music was ducked while they spoke and brought back afterwards. Since 1.0.31, before writing a prompt the app briefly owns navigation source 21 as the guidance application 38 (`GetSoundOutStatusWithMute(38, 1, 0, 21, 0)`) and releases it afterwards (`GetSoundOutStatus(38, 0, 0, 21)`); without that source the car sends no audio to "RG Output", which was why 1.0.30 ducked the music but stayed silent. The app never asks for or releases source 21 as CarPlay 0x23 (1.0.22 left CarPlay's media sound foreign). If "RG Output" cannot be opened, takes nothing, or the guidance source is refused, the directions fall back to being mixed into the stream we play ourselves. The 1.0.27 route (`RouteNav`: Notice `0x13` to "RG Output2" while music stays on "Compress Audio Output") was removed because on the test car the old six-argument `GetSoundOutStatusWithMute` Notice with dB/ms kept the media output ducked after the first prompt: the overall volume was very low and the media volume knob no longer helped (issue #28). The 1.0.29 software 「导航播报音量」 gain was dropped in favour of the car's own navigation volume. `RouteMedia` keeps using "Compress Audio Output" for music and the source-21 + "RG Output" path for directions; `RouteVoice` keeps using "Voice Output" for music.

In the unreleased `feature/audio-nav-independent-volume` work, `RouteNav` is restored as the 「原车导航音频」 setting (probe 15, saved as `data\music-old`; startup maps an old `music-old` file back to `RouteNav`). It follows upstream PR #55's model instead of the 1.0.27 dB/ms Notice: while music plays on "Compress Audio Output", a prompt is a plain four-argument Notice (`GetSoundOutStatus(CarPlay, on, 0, 0x13)`, no milliseconds or decibels), spoken on "RG Output2" at 44.1 or 48 kHz in stereo with its own buffers and thread. The music is lowered locally by the application using the four 「导航播报时压低媒体音量」 levels (default 90/256), with a short interpolated fade in and out; `duckAudio`/`unduckAudio` only mark the request, and their dB/ms values are not sent to the radio. Directions keep the car's navigation volume knob independent of the media knob. If the Notice path fails twice, on a new audio stream or session, or if the radio gives no answer within 500 ms, the prompt falls back to the mixed-in media path. The old `RouteNav` behaviour (and the issue #28 six-argument voice call) is not brought back. `RouteMedia`/`RouteVoice` keep the 1.0.33 source-21 + 16 kHz mono "RG Output" path.

Since 1.0.30-beta-cn the depth of that ducking is adjustable in the settings (「导航播报时压低媒体音量」: 不压低 / 轻微 / 标准 / 深度 = 256, 162, 90, 45 of 256; 90 is the default and the old fixed value). The choice is held in `voice::duckLow` and used for the "RG Output" source-21 path, the mixed-in fallback, and the restored "RG Output2" Notice path; the non-default choices are saved in the app data folder as `data\duck-none`, `data\duck-light` and `data\duck-deep`. The car's navigation volume knob stays in charge of the directions volume.

Since 1.0.31-beta-cn the cold-start race is fixed (field report on 1.0.30: no sound at first start; sound only after the radio was selected and CarPlay selected again). `route::run()` no longer consumes a new `session::played` while `quiet::source` is still 0: the play stays pending and CarPlay is asked for as soon as the radio has reported its source. `route::run()` also publishes `area->routeKnown` (the source has been read) next to `routed` (CarPlay can be asked for). `mediaReady()` no longer returns false while the source is merely unknown: it waits for `carPlays()` within `SourceMost` while the source is unknown or CarPlay can be asked for, and returns false at once only when the source is known and we cannot ask for it (radio chosen, or two refusals); so the first music stays on "Compress Audio Output" instead of falling to "RG Output", and the radio/short-sound path does not lose its immediate fallback. `playNavOverMedia()` opens "RG Output" as 16 kHz mono (the car's navigation channel format), averages the two-channel mix into one channel with clipping, and leaves the navigation stream to the worker while `navSplit` is set so `directions()` does not drain it. Host tests fake per-device audio output at each format's real rate (including 16 kHz mono) so music and directions play in parallel.

Since 1.0.33-beta-cn the directions source is really obtained before "RG Output" is used. The 1.0.31 calls to `GetSoundOutStatusWithMute(38, 1, 0, 21, 0)` / `GetSoundOutStatus(38, 0, 0, 21)` only asked the radio; nothing listened for the radio's answer. The car confirms the transfer with an HMI reply event (kind 21, result 0), delivered to an `IPI_HMIReplyEventReceiver::on_sound_out` (the older code logged it as `source 21 is ours (0)`). Without that endpoint and its event acknowledgement the radio never handed source 21 over: the 1.0.32 log shows `ask` returning 0 and "RG Output" opening, but never the confirmation, so the prompts were written to an output that was not ours (silent), and the volume knob could show another application such as Voice Assistant. `navsource` in [voice.h](../src/voice.h) now ports the complete IPI endpoint from the working 1.0.22-era code: an event-dispatch thread, an `IPI_Navi` connection, the reply event receiver whose `on_sound_out` reads the event's kind and result and acknowledges the event, and a handshake that waits up to 800 ms after asking for source 21. Only a confirmed `0` permits writing the prompt to "RG Output" (16 kHz mono, navigation volume knob); a refusal or no answer closes that output and falls back to mixing the prompt into our own media stream, and the app does not ask again for 30 seconds so later prompts are not delayed. Source 21 is still released with `GetSoundOutStatus(38, 0, 0, 21)` after the prompt. CarPlay's 0x23 identity is never used to ask for or release source 21 (the 1.0.22 mistake that made the media sound foreign, lowered the overall volume and broke the media knob). The media path ("Compress Audio Output") and the Voice Assistant path ("Voice Output") are untouched, and no software navigation gain is applied. If the IPI endpoint cannot be created (another endpoint already owns the port, or the library does not match the IHU 3.2 layout that was read), nothing is touched and the prompts stay in our own media stream. A marker `data\nav.try` is kept only while the endpoint is being made: a run that ended right there leaves the radio's output for directions alone once, and choosing an audio channel in the settings clears the marker and tries once more.

The unreleased audio work also ports the audio stability fixes that later upstream versions carry, because the 1.0.33 tree was missing them:

* **Upstream PR #49 (buffer alignment):** `waveOutPrepareHeader` on the target wave driver rejects sample buffers that are not four-byte aligned (error 11 in `[lent] buffer: 11` and similar logs). The static sample arrays of `playOn`, `playLent`, the Notice output, `playNavOverMedia` and the microphone input are now `alignas(64)`, so the driver accepts every buffer.
* **Upstream PR #36 (sound recovery, borrowed sound and odd sample alignment):** `lent` records a sound request in shared memory (`shared::area->borrowed`), so after the receiver ends the next app gives the radio's sound back at startup (`lent::ready()`); a cancelled request is marked `Release` and the worker finishes giving it back instead of racing a new stream. `shared::hush()` clears the sound and microphone state when the receiver ends. On each stream restart, `add()` starts at the published sample boundary, and a stream with 20 seconds of silence is not requested; the sound state is reset after a failed output or after a new key press, and when the output has failed for more than five attempts it rests for 10 seconds or until a new stream arrives. These changes remove left/right swaps and stuck-silence states.
* **Upstream PR #41 (output cleanup protection, not merged upstream at the time):** a failed `waveOutReset`, `waveOutUnprepareHeader` or `waveOutClose` used to be ignored and the same static headers and buffers were reused or another output was opened. The new `prepareOutput()` / `closeOutput()` helpers track how many buffers were prepared, call `waveOutReset` only if playback was attempted, unprepare only prepared buffers, and on any cleanup failure set `outputBlocked`, `soundReady=0` and `soundError=3`: no further output is opened or reused until the app process is restarted (`run()` gives back audio requests and stops the lent worker on its way out). Partial prepare failures are cleaned up the same way; the microphone path also prepares only valid buffers and cleans partial sets. This targets the continuous buzzing/freeze on failed cleanups reported in upstream PR #41, which was not merged into upstream `main`.

The navigation worker and the media mixer share a single atomic ownership state. The media mixer can resume reading directions only when the worker has finished trimming, playing and closing the navigation output. The receiver publishes each audio stream's format and its sample boundary together. A stream change discards preceding samples without interpreting them at the new rate or channel count, and the receiver drops complete packets if the ring has no room.

`tests/voice.cpp` covers the PR #41 cleanup scenarios, the independent navigation outputs and ducking levels, overlapping mix passes, cancelled ownership handoffs and stream-format changes across the ring counter wrap. The vehicle behaviour remains to be confirmed.

Since 1.0.23 the steering wheel assistant button also reaches the phone: the radio's own queue ([wheel.h](../src/wheel.h)) reports it as button 5; held for 800 ms it becomes `requestSiri` with `siriAction=2` through `session.h`, and on release `siriAction=3`. A short press is not sent and stays with the car's own Bluetooth assistant. The logs are `[wheel] assistant` and `[events] requestSiri`.

Since 0.16.0 the app also asks the radio to make CarPlay its source while the phone plays music (`src/route.h`), with the message that the radio's own
CarPlay sends for it. Then choosing the radio is a change of source, and the phone is told to stop. The source that played before is asked for again when
the phone has gone. In the car this works, within 0.2 to 0.6 seconds. If the radio refuses twice, the way described above stays.

The radio's own CarPlay plays music on the output "Compress Audio Output" and only short sounds on "RG Output", the one for directions, and for music it asks for nothing but the
source. Until 1.0.6 our music went to "RG Output" even while CarPlay was the source. Since 1.0.7 the app waits up to 2 seconds for the source and then plays on
"Compress Audio Output" at the phone's rate, without asking for the sound of short ones. If CarPlay does not become the source, or that output does not open or takes nothing, music goes the
old way. "Music output" in the tab Test chooses the old way by hand (the file `data\music-old`). In the car music sounds clearly better this way (1.0.7).

**导航播报（1.0.17）**：车机自带 CarPlay 只向 iPhone 提供 44.1 kHz 和 48 kHz 两种格式；iPhone 会选所有可选格式中最低的那个，所以如果应用同时提供 8 kHz，就会得到电话通话音质。iPhone 在播报前发送 `duckAudio`（附带时间和分贝数），播报结束后发送 `unduckAudio`。车机自带的 CarPlay 会把这两条消息交给 `GetSoundOutStatus`（kind `0x13`），并在 “RG Output2” 上出声，车机随后压低其他声音而不直接静音。

While CarPlay is the source, the radio hands the buttons for next, previous and play only to its own CarPlay; to the app comes no key at all (seen in the
car with 0.16.0). Since 0.17.0 they are read along where the radio's programs call each other (`src/wheel.h`). The radio's own CarPlay also tells
the HMI when it runs; since 0.17.0 the app does so too (`src/present.h`), as "Apple CarPlay" was missing among the sources. In the car the buttons
work, but this alone changed neither the tiles nor the sources. Since 0.18.0 the app also puts the events into the HMI's queue with which the
radio's own CarPlay tells that there is a phone and that it plays (`src/tiles.h`). In the car the media tile then says that the music comes from
Apple CarPlay, but CarPlay is still missing among the sources on the driver display. The three more events of 0.19.0 did not change that.
The HMI adds it only while `DiPO.exe` answers that it has a phone to show. Since 0.20.0 one number in that program's memory says so for as long as
the phone is with us ([quiet.h](../src/quiet.h)). No file is changed. In the car the list has it.
The HMI makes that list once and keeps it. It makes it anew when a phone is plugged in or its apps have changed, but not for any event of `DiPO.exe`, so with 1.0.1 CarPlay was once missing for a
whole session: the list had been made just before the number was set. Since 1.0.2 the app sends `NotifyUpdateAppPaneAll` (of `FavouriteKey`) after each change of the number, which the
radio itself sends when its apps have changed. Not tried in the car yet.
When it is chosen there, the radio puts its own CarPlay into the fourth tile and ends our window, and with it the sound; the phone and the map stay.
Since 0.20.2 the receiver then asks the radio to open the window again ([reopen.h](../src/reopen.h)). In the car that worked (after 1.6 s),
but the radio notes which app each tile belongs to, and an app opened this way is not noted: the tile stays the radio's own CarPlay, the next choice does not end our window, and after
Home the driver sees that tile. So since 0.21.1 it is a door: when the radio tells its CarPlay that it is on the screen (function 0, value 3), our app is ended if it still runs unseen,
and opened. That is not tried in the car yet.

The car gives its sound to one program at a time. Seen in the car: it was given once, and refused after another source had had it. The app is
registered for media sound (`AudioPriority = 0`) in the place for other apps (`Category = 3`), where the car has its own CarPlay; 0.12 was a media app (`Category = 1`). Since 0.12.0 a refused request is repeated in other ways; the report says which one helped.
To an app with media sound the car's Qt hands three buttons as keys (play, next, previous). They go to the phone as the "Media" device of `/info`.
Since VoCarplay beta5, the FDB reader and Qt event handler publish into separate 64-entry queues in `VoCarplayMediaKeys1`. The receiver combines the two queues in arrival-time order and pairs identical physical media taps from opposite sources within 300 ms. Quick successive taps from a single source remain separate; explicit Play from selecting CarPlay remains distinct from a toggle. Each event carries the events-session generation observed by its input handler. Since 1.1.0, the FDB reader also retains that generation for known presses and held reports across disconnects, and clears their state on release or a new press. The receiver spaces the HID down and neutral reports by at least 40 ms and completes a tap before applying a queued media ownership change. Both input handlers track individual pressed buttons. Queue overflows and cross-source duplicates are recorded in `[events]` messages.

In the car (0.21.1) the radio never told its CarPlay so for that tile, and it did not end our window either: it only hid it. So since 1.0.1 a window that is hidden after
the choice is asked to come on the whole screen; ending and opening it anew (1.0.1, 1.0.2) left it hidden and silent, so since 1.0.3 it is left alone, and never ended. Opened by us, it can stay behind the radio's own empty CarPlay, as the HMI does not know of it (logi39). So since 1.0.6 the HMI is first told `NotifyUpdateHomeScreenWidgetAll`: it reads its notes of all four tiles anew and opens the app of the fourth, which is ours. Only if no window comes within 4 seconds do we open it. In the car the window came back after 1.5 seconds, but the media tile stayed at "Loading" from then on, whatever played (logi40): the HMI resets that tile and starts nothing that would end it. So since 1.0.7 `NotifyUpdateHomeScreenWidgetOne` with 1 follows 1.5 seconds later, with which the HMI also loads the radio's screen into it. When our window was off the screen already before the choice, 1.0.7 sent nothing at all, thinking that our tile was left alone then. It is not: the radio's empty CarPlay takes its place (logi41). Reading the tiles anew brings ours back, but at "Loading", as the app runs already and nobody tells the HMI that it was opened. So since 1.0.8 we tell it, with `NotifyLaunchQtApp` and our number. Neither this nor the loading of the media tile was tried in the car yet. The HMI also keeps a note of the app in each tile
([fourth.h](../src/fourth.h)). Once our window is seen, the note of the fourth tile is put back to our app's number, which is learnt when the app was opened from the
list of apps, and the HMI is told `NotifyUpdateHomeScreenWidgetOne`. Any other build of the HMI is left alone. Not tried in the car yet.

When the radio opens an app like ours it gives it the sound (source 92), and CarPlay loses it; the music stopped some seconds after the window had come back. Within 30 seconds after such an opening, and only when our window has just come to its place, that is not taken for a choice of the driver: CarPlay is asked for as the source again (voice.h, route.h), three times at most.


**Our app stays open** (since 1.0.10, [choice.h](../src/choice.h); it works in the car). The HMI keeps the list on the driver display as a table in memory, with an app's number for each line: `0x63` for CarPlay.
It is this number that makes it swap the tile and end our app. With a number it does not know, it does nothing with the choice. So while a phone is with us that line has `0x61`, and it gets `0x63` back when the phone
has gone. The HMI makes the table anew whenever its apps change, so it is looked at five times a second. The choice itself is read from the memory for events between the radio's programs: `NotifyDataUpdate` with
the text `6,sequence,count,31,app,line,1`, where 31 is this list. Then the phone is asked to play, the car's source follows, and our window comes on the whole screen as it is. If it is off the screen, with all four tiles closed after Home, only the music comes: the radio cannot be asked to open a tile, and reading the tiles anew left "Loading" on ours (logi44). The table is found by its name and that of its column, and only in the build of the HMI
that we know; otherwise everything is as described above. 1.0.9 refused the table for its size and expected numbers instead of a text, so it changed nothing (logi43). The line is taken over only after a choice was heard once
(`data/choice.bin`), so that it is never left without anybody to answer.

**Two fingers** (since 1.0.14, [session.h](../src/session.h)). The touch HID the phone is given (after info.rs of LIVI) describes two fingers; the QML passes up to two touch points, each with its place and whether it is down, through shared memory (`x | y<<10 | down<<20 | id<<23`). The session keeps both and sends one report of both whenever either changes, so the phone can zoom and turn the map as it does in a factory CarPlay. 1.0.13 only counted how many the screen notices (the car reported two).
The radio has Qt 5.1, and one property it does not know keeps the whole screen from loading: 1.0.14 had `mouseEnabled`, from Qt 5.3. [tests/qml51.py](../tests/qml51.py) compares the QML with what 5.1.1 has, and [problem.qml](../qml/problem.qml) is shown if it does not load all the same.

**The car's icon** (since 1.0.12, [home.h](../src/home.h); not tried in the car yet). iOS shows an icon of the car among its apps and sends `requestUI` when it is touched. The app then tells the HMI of the car's Home button, with `NotifyRmtCtlEvent` of `IPILib.dll`: its number, and 0 when it is let go. The number is read from the HMI's table `keyTable` in `\windows\initDB.dat`, where Home is called `cancel`. If the table is not as known, nothing is pressed.

The app's page and the minimized tile now follow one contract. Full screen is the only place that shows the app's own main page or settings; the car's Home key only minimizes to the tile, and the driver is not pulled back to full screen until they tap the tile or title bar. A live tile stays live when the driver has not left it; with `appHome` set (the iPhone car icon, `requestUI`, or `requestViewArea` for area 1 with `confirmed==Whole`) or while settings are open, the tile shows the status card with an open-full-screen button instead of an empty pane, and the native video layer is hidden (also while settings are open, so it cannot draw over the page). Tapping a live tile opens projection (`P`); tapping the iPhone car icon opens the app's page (`H`) and requests full screen once, keeping the session, music and driver-display map. Leaving full screen no longer clears `appHome`, and `expand` / `wantFull` / reopen / automatic full-screen requests do not steal the screen while the app's page or settings is open. A lost cable is detected after 2.2 seconds of silence on a wired link (5 seconds on the wireless test; the clock is asked every second): the receiver publishes `status.now=0` at once, keeps listening for 60 seconds so a re-plug can reconnect without a restart, and bounds its cleanup to about 3 seconds; its single-instance mutex is retried for 1.5 seconds while the previous receiver closes. The host shows the disconnected state and a reconnect button; a reconnect first stops the old receiver, waits for it to end, then starts a fresh one instead of starting a second process that fails on the mutex. No version or package files are changed by this fix.

**Calls** (since 0.21.0 as the radio's own CarPlay has them; they work in the car, a V90CC with IHU 3.2). The iPhone is offered 8, 16 and 24 kHz only: with 32 kHz, which it chose before,
the "Voice Output" refused the format, took 48 kHz instead and then stopped after a second. The radio is asked for its sound (kind `0x11`), the microphone's driver is told of the
call with `waveInMessage` (`0x6b` 2, `0x75` 1 for a wide band, `0x64` to begin with the removal of the echo), and both run at the phone's rate; afterwards `0x65`, `0x75` 0, `0x6b` 0.
The iPhone says `disableBluetooth` at the start of each session. The radio's own CarPlay then sends the HMI the event `requestBTDeactive`, and `requestBTActive` when the phone has
gone; so do we ([release.h](../src/release.h)). The HMI answers about a second later (function 10); since 1.0.4 a call waits for that, 2.5 seconds at most. A mark in a file has the next start give Bluetooth back after a bad end.

## 7. The car's own CarPlay

[quiet.h](../src/quiet.h)

It waits in vain for the phone and shows "Apple CarPlay connection error" after 20 seconds. `DiPO.exe` has a switch at `0xD03F9` that makes it ignore
such errors, which it uses itself when it starts anew. We set this byte while a phone is with us, and clear it afterwards. Before that, the
code from `0x1E000` to `0x38000` has to have the checksum `4971FD1F` (FNV-1a over 32-bit words). Any other program is left alone.

## 8. Start with the car

[boot.h](../src/boot.h), [service.h](../src/service.h), [reopen.h](../src/reopen.h). **Since 1.0.5; it works in the car (seen with 1.0.6).**

The radio starts a program by itself, about a minute after it was switched on or before it opens the app, if the app's manifest names it as `ServiceProcessName1`.
Ours names the receiver, in a line that is a comment as shipped; the switch in the settings changes its first letter in place. The radio reads that at its next start.

In 1.0.0 the receiver ran and the phone connected to it, but the app's own window never came up: the radio waits for a service to report to its app manager. The radio's
Qt does that when a `QCoreApplication` is made from the command line the radio has given, as Homebrew's service does it. So a receiver started by the radio loads `Qt5Core.dll` and leaves its
first thread to it. One started by the app has nothing to do with Qt. The radio's own CarPlay answers with `NotifyAppActivateFinEvent` (issue #2); that is the next thing to try if this is not enough.

Whatever goes wrong, the app has to open again:
- The first thing the service does is to put the line to sleep. It comes back once the app's window was seen to open while the service runs.
- After two starts that were bad, or without that window, the switch goes off.
- Once it has worked the line stays. If the window later does not come although the radio was asked for it, it sleeps again.
- A file or folder on a USB stick whose name begins with `VoCarplay-off` turns it off and gets the reports.

There is a second way: an app that was in the fourth tile is opened by the radio after some 70 seconds, and listens for the phone then if the switch is on. When the phone comes and
there is no window, QtArbiter is asked to open it.

What the radio does not give yet just after its start, Bonjour and the firewall, is asked for again. The receiver ends when Homebrew has an update
of the app ready, but not while CarPlay is on.

## 9. Without a cable

[bluetooth.h](../src/bluetooth.h), [hotspot.h](../src/hotspot.h), [places.h](../src/places.h)

**Bluetooth.** An iPhone looks for a service in the car's Bluetooth, `00000000-deca-fade-deca-deafdecacaff`. The radio does not use the Bluetooth of Windows CE
(`btdrt.dll`) but a driver of its own, with `btapi4.dll` in front of it. Each program has its own services there, and they are gone when the program ends. How to
use it is from `bt.c` of SensusAndroidAutoPlus. The phone opens the service, and they speak iAP2: who we are, the proof of the car's chip, then
the phone asks for the Wi-Fi (`0x5702`). All of this was seen in the car. The radio refuses to send 928 bytes at once (error 18), so larger messages go in pieces.

**The hotspot.** The car's connectivity module makes it, not the radio. `Telematics.exe` tells its name and password to any program that asks (command `0x40b`), whether
it is on (`0x400`), and switches it on. The phone gets name, password and a channel (`0x5703`). The car does not tell the channel. A computer in the hotspot saw 6, so this is told most of the time.

**The session.** With `0x4301` the phone gets our receiver's port, its names, and the private addresses of the radio. The receiver is
the same as on the cable, but over IPv4, with the firewall rules to match.

**The way to the radio.** The module lets the hotspot's guests through to the radio only while the car has its internet over Bluetooth. Measured in the car with a computer: the radio then has
a second address, from the phone that gives the internet, and our receiver answers there. The inner address (198.18) never answered. The phone is told such an address when there is one, otherwise the inner one, and again when it changes.

**The radio goes to the phone** ([call.h](../src/call.h), [dns.h](../src/dns.h), since 0.14.0, not tried in a car). An iPhone has a service `_carplay-ctrl._tcp` and may wait until the receiver asks it there to connect (`GET /ctrl-int/1/connect`), as LIVI and
mhi2-wireless-carplay do. Multicast may not pass the module, so each address of the hotspot's network (192.168.55.x, as seen in one car) gets an echo and a Bonjour question of its own. The report says who answered.

**切换车上网源这条路走不通**（[source.h](../src/source.h)、[traces.h](../src/traces.h)）。1.0.14 和 1.0.15 在测试里切换过车机的上网源（命令 `0x30f`：2 为车机自带 SIM，1 为收音机侧）。车机确实执行了切换，但切换后收音机丢失默认路由，连热点本身都访问不到，手机明明在热点里也没有任何流量到达我们这边。所以从 1.0.16 起不再做任何切换，[source.h](../src/source.h) 只负责把一次被中途打断的测试留下的状态恢复回去。`traces.h` 则在报告里记录收音机的路由、网络计数器，以及是谁在敲我们的门：来者的地址是热点内某台设备自己的地址说明是普通路由，若是一个中间设备的地址则说明经过了 NAT。

Not known yet: whether the module lets the radio through to its guests. The report says whether connections were begun at our door and not finished, which would mean that the phone reaches us but our answer
does not get back.

## Android phone test: AOA and CarLife (since 1.0.25-beta-cn-fix)

Under the developer page there are two USB tests for an Android phone, parked. **AOA probe** uses the radio's own `aoap.dll` (`AOA1:`) to put the phone into accessory mode and records what it sends (from SensusAndroidAutoPlus). **CarLife probe** does the same and then speaks the CarLife USB protocol: outer frames, the CarLife 4.1 handshake with an RSA-2048 seed and AES-128/256-ECB, the 3.0 plaintext handshake, touch/key/heartbeat packet builders and media decryption ([carlife.h](../src/carlife.h), [aoaprobe.h](../src/aoaprobe.h), [tests/carlife.cpp](../tests/carlife.cpp)). The protocol was verified against fython/wheelplay's CARLIFE_USB notes with [tools/carlife_probe/probe_carlife_usb.py](../tools/carlife_probe/probe_carlife_usb.py); the in-car version is still waiting for a real Android phone. Logs go to `data/aoaprobe.txt` and the usual report.

From the 1.0.26 and 1.0.27 car logs the phone already switched to accessory mode (`REGISTER` ok, re-enumerated as `18d1:4e11`) but never answered the CarLife handshake: the `VERSION_REQ` `WriteFile` timed out after 3 s (error 1460). Since 1.0.28 the probe follows fython/wheelplay's verified USB path: the AOA accessory identity is `Baidu` / `CarLife` / `1.0.0`, the 8-byte outer header and the inner message are sent as two separate Bulk OUT transfers, an independent `ReadFile` thread keeps a read pending while writes are in flight, an explicit 4.1 rejection (result 0) falls back to the 3.0 plaintext handshake, and `DEVICE_INFO` is dumped into the log.

## What the program writes

Into its own folder `data` on the radio, and the reports also to a USB stick if one is plugged in ([live.h](../src/live.h), since 1.0.15: from the first line on, read from the file in the radio every two seconds): the report, its own key, the keys of paired phones, and notes for putting the driver display back. **Clear
data** deletes them. **Copy programs to USB** copies the programs that speak with the car's connectivity module to your USB stick, for looking at them at home; they may hold the name and password of your hotspot. If the driver display could not be used, the report may come with copies of the radio's libraries and of the
navigation's memory, to find out why. **These belong to Volvo and may contain where you were: keep them to yourself.**
