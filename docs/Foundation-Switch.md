# Moonlight V+ for Nintendo Switch

Use this client to stream games to a first-generation Nintendo Switch. It supports H.264 and HEVC in handheld and docked modes. A compatible [Foundation Sunshine](https://github.com/AlkaidLab/foundation-sunshine) host unlocks additional streaming controls.

[Download Moonlight-Foundation.nro](https://github.com/zenaror/Moonlight-Switch/releases/download/v1.6.0-foundation.82/Moonlight-Foundation.nro) · [Release notes](https://github.com/zenaror/Moonlight-Switch/releases/tag/v1.6.0-foundation.82) · [Changelog](Foundation-changelog.md) · [Technical guide](Foundation-integration.md)

> **Experimental.** Earlier builds froze with an orange screen, including during a docked session with adaptive bitrate (ABR) enabled. The cause remains unknown. Start with ABR off. Automatic stream recovery requires a responsive system. Hardware tests used Foundation. Checks with standard Sunshine used simulated server responses.

## Install and connect

1. Close Moonlight and back up your NRO, settings and pairings. Keep the `switch/Moonlight-Switch/` folder. Both clients can share these settings.
2. Create `switch/Moonlight-Foundation/` on the SD card and copy `Moonlight-Foundation.nro` into it. The launcher shows **Moonlight V+** by **XITRIX & zenaror**.
3. Run the client in application mode. Pair with your host. For a first stream, try hardware decoding, **Native 1×** and 60 FPS. This gives 720p handheld and 1080p docked. The client waits for the screen size to settle for one second before reconnecting.
4. Start a game. Press **− and +** together to open the stream menu. Use your configured shortcut if you changed it. The menu opens on **Options**. Compatible sessions also show **Foundation** and **Moonlight V+**. Other hosts offer **Local tools**.
5. Highlight an option and press **X** or tap **Help** in the footer. Press **B** to go back. Follow the footer if you swapped the menu buttons. For example, **RCAS strength** sharpens edges. Reduce it if you see halos around text.

### Manage hosts and addresses

Select a saved host. Move up one row from **Connect** to **Add new address**. Enter an IPv4 address or a name such as `home.example:48989`. The default port is 47989. Different ports on the same name can lead to different hosts.

| Action | Result |
| --- | --- |
| **Connect** | Tries saved addresses until the host confirms the pairing. |
| **Choose an address** | Uses the selected address until you leave the app list. Press **X** to refresh availability. |
| **Y** on an address | Edits or removes that entry. Keep at least one address. |
| **Delete host** | Asks for confirmation, then removes the host, its addresses, overrides and favorites from this Switch. The game profiles and the server stay intact. |

The client displays the Sunshine variant when the host identifies itself. The controls shown during a stream depend on the features negotiated for that connection.

### Choose a monitor or test the network

- Press **L** in the app list to choose the host default, a physical monitor or an available virtual display. The host decides which display mode to apply. The selection carries over to a launch, resume and session reconnects. Refreshing the list resets it.
- Press **R** on an idle, paired host for **Test network**. Press **B** to cancel. The test reports download speed, HTTPS response time and variation. A short transfer cannot predict sustained performance or decoder load.
- On the same host and address, a complete test can suggest a lower bitrate for up to 30 minutes. If your rate exceeds the suggestion by more than 15%, choose **Keep bitrate** or **Bitrate only**. When offered, **Temporary profile** can also reduce resolution or FPS. It uses a fixed rate for that stream and leaves your saved profile intact.

## Settings for each host

Open **− and + → Options** during a stream. The title identifies the current host. For example, choose **Buttons on this host → No swap** to keep the original A/B and X/Y mapping on one server. This affects gameplay. The app still uses your usual menu controls.

In B82, confirmed changes in **Options**, **Foundation** and **Moonlight V+** apply across games, addresses and reconnects for that host. This includes bitrate, ABR, FEC, video mode, TRRS gain, touch mode, aim, zoom, the statistics line and shortcut wheel. A new stream starts with the microphone off. It clears touch contacts and never replays host commands.

**Options → Use global settings again** lists only overrides. Select one field or all settings and confirm. Video and ABR resets take effect when you next open the stream. **Restore profile (reconnect)** clears the host resolution and FPS overrides immediately and reconnects using the original video profile.

On an idle paired Foundation host, press **A** to use global video settings or **ZR** to review a saved game profile. Both paths apply host overrides. A **ZR** badge marks games with saved settings. In **Profile**, you can review, launch or forget a profile. After closing a game, allow a few seconds for the list to update or press **X** to refresh it.

## Bitrate and video

The main slider in **Settings** follows changes to resolution, FPS or Native scaling. You can still set a custom bitrate. Reopening the menu or selecting the same mode keeps that value. Each D-pad press moves to the next 0.5 Mbps step in the chosen direction. From 10.1 Mbps, right selects 10.5 and left selects 10.0.

| Resolution | 30 FPS | 40 FPS | 60 FPS |
| --- | ---: | ---: | ---: |
| 360p | 1 Mbps | 1 Mbps | 2 Mbps |
| 480p | 2 Mbps | 3 Mbps | 4 Mbps |
| 540p | 3 Mbps | 4 Mbps | 5 Mbps |
| 720p | 5 Mbps | 7 Mbps | 10 Mbps |
| 1080p | 10 Mbps | 13 Mbps | 20 Mbps |

The automatic suggestion tops out at 20 Mbps. The manual slider spans 0.5–100 Mbps. Native uses the current display size and scale.

During a Foundation stream, change **Target bitrate** without restarting the game. Use left/right for 0.1 Mbps steps, **L/R** for 1 Mbps or **X** to preview the global value. Press **A** to confirm or **B** to cancel.

With **Adaptive bitrate** enabled, the slider becomes **Starting bitrate**. The selected mode determines how far the target can rise or fall. The host limit and the client's 100 Mbps cap still apply.

| Mode | Range at a 10 Mbps starting rate | Upper limit |
| --- | --- | --- |
| Balanced | 3–20 Mbps | 2× starting rate |
| Quality | 5–15 Mbps | 1.5× starting rate |
| Low latency | 2–12 Mbps | 1.2× starting rate |

A manual adjustment updates the starting rate and range. Turning ABR off restores the last starting rate. The client remembers the confirmed mode, including **Off**, for every game on this host. The current target can vary with the connection and decoder load. The host can reserve bandwidth for audio and error correction.

Changing **FPS**, **Resolution** or **FEC** interrupts playback briefly while the client reconnects with the game open. The stream menu offers 30 or 60 FPS and 720p or 1080p. **FEC → Host** follows the server policy. **Adaptive** requires support from the host. See [adaptive bitrate and stream statistics](Foundation-integration.md#quick-start) for details.

## Controls

| Feature | How to use it |
| --- | --- |
| Aim with ZL | Choose Mouse or Right stick. Hold **ZL** while moving the console and release to stop aiming. Right stick works with games that cannot mix mouse and controller input. |
| Horizontal rotation | Use **Z axis** to rotate the console with the screen facing you. Use **Y axis** to turn the screen toward the left or right. Tilt up or down for vertical aim. |
| Invert X / Y | Reverse the horizontal or vertical output of simulated aim independently. Native motion and physical sticks retain their original direction. |
| Single line | Choose a corner and the metrics to display. A dash marks missing data. |
| Shortcut wheel | Hold **L3 + R3**, point with a stick or D-pad and release the stick buttons while pointing. Center first or press **B** to cancel. Assign an action to each direction. |
| Local zoom | Select gestures or a preset up to 3×. Drag with one finger, pinch with two and touch with three to reset. Tap to click. |
| Precision Touchpad | Send up to five contacts to Windows. Try scrolling with two fingers or pinching. Turn it off to use local zoom or local touch shortcuts again. |

**Mouse and keyboard.** In mouse mode, **ZR** and **ZL** send left and right clicks by default. **X** opens the keyboard. Release it before using **X** for Backspace. **Y** inserts a space, **L/R** move the cursor and **B** returns to the mouse. After a focus change, release held buttons and select any needed modifiers again.

**Steam rumble.** If Steam lists a PS4 controller but rumble is silent, open its controller settings in Big Picture. Under calibration and advanced settings, open the output settings and toggle game rumble off and on. You can watch all three gyro axes on the gyro calibration screen without starting calibration.

**Super Commands.** On the Foundation host, open **Applications → Menu Commands** for the game. Refresh the Switch app list with **X**. In the stream menu, review the command name and ID before confirming. An acknowledgement means the host received the request. Check the result on the PC before retrying.

## Headset microphone

1. Connect a 3.5 mm TRRS headset to the Switch and enable client microphone support on the host.
2. Select **Foundation → TRRS microphone → Prepare (reconnect)**. Reopen the menu. The microphone remains off until you select **Transmit**.
3. Watch the red **MIC** indicator. The meter shows the local peak after gain and limiting. Start at 0 dB. The range is −20 to +20 dB. Higher gain also raises background noise.
4. **Muted** stops sending. **Off** closes capture. The shortcut wheel can mute an active microphone. Use the menu to start transmitting.

### Check the Windows input

Open `mmsys.cpl` and select **Recording**. In Foundation, check **Active backend**. The active input can differ from the Windows default. The host [may select VB-CABLE as the default recording device](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/platform/windows/mic_write.cpp#L593-L632) for the session.

- With the virtual microphone, check **Sunshine Virtual Microphone**. USB/IP refers to the virtual device on the PC. The Switch uses its TRRS jack.
- With [VB-CABLE](https://vb-audio.com/Cable/), Foundation [plays audio into CABLE Input](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/platform/windows/mic_write.cpp#L149-L166). The game records from **CABLE Output**. Check the meter for that device. Steam has separate inputs.
- Run the Foundation route test with the client microphone off to check the PC path. Then check the same meter while transmitting from the headset. Use the receiving app to confirm voice clarity, mute and unmute.

In **Options**, enable logging to inspect negotiation and transmission. The detailed TRRS row shows OFF, MUTE or ON and the number of datagrams sent since capture started. The counter resets on shutdown. Packets sent and a local peak alone cannot confirm what the game received. See [microphone troubleshooting](Foundation-integration.md#checking-microphone-levels-on-windows).

## Read the stream statistics

Open **Options → Stream statistics → Detailed**. Measurements restart on reconnect. **N/A** marks missing or stale samples.

- **Target** is the requested bitrate. **Frame data** counts complete video frames, including recovered bytes, before decoding. It excludes final padding and requires FEC v1. **Decoder input** counts bytes passed to the decoder and can include padding. Compare several readings in the same scene.
- **Video packets expected** counts data and parity packets in observed blocks. A missing block can be absent from both counts. Parity can exceed 100% in small blocks. **Frame gaps** tracks missing frame numbers. **Frames missing at decoder input** can also reflect a queue reset or a wait for a reference frame.
- **Audio packets** counts packets passing through the recovery queue. Some streams deliver audio directly and leave this count at zero. **Recovered** counts restored packets and **Failed blocks** counts blocks that could not be recovered. Listen to the speakers or TV to check playback.
- **1% low** uses up to 240 intervals between new frames and requires 100 samples. **PC** reports host preparation time, **RTT** network round-trip time and **Dec** decoding time. The client measures latency to draw submission. The display adds its own delay.
- **Heap used / arena** shows occupied and reserved allocator memory. **Process** reports kernel accounting, which can overlap. Keep these figures separate. The panel samples every five seconds. Compare the same scene and profile after buffers have settled.

Automatic recovery can request a new reference frame and try to resume up to three times in supported sessions. If playback keeps failing, dismiss the alert to return to the list. The game can remain open on the host. See [compatibility and recovery limits](Foundation-integration.md).

## Settings and recovery

Keep `settings.json` and `foundation-profiles.json` private. Close the app before making backups. If saving fails, check free space and preserve the entire configuration folder, including `.vplus-*` and `.saved-N` files. The client verifies temporary settings before replacing the active file. If the primary file is unreadable, it preserves it and suspends further writes. Older clients may drop extra addresses and host overrides when they save.

## Maintenance and licenses

See [Build and verify](Foundation-integration.md#build-and-verify) for reproducible builds and the [test guide](https://github.com/zenaror/Moonlight-Switch/tree/dev/foundation-switch/tests/foundation) for checks. Keep the [client license](../LICENSE) and [third-party notices](licenses/) with redistributed work.

- [Moonlight-Switch by XITRIX](https://github.com/XITRIX/Moonlight-Switch/tree/5a53717d001ef2d42b1fc67911e59cb5956e6e7e) is the base project. The client pins moonlight-common-c at `0f8d8f8`.
- [qiin2333/moonlight-common-c](https://github.com/qiin2333/moonlight-common-c/tree/39e442e1f30c5687bab370f82f9f908063c8113f) is licensed under GPLv3. `Microphone.c` adapts `MicrophoneStream.c`. `Touchpad.inc` uses the format and queue described in `Input.h` and `InputStream.c`.
- [Moonlight V+ for Android](https://github.com/qiin2333/moonlight-vplus/tree/00a71142dde1de6b331b24f3df392ff7dca040cf) provided references for ABR ranges, manual changes and network tests. [Moonlight Qt](https://github.com/qiin2333/moonlight-qt/tree/313ebb7d99a288aec704addac43f9a75f55524c1) informed Foundation response handling.
- [Moonlight V+ video timing](https://github.com/qiin2333/moonlight-common-c/blob/e789d27a75f6c8d435bed3fac6512fe65f0fbe91/src/VideoStream.c) and [Foundation frame repetition](https://github.com/AlkaidLab/foundation-sunshine/blob/344242d644835f6b00880cce5558d277a30a146c/src/video_idle_policy.h) informed stall detection.
- The [tested Foundation Sunshine revision](https://github.com/qiin2333/Sunshine/tree/d1bf61510a20169f012deb1d8035ab9fe952696e) and [reference revision](https://github.com/qiin2333/Sunshine/tree/a6c372acf9d3902067bbdbf0c82931487007c98f) document the nvhttp, RTSP, stream and input protocols.
- [libnx](https://github.com/switchbrew/libnx/blob/v4.12.0/nx/source/services/audin.c) provides audio capture. Playback uses Audren.
