# Foundation Sunshine on the original Nintendo Switch

**Experimental.** This branch builds on XITRIX/Moonlight-Switch `5a53717d` and retains the Switch hardware decoder, Deko3D, Audren and the existing input modes.

We tested Foundation on a first-generation Switch in handheld and docked modes with H.264 and HEVC. Bitrate changes take effect during playback. Changing FPS, resolution or the FEC policy briefly interrupts audio and video while the game stays open on the PC. Physical tests use Foundation. Standard Sunshine compatibility checks use simulated responses.

**Stability warning.** Avoid B4, B23 and B35. Three system panics occurred during testing. The reports show a failure of the system error display service. The original faults remain unidentified. Live resizing was removed and the client only opens the backlight service when reading or adjusting brightness.

**Also avoid B38 through B41.** In B41 a host query timed out while returning to the app list. The client crashed while storing the error message. B42 restores the SDK flags for access to thread-local data on Switch. The separate B39 crash while using the on-screen keyboard remains open.

If a panic occurs, note the build, local time, last action and last visible response. After restarting, keep any new files in `atmosphere/fatal_errors`, `atmosphere/fatal_reports` and `atmosphere/crash_reports`. On Switch 1, **Show logs** displays events on screen. The client discards them when it closes. Keep raw reports, settings and pairing data private.

## Quick start

1. Back up the existing NRO, settings and pairings. Extract the package at the SD card root. Keep `switch/Moonlight-Foundation/Moonlight-Foundation.nro` separate from the original client. Both builds may share settings. Use application mode in the homebrew launcher. To roll back, launch the original and restore the settings you recorded.
2. Pair with the host as usual. Start with hardware H.264 or HEVC, 60 FPS and **Native 1×** for automatic 720p handheld and 1080p docked profiles. The tests used a target of 10.1 Mbps without changing console clocks. Fixed resolutions and custom settings remain available.
3. In the app list, use **L** to select a monitor if offered. The host applies the requested mode when starting or resuming an app. Refreshing the app list resets the monitor choice. In Windows 11, check **Settings → System → Display → Advanced display → Active signal mode**.
4. During streaming press **− and +** together with the default bindings. Open **Foundation** for negotiated features. **Options** retains the existing settings and detailed statistics. When the Foundation tab is absent the menu opens on Options.

Open **Foundation → Session bitrate target** or **Starting bitrate**. Drag the slider or use left/right for 0.1 Mbps steps. **L/R** adjust by 1 Mbps. **X** recalls the saved value. Preview the ABR range, then press **A** to apply once or **B** to cancel.

Changing the bitrate keeps the stream open. ABR is off by default. Select **Adaptive bitrate** to see each mode's range. As in [Moonlight V+ for Android](https://github.com/qiin2333/moonlight-vplus/blob/00a71142dde1de6b331b24f3df392ff7dca040cf/app/src/main/java/com/limelight/nvstream/http/AdaptiveBitrateService.kt#L302-L317), Balanced can reach 2× the starting bitrate, Quality 1.5× and Low latency 1.2×. The PC's cap and the Switch client's 100 Mbps limit take precedence. A manual change updates the starting bitrate and range without disabling the mode. Switching ABR off restores the last starting bitrate. The saved slider stays unchanged. Start conservatively. Video payload can be much lower than the target in a simple scene.

