# Moonlight V+ for Switch 1 — changelog

Changes to the original Nintendo Switch client since [XITRIX/Moonlight-Switch at 5a53717d](https://github.com/XITRIX/Moonlight-Switch/tree/5a53717d001ef2d42b1fc67911e59cb5956e6e7e). For the NRO, see the [Moonlight V+ release](https://github.com/zenaror/Moonlight-Switch/releases/tag/v1.6.0-foundation.82).

[Setup guide](Foundation-Switch.md) · [Compatibility and known issues](Foundation-integration.md) · [Build instructions](Foundation-integration.md#build-and-verify)

## B82 — Host preferences

Foundation and Moonlight V+ preferences now apply to every game and address on the same host. **Options → Use global settings again** restores individual settings or all overrides. The client remembers TRRS gain and starts each connection with microphone capture off.

## B77–B81 — Hosts, settings and motion controls

- **B81** — Remember the confirmed adaptive bitrate (ABR) mode, including **Off**, across games, addresses and resumes on each host. Update an open menu when confirmation arrives during a reconnect.
- **B80** — Invert X and Y independently for simulated ZL aim. Preserve raw sensor and physical stick directions. Show **Use global** on the host button row and the complete layout in the selector.
- **B79** — Choose the Y or Z axis for horizontal aim in Mouse and Right stick modes. The initial per-game setting defaults to Z. X controls vertical aim. Native motion stays unchanged. Open **Options** first, followed by **Foundation** and **Moonlight V+** when supported. Move host button mapping into Options. Show ABR mode names without rates.
- **B78** — Press **X** or tap **Help** for the highlighted option. Apply bitrate presets automatically when resolution, frame rate or Native scale changes. Keep manual adjustments available.
- **B77** — Save multiple addresses for each host, select a route automatically or manually, edit entries and confirm deletion. Show the server variant when known. Add host overrides for controller layouts and stream options. Reduce main slider sensitivity and use 0.5 Mbps D-pad steps.

## B70–B76 — Video presets, frame delivery and network tests

- **B76** — Request 512 KiB by default so the connection test can finish before the server timeout on slower links. Respect host limits and require a complete sample before offering a temporary profile for one session.
- **B75** — Detect stalled decoder output when frame deliveries vary around ten seconds apart. Check that rendering continued across long gaps. Verified with simulated data.
- **B74** — Handle missing decoder output when complete frames arrive more than a second apart. Restart the timer when the app regains focus.
- **B73** — Clear stale draw samples on resume. Exclude paused time from FPS and start a fresh loss count on reconnect.
- **B72** — Count new frames and latency at final draw submission. Ten seconds of rejected submissions can trigger the existing three-attempt recovery limit in sessions with FEC v1.
- **B71** — Skip frames without valid Deko3D mappings. Refresh both image planes after a partial update and reserve texture slots before allocating commands. The cause of the orange screen remains unknown.
- **B70** — Introduce optional bitrate presets for resolution, FPS and Native scaling. Suggest 10 Mbps at 720p60 and 20 Mbps at 1080p60. Preserve manual control, the ABR starting rate and temporary network recommendations.

## B60–B69 — Stream recovery, audio and local tools

- **B69** — Preserve disconnect alerts if the notification task fails to start. Ignore late launch replies after shutdown and retain the original missing-video message.
- **B68** — Detect complete frames arriving without new decoder output. Request a reference frame and use the existing three recovery attempts. This requires FEC v1 and a responsive decoder. Discard Foundation menu actions from an earlier connection, including during closing animations.
- **B67** — Fix the time unit used for out-of-order audio recovery. Wait for parity before abandoning incomplete blocks and release queued packets immediately when a missing packet arrives. Local tests cover 5 and 10 ms packets, parity recovery and ordered delivery.
- **B66** — Detect packets arriving without a complete picture. Check the last delivered frame, request a reference frame and try to resume if playback stalls. This requires Foundation FEC v1 and a responsive system.
- **B65** — Add ZL aim, a single-line overlay, a configurable shortcut wheel and local zoom. Add TRRS gain and a peak meter. The wheel can mute an active microphone. Capture requires manual activation. Keep Native motion and 0 dB defaults. Offer a temporary fixed-rate profile after a network test.
- **B64** — On supported FEC v1 streams, request a reference frame after five seconds of video silence and report failure after ten. Share the three-attempt recovery limit. A docked test build recovered on its first attempt after a simulated read interruption. The regular build resumed the game from the app list.
- **B63** — Wait for receive and decode rates to recover before probing above the ABR starting rate. A slow source alone holds the target. The controller can still reduce bitrate and recover gradually. Docked playback reached two profile ceilings. A test build recovered from a simulated receive error. System freezes remain unresolved.
- **B62** — Label the requested target and invalidate stale decoder input, video FPS and latency readings. Verified in simulation. The docked interruption remains unresolved.
- **B61** — Retry rejected key releases on the same connection and discard them on reconnect. Handheld tests verified all four shortcut releases and game resume. The Windows microphone test confirmed audible TRRS input through CABLE Output.
- **B60** — Handle empty replies and require Foundation confirmation to launch, resume or quit. Preserve the active game ID when resuming from another shortcut. Verified the normal flow on a handheld Switch and simulated invalid replies locally.

## B50–B59 — Menus, keyboard and saved settings

- **B59** — Release X, Y, L and R when the keyboard closes or loses focus. Preserve short taps and avoid pressing a key twice when a finger is already holding it.
- **B58** — Release virtual keys and modifiers, stop local rumble and discard interrupted touches on focus loss. Require a fresh confirmation press when focus returns.
- **B57** — Verify new settings before replacing the previous file. Recover the last confirmed copy after an interrupted save and preserve an unreadable primary file.
- **B56** — Limit consecutive automatic restarts to three. A repeated frozen image cannot reset the counter. If playback keeps failing, show an alert and return to the list while leaving the game open on the PC.
- **B55** — Return to the app list correctly when a session ends with a modal window open. Wait for animations, close each window and keep the failure alert until acknowledged.
- **B54** — Show **Moonlight V+** in the launcher and on the home screen. Credit **XITRIX & zenaror** in the NRO and About tab. Keep the existing settings folder and pairings.
- **B53** — In mouse mode, release ZL and ZR clicks when opening the keyboard, closing the panel or losing focus. Require a fresh trigger press after an interruption.
- **B52** — Skip empty text draws in Deko3D. If vertex allocation fails, skip that batch and allow another attempt on the next frame. The B39 crash remains unexplained.
- **B51** — Retry a timed-out catalog read once after 500 ms for a previously loaded host and address. Share the retry between host and app queries. Release the input lock on close and never replay game commands.
- **B50** — Show a spinner while reconnecting, distinguish timeouts from other errors and ignore stale session replies. Display the error before returning to the app list.

## B40–B49 — Stream feedback, packet recovery and diagnostics

- **B49** — Stop reusing the previous block's FEC counters when an entire block of a large frame is missing. The client can now withhold a misleading loss-free report. Verified with a local video queue test.
- **B48** — Allow a bitrate cut under decoder pressure or a poor connection warning even when frame loss is at most 2%. Host feedback could previously suppress the reduction. Verified with simulated data.
- **B47** — Separate complete video **Frame data** without final padding from **Decoder input** bytes. Frame data requires FEC v1 and a recognized video header. Bitrate targets, ABR and decoding stay unchanged.
- **B46** — Fix double padding in TRRS Opus packets. The local transport test checks the received payload. B51 verified mute and unmute on the host.
- **B45a** — Check the NRO itself for the lab overlay before packaging. Explain ABR and FEC counters in the guides. B45a used the same executable as B45. Avoid both builds after an orange-screen freeze.
- **B45** — Distinguish a loss-free FEC window from an entirely missing frame. Separate missing indices in video blocks from gaps at decoder input. **Host** remains the default.
- **B44** — Use common-c counters for expected video data and parity packets, received and recovered audio packets, and unrecoverable audio blocks.
- **B43** — Drop focus references to removed widgets and retain the selected input action when shortcuts change. Release virtual keys on close. Include the Borealis NOTICE and SDK and UI library notices in local packages.
- **B42** — Preserve libnx thread-local storage compiler settings and register cleanup for GameStream error messages. Check both in the ELF. Avoid B38–B41 after a network error handling crash observed in B41. The B39 virtual keyboard crash remains unresolved.
- **B41** — Restore the video settings selected through **ZR** even when global settings exceed the supported restore range. Keep the limits at 1080p60 or Native up to 1× and 60 FPS.
- **B40** — Fall back to local ABR when the host returns HTTP 400 explicitly reporting disabled feedback for this client. If restoring bitrate fails after stopping ABR, retain the last confirmed target and keep ABR off on the next connection. Verified with local HTTPS and simulated replies.

## B30–B39 — Profiles, controls and frame pacing

- **B39** — Adjust 60 FPS queue timing to reduce repeated frames followed by drops. Short handheld HEVC tests at 720p60 showed fewer repeats and drops. Switching to 30 FPS and back kept the game open. Distribution stopped after a virtual keyboard crash.
- **B38** — Deliver connection results on the UI thread. Prevent stale replies from changing the next game or bitrate. Stop scheduling iOS indicator timers for Switch touch input. Verified launch, reconnect and return to the list on handheld hardware.
- **B37** — Reserve selector footers for shortcuts. Track input and draw intervals and cumulative times without changing frame pacing. Checked the selector and panel on handheld hardware.
- **B36** — Show time, network and battery on home and stream screens. Mark saved games with a **ZR** badge. Refresh the app list after a single quit request. B37 and B39 verified the list updates from the catalog and stream menu.
- **B35** — Recover profiles after interrupted file replacement and preserve earlier copies. Verified save and reopen on hardware and interruption handling in simulation. Avoid this build after a third system panic.
- **B34** — Fetch Super Commands from Favorites and check the game, command name and ID before sending. B37 verified cancellation and execution on a handheld Switch.
- **B33** — Retry pending touch cancellation when the queue accepts input again. Clear old gestures on reconnect. B39 verified pointer movement and scrolling on hardware.
- **B32** — Discard audio captured before unmute, reset Opus and show the input peak. B39 verified channel negotiation with transmission off pending user action.
- **B31** — Show draw and enqueue intervals, queue depth during scheduled repeats and resynchronization drops. Verified on handheld hardware with B35.
- **B30** — Wait for a stable, valid Native size for one second before reconnecting. Gate monitor and network shortcuts on current host support. Identify the primary display when reported. B35 verified the list on a handheld Switch.

## B20–B29 — Bitrate controls and connection tests

- **B29** — Reduce feedback at a stable ABR ceiling. Use local control if Foundation reports disabled ABR. Show packet loss before FEC recovery. B35 verified feedback timing on a handheld Switch.
- **B28** — Recall video settings by host and game with **ZR**. Offer a recent network recommendation for one session. Preserve the starting bitrate and ABR mode on reconnect. B35 verified the profile and prompt on hardware.
- **B27** — Add an in-session bitrate slider, ABR range preview, confirmation, cancellation and a shortcut to recall the saved value.
- **B26** — Adopt the Android V+ ranges for Balanced, Quality and Low latency. A manual change updates the starting bitrate without disabling the mode. Show the active controller and range.
- **B25** — Press **R** in the app list to test Foundation before streaming. Show download speed, HTTPS response time, variation and suggestions for 720p60 and 1080p60. Leave preferences untouched.
- **B24** — Open the brightness service on demand and release it after each use. Avoid B23 after a system panic during an ABR adjustment. The original cause remains unknown.
- **B23** — Default FEC to **Host** and offer **Adaptive** on compatible servers. Show the selection and last block percentage. Preserve the choice across profiles and reconnect to apply it.
- **B22** — Release the RTSP session URL after use. Preserve the previous app state on rejection and discard the temporary bitrate session name. Handle invalid or missing codec masks during discovery.
- **B21** — Show active custom profile values in the stream menu. **Restore profile** returns to supported starting settings, including automatic Native switching between handheld and docked modes.
- **B20** — Clear stale notices and counters on reconnect. Give ABR and the overlay complete samples with received and lost frames from the same interval. Include the gap between measurement windows in the input rate.

## B10–B19 — Foundation menu and host integration

- **B19** — Open the Foundation tab first on supported hosts in this build. Create tabs inside the session menu without storing global callbacks that reference a stream. Keep the original order elsewhere. B79 later made Options the first tab.
- **B18** — Build the dedicated Foundation tab on first focus. Restore the original Options tab.
- **B17** — Require an active audio section advertising Opus and the expected parameters for the same payload. Shorten the touchpad label to fit next to **Off**.
- **B16** — Add a cancellable 550 ms delay for Foundation profile changes with display management. Keep rendering responsive. Bitrate changes apply immediately.
- **B15** — Preserve the display selection during the host query preceding connection. Send video mode on resume to compatible virtual-display hosts even without a bitrate endpoint.
- **B14** — Share XML validation between bitrate and Super Command replies. Free partially read app and command lists on parsing errors.
- **B13** — Sample allocator and process memory every five seconds while detailed statistics are visible.
- **B12** — Log microphone negotiation and transmission. Add capture state and packet counts to telemetry. Leave Windows device selection unchanged.
- **B11** — Use physical Deko3D viewport dimensions so video and UI fill the TV when docked. Post-processing costs require separate measurement.
- **B10** — Add the MIC indicator, stop capture on connection failure and refresh the menu after reconnecting. Package the versioned shaders.

## B1–B9 — Initial integration

- **B7–B9** — Add on-demand TRRS input, native encrypted Opus transport, Precision Touchpad, Super Command confirmation, isolated build scripts and tests.
- **B5–B6** — Reconnect to switch video profiles, reset network counters and choose a monitor for each launch or resume.
- **B4** — Remove the experimental live reconfiguration path after a system panic. This build was excluded from distribution.
- **B3** — Add optional client-side ABR, SDP negotiation for forward error correction, RTP queue loss summaries and diagnostics. Keep artificial packet loss in separate test builds.
- **B1–B2** — Add discovery over paired HTTPS, per-session naming, manual bitrate changes and video byte counts. B2 also accepts earlier pairings without a stored public key.