The detailed overlay identifies the active controller. **Foundation** uses the [host's feedback API](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/nvhttp/abr_api.cpp). **Local** uses the Switch when the API is missing, configuration fails or the host does not explicitly report AI disabled. The host can otherwise forward foreground window details and statistics to its configured AI service. The client skips growth samples while the decoder or packet recovery needs headroom. From B29 on, it checks conditions every second and reports one in five healthy samples while already at the negotiated ceiling. It resumes normal feedback below the ceiling and on loss. From B40 on, a [feedback refusal specific to disabled ABR](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/nvhttp/abr_api.cpp#L256-L260) also switches control to local. Ambiguous feedback failures stop adaptation to avoid applying a change twice. If the PC accepts an ABR stop but fails to confirm the restored bitrate, the display shows the last confirmed target. The next connection starts with ABR off.

The FEC value describes the latest video block. Small blocks can require more parity packets than data packets. Check the separate missing packet counter for losses before recovery. The session percentage weights each block by its data packet count before recovery. Entirely missing frames may have no observed block. Check the separate counters for gaps between received frames and gaps at the decoder input. A gap can appear in both counts.

Detailed statistics from B31 include gaps between draws and between decoded frame submissions. The 95th percentile rounds up to milliseconds, with a final bucket above 64 ms. The HUD shows scheduled holds by queue depth, frames trimmed during resync and draw intervals over 25 ms. The subset immediately after an ABR sample was queued measures timing only and cannot establish causation. These counters reset on reconnect or when detailed statistics are re-enabled. From B37, **Intervals** shows cumulative counts and elapsed seconds for both Draw and Push. Divide the change in count by the change in seconds between two readings to measure each rate.

B44 adds two rows while the stream is active. **Video packets expected** counts the data and parity packets described by blocks the receiver saw. A whole missing block can escape both counts. **Audio packets** counts received RTP audio packets. **Recovered** counts audio data packets restored by FEC. **Failed blocks** counts audio blocks that the receiver gave up trying to repair. All five counters restart on reconnect. They do not measure speaker output or microphone capture.

**FEC** defaults to **Host**, which follows the PC's fixed or automatic policy. **Adaptive** asks Foundation to adjust protection based on the client's loss reports. Parity can reach zero on a clean link, leaving some frames exposed to sudden loss before protection ramps up. Changing FEC reconnects and keeps the app open. The preference survives profile changes until you leave the session. The HUD labels show the requested policy and the actual percentage in the last block. ABR is independent.

**FPS and resolution changes reconnect.** Audio and video pause while the game stays open on the host. A manual resolution overrides Native. Use **Restore profile** to return to the starting resolution and FPS for this session, including automatic dock switching if you started in Native mode. This option is available for startup profiles up to 1080p60 or Native up to 1× and 60 FPS. From B28 on, a profile reconnect keeps the starting bitrate and requests the selected ABR mode again when supported. The mic and Precision Touchpad stay off until reactivated. The experimental live resize path was removed after a system panic. Never use build B4 or any `TEST-ONLY` NRO for normal play.

## Last settings per game

On an idle paired Foundation PC, press **A** in the app list for global settings. From B36, a **ZR** badge on the cover identifies games with saved settings. Use **ZR → Profile** to review an existing profile, start with those settings or forget it. The [Android V+ profile manager](https://github.com/qiin2333/moonlight-vplus/blob/00a71142dde1de6b331b24f3df392ff7dca040cf/app/src/main/java/com/limelight/utils/AppSettingsManager.kt#L31-L55) inspired the per-PC and per-app keys. A normal exit from an active stream saves the first profile and subsequent manual changes. Opening with **A** and making no changes preserves the existing profile.

Closing a game on the PC can take a few seconds. Starting with B36, the client checks the host up to three more times if the same game still appears to be running. It sends the quit request only once. Press **X** to refresh the list manually.

Profiles include Native scaling or fixed height, FPS, codec, starting bitrate, ABR mode and FEC policy. They leave display selection, mic, commands and controls alone. The local file `foundation-profiles.json` next to `settings.json` also stores the last successful network test per PC. Never publish either file.

From B35 on, recovery prefers the last committed file. Complete v1 leftovers get a `.saved-N` suffix. If saving fails, back up all `foundation-profiles.json*` files and check free space. Unrecognized staging files block further writes to protect their contents.

## Test the connection before playing

Press **R** in the paired PC's app list when no app is running. **Test network** appears if the host offers version 1 of the [Foundation bandwidth probe](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/nvhttp/network_probe.cpp). Press **B** to cancel. The test downloads up to 4 MiB from the PC over HTTPS. No iPerf installation is required.

Following [Moonlight V+](https://github.com/qiin2333/moonlight-vplus/blob/00a71142dde1de6b331b24f3df392ff7dca040cf/app/src/main/java/com/limelight/nvstream/http/NvHTTP.kt#L1110-L1209), the client drops the first of four requests and reports mean HTTPS response time, mean absolute variation between consecutive responses and download throughput. Suggested starting bitrates use 65% of measured speed, rounded down to 0.5 Mbps steps and limited to 10 Mbps for 720p60 or 20 Mbps for 1080p60. This short sample cannot predict video loss, decoding load or sustained performance. It leaves settings and ABR unchanged.

From B28 on, the [V+ start warning](https://github.com/qiin2333/moonlight-vplus/blob/00a71142dde1de6b331b24f3df392ff7dca040cf/app/src/main/java/com/limelight/PcView.kt#L2755-L2791) offers **Keep bitrate** or **Use suggestion** when the starting rate exceeds the suggested rate by more than 15%. **B** cancels launch. The client checks that the game is idle, the PC and address match and the test is at most 30 minutes old. A suggestion only affects that stream. It never changes the global settings or saved starting bitrate.

## Input and host actions

- **Microphone** — Connect a 3.5 mm TRRS headset. Choose **Prepare**, wait for the reconnect and reopen the menu. Capture stays off until you select **Transmit**. A red MIC indicator shows when sending. Mute stops transmission and Off closes capture. On Windows, open `mmsys.cpl` and check the Recording meter for the active Foundation destination. Automatic may use Sunshine Virtual Microphone even when the Windows default is CABLE Output. For VB-CABLE, check CABLE Output. The client does not switch the Windows default device. From B32 on, unmuting discards queued samples and resets Opus. Allow up to 60 ms for the queue to clear. The detailed input peak shows the latest 20 ms mono block. Check the Windows meter separately to confirm reception.
- **Precision Touchpad** — Enable it to send up to five contacts to a compatible Windows host. Try two-finger scrolling or pinch zoom. Windows interprets the gestures. Disable it to restore local touch and keyboard shortcuts. From B33 on, after a failed lift the client retries cancellation before accepting new contacts. Reconnects forget old contacts.
- **Super Commands** — Configure a named command on a specific app in the host's **Applications → Menu Commands**. The Switch only lists commands supplied for that app. Refresh with **X**, then select the app. Check both the label and ID before confirming in the streaming menu. Acknowledgement confirms receipt only. Check the result on the PC before retrying. Only use a trusted host. Older pairings may lack a saved public key pin. In B34, Favorites and shortcuts fetch the menu when the session starts. Confirmation checks the app, label and ID against the latest paired list. If the entry changed, reopen the menu to review it.

## Protocol and implementation

In B46 the sender passes the original Opus length to the [pinned common-c padding routine](https://github.com/XITRIX/moonlight-common-c/blob/0f8d8f8a8ea174920790dfd46185483ccbe87a3a/src/PlatformCrypto.c#L23-L41). Earlier builds padded each packet twice. The [Foundation receiver](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/stream.cpp#L3038-L3066) removes one pad before validating the Opus frame. [The local transport test](../tests/foundation/mic_transport.c) checks the recovered bytes. To verify speech on hardware, listen on the PC before and after unmuting. A moving level meter alone cannot establish clarity.

The Switch 1 build uses the pinned common-c submodule. CMake patches copies of five translation units in the build directory. The portable code in `app/src/foundation/` contains no Borealis views or libnx capture logic. The common-c hooks use its existing control channel, RTP queue, input queue and session state.

For Switch 1, `app/src/switch/focus.patch` also adjusts build copies of Borealis `application.cpp`, `box.cpp` and `touch/tap_gesture.cpp`. The changes cover focus restoration, child removal and the lifetime of input actions. The pinned source tree stays intact. The ZIP includes the original Borealis NOTICE and the other third-party notices under `docs/licenses/`.

| Feature | Availability and message | Integration point |
|---|---|---|
| Host detection | Paired HTTPS server information with Foundation version or capability markers. Individual checks below decide which controls appear. | `libgamestream/client.cpp`, `FoundationHttp.cpp` |
| Network test | Check `/api/network/capabilities` for `bandwidth-probe-v1`. On request, count the bytes of `/api/network/probe` and check version, nonce and length. No automatic retries. | `NetworkProbe.cpp`, `FoundationHttp.cpp`, `views/network_probe.cpp` |
| Local game settings | Use the paired host identity and app ID. Record the display policy and base bitrate on clean exit. Recheck the endpoint before applying a test result. | `streaming/switch/GameProfiles.cpp`, `views/game_profile.cpp` |
| Bitrate | Probe the empty `/bitrate` request for the expected missing-parameter response. Assign a fresh client name on launch or resume. Check the echoed name and kbps in the acknowledgement. | `Bitrate.cpp`, `ControlReply.hpp` |
| ABR | Check `/api/abr/capabilities` v1, configure `/api/abr` and report loss, RTT, decode rate, dropped frames and target to `/api/abr/feedback`. Respect the host acknowledgement to avoid applying a change twice. Use `/bitrate` for manual and local decisions. | `Abr.cpp`, `AdaptiveBitrate.hpp`, `streaming_view.cpp` |
| Adaptive FEC | Require SDP `x-ss-video[0].fecControlVersion` 1. Request host policy (`-2`) or adaptive parity (`-1`) with summary version 1. Send block totals in control message `0x5510` at most once a second. | `FoundationFec.c`, `common-c.patch` |
| FPS and resolution | Offer profile choices when bitrate and FEC are available. Resume with the requested mode. Wait for host cleanup on supported display changes. | `streaming/MoonlightSession.cpp` |
| Displays | Require `VddCapabilityVersion` 1. Read `/displays`, label the primary monitor if reported and offer a virtual display when ready. Apply the selection on launch or resume. | `Displays.cpp`, `app_list_view.cpp` |
| Microphone | Check the advertised Opus payload and encryption support. Opt in to RTSP `streamid=mic/0/0` and send encrypted UDP only after a valid SETUP and user activation. | `Microphone.c`, `streaming/switch/Headset.cpp` |
| Touchpad | Host feature bit `0x20`. Send a frame of up to five contacts with reliable contact transitions. | `Touchpad.inc`, `streaming/InputManager.cpp` |
| Super Commands | Recheck the [active app’s `SuperCmds` list](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/nvhttp/apps.cpp#L175-L185). Send the confirmed ID via `/supercmd` only if the same entry is still available. | `Commands.cpp`, `AppCommands.hpp`, `streaming_view.cpp`, `ingame_overlay_view.cpp` |

The FEC menu follows the [Moonlight V+ default](https://github.com/qiin2333/moonlight-qt/blob/d3138f643a2bedc4a116e53fd1ca30e132ae1a36/app/settings/streamingpreferences.cpp#L309) and [Foundation v1 preference values](https://github.com/qiin2333/Sunshine/blob/d1bf61510a20169f012deb1d8035ab9fe952696e/src/streaming/fec.h#L14-L16). The server [resolves the policy at session setup](https://github.com/qiin2333/Sunshine/blob/d1bf61510a20169f012deb1d8035ab9fe952696e/src/rtsp.cpp#L2185-L2204).

B45 preserves the [one-second sequence used by V+](https://github.com/qiin2333/moonlight-common-c/blob/39e442e1f30c5687bab370f82f9f908063c8113f/src/ControlStream.c#L2047-L2058). If indices skip between observed frames and the observed blocks show zero missing packets, the Switch withholds that interval. [Foundation v1 recognizes a sequence gap](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/streaming/fec.cpp#L181-L225) and can fall back to the host policy. An interval with measured packet loss still reports the observed counts. The client never estimates the size of an unseen frame.

**Frame gaps** on the FEC row counts missing frame indices between observed blocks. **Frames missing at decoder input** also includes gaps caused by a queue flush or waiting for a new reference frame. The counters overlap. The ABR controller avoids growth on incomplete FEC samples. As in [Moonlight V+ for Android](https://github.com/qiin2333/moonlight-vplus/blob/00a71142dde1de6b331b24f3df392ff7dca040cf/app/src/main/java/com/limelight/Game.kt#L3245-L3254), the ABR field called `packetLoss` carries a [frame gap rate](https://github.com/qiin2333/moonlight-vplus/blob/00a71142dde1de6b331b24f3df392ff7dca040cf/app/src/main/java/com/limelight/binding/video/MediaCodecDecoderRenderer.kt#L3029-L3039) at the decoder input. The FEC report uses the missing and expected data packets in observed blocks.

### Why a profile change reconnects

The tested Foundation version rejects HTTP resolution changes in [the settings handler](https://github.com/qiin2333/Sunshine/blob/d1bf61510a20169f012deb1d8035ab9fe952696e/src/nvhttp/dynamic_params.cpp#L177-L194). Its [control handler](https://github.com/qiin2333/Sunshine/blob/d1bf61510a20169f012deb1d8035ab9fe952696e/src/stream.cpp#L2344-L2374) can adjust pacing for an FPS request. The [AVCodec](https://github.com/qiin2333/Sunshine/blob/d1bf61510a20169f012deb1d8035ab9fe952696e/src/video.cpp#L829-L834) and [NVENC](https://github.com/qiin2333/Sunshine/blob/d1bf61510a20169f012deb1d8035ab9fe952696e/src/video.cpp#L1013-L1018) handlers log that changing the frame rate requires reconfiguration. The Switch trial with an FPS-only request did not show the requested rate. A subsequent live resolution increase caused a system panic. The cause remains unknown. The client now stops the local stream, negotiates a new mode on resume and leaves the game running. Check the video readout and Windows active signal separately.

## Build and verify

Use Linux x86-64 with Git, CMake, Make, patch, Python 3, curl, GNU tar, zip and unzip. Run from the root of a clean checkout of `dev/foundation-switch`. The SDK script prints the export command after verifying the pinned layer. Run that command in the current shell. The build uses committed sources in a temporary directory and prints the NRO and ELF hashes.

```bash
bash scripts/foundation-sdk.sh
# Run the printed export DEVKITPRO command.
JOBS=6 bash scripts/foundation-build.sh
# Use the printed client directory and a new output directory.
bash scripts/foundation-package.sh /path/to/client /new/package
```

In the extracted package, run `sha256sum -c SHA256SUMS`. The `REVISION` file identifies the source revision and `submodules.txt` lists dependencies. See [the test procedure](https://github.com/zenaror/Moonlight-Switch/tree/dev/foundation-switch/tests/foundation), [changelog](Foundation-changelog.md) and [source references and licenses](Foundation-Switch.md#manutenção-e-licenças). Keep existing copyright and license notices with redistributed work.
