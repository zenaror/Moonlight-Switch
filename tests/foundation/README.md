# Switch 1 validation tools

`option_help.py` runs the help callbacks on the Switch 1 settings and overlay controls with a mock dialog. It checks the controller and touch paths, missing controls, both translations and the RCAS topic. `bitrate_preset.py` covers automatic updates after mode changes, old settings with the switch turned off, manual slider edits and native display changes.

`hosts.cpp` exercises the host model and Settings persistence in a temporary directory. It checks legacy addresses, distinct ports, one-session selection, per-host overrides, layout deletion, restoration and rollback on a failed write. `routes.py` runs the production selection and cache methods with simulated GameStream results. It covers automatic fallback, manual selection, pairing checks and late replies after removal.

`tools.cpp` checks ZL aim, physical stick mixing, subpixel movement, stale samples, touch-to-viewport transforms, gesture cancellation and shortcut selection including stick drift. `games.cpp` verifies display-specific temporary presets, route changes, resume, old profiles and invalid optional settings. `headset.cpp` checks gain and peak limiting on synthetic PCM and mute transitions without using an audio device.

`pacing.py` compares traces with and without frame interval sampling. `rtp_stats.cpp` checks 1% lows, host preparation time and unavailable fields. The Switch build runs `nro_labels.py` against the NRO to verify both overlay layouts, widget types, localized labels and home menu credits. These checks do not measure physical controllers, TRRS hardware or sustained throughput.

`fec.c` covers sequence gaps, frame counter rollover, duplicate and reordered blocks, partial loss, missing entire frames, and session resets. A skipped frame with no measurable packet loss must leave a gap in the summaries, while the local HUD retains the observed totals.

`fec_queue.c` sends synthetic RTP packets through a patched copy of the pinned common-c video queue. It removes individual packets and entire blocks from frames with two to four blocks. It checks the summary, frame gaps and delivery of the surrounding frames with the extension enabled and disabled, including losses across a sampling boundary. Initialize the recursive submodules, including nanors, before running the suite.

`audio_queue.c` exercises the actual RTP audio queue and parity codec with synthetic payloads and a virtual clock. It checks immediate in-order delivery across sequence rollover, fast recovery, all 24 data packet orders, release of queued packets across blocks, late parity and expiration with both 5 ms and 10 ms packets. No audio device is used.

`termination.c` runs the staged Switch termination path with a stubbed thread launcher. It checks one notification when both receiver threads report errors, normal shutdown, thread creation failure, and interruption before or during that failure. `connection.py` also exercises a late success or failure after a terminal event and verifies that the original no-video message survives. The client callback must defer all stop and retry work to the UI even if it runs directly on the receiver.

`video_timeout.c` runs the patched video receiver and ping loop with scripted reads, a stubbed sender and a test clock. It covers silence, continuous or intermittent partial traffic, static frames, non-keyframes, recovery on the last read, suspension before or after a keyframe request, a stop at the deadline, startup errors, a socket failure and the unnegotiated path. The queue reports completed frames through a stub. The fixture hands off to the same error code exercised by `profile.py`.

`frame_bytes.c` checks useful frame length on ordered RTP lists with one to three FEC blocks, full or short final fragments and genuine zero bytes. It covers unsupported headers, stale samples, reconnects and clock rollover. `rtp_stats.cpp` checks how the overlay shows valid and unavailable rates and hides the field without support.

`rtp_stats.cpp` checks the detailed HUD with the pinned common-c types, stub counters and the vendored fmt library. It distinguishes expected video packets, incoming audio packets, recovered audio data and failed audio blocks across reconnects.

`rtp_stats.cpp` also checks decoder input at startup, after a long pause, after a session reset and across a millisecond counter rollover. A measured zero remains distinct from a missing sample. `decoder.py` checks the age of the published snapshot. `pacing.py` verifies that repeated draws clear the previous delay and that fresh frames restore it.

Run `bash tests/foundation/run.sh` from the repository root for the local protocol and session tests. Use a C++17 compiler, GCC, Python 3, patch and development files for Expat, Jansson and OpenSSL. Run the upstream checks in `scripts/test_*.py` separately. Neither set measures the console.

`adaptive.cpp` checks the ABR range and sampling policy with 30 and 60 FPS requests, including uneven decoder publication intervals. It covers slower sources, one-sample spikes, loss under pressure, recovery up to the selected base and the return to full cadence. These inputs are synthetic.

`host_abr.py` runs the Switch launch and completion methods with a temporary profile store and a simulated host. It checks manual bitrate, FEC and display edits after a successful reconnect, rejected changes, loading, resume, different games, addresses and hosts, legacy profiles, temporary network settings, failed feedback, delayed replies, reset and explicit Off. `hosts.cpp` exercises the real settings file, sparse overrides for both tabs, invalid values, distinct hosts, local and remote routes, reset and SD write failure.

`games.cpp` exercises the real profile store in a disposable directory. It covers app and PC isolation, native scaling, approved starting rates, changed endpoints, stale probes, resume behavior, interrupted writes, invalid files and removing a single profile.

`settings_file.cpp` runs in a separate directory with synthetic settings. It temporarily lowers the test process's file size limit and injects errors during close, replacement and rollback. It checks recovery order, corrupt data, preserving leftovers and skipping unchanged writes. It never reads the user's settings.

`backlight.py` checks the Switch 1 Borealis patch with a mock service. It covers an unavailable backlight service, subsequent recovery and release after each access. It does not simulate system crashes.

`pacing.py` replays bursts, gaps and resynchronization through the frame queue with a synthetic clock. It compares the frame and depth at each draw with timing counters disabled and enabled, using both ownership paths. It also checks 45 combinations of 30, 59.94 and 60 Hz sources, arrival phases and jitter on a buffered 60 Hz display. It cannot measure GPU load or display latency.

`launch.py` passes synthetic server information and session responses to the client's GameStream functions. The HTTP adapter, bitrate probe and random bytes are stubs. It checks the absence of extra query parameters without negotiated support, separate display and bitrate support, fresh session names and the lifetime of the optional RTSP URL across repeated reconnects. It also checks missing, repeated and conflicting acknowledgments and the game ID when a shortcut resumes a different app. No server is contacted.

`headset.cpp` runs the actual capture thread with synthetic sample markers and stubs for audio input, Opus and transport. It checks pending buffers across mute, mute during an encode, capture format, setup failures, shutdown and retry. No audio device is opened.

`mic_transport.c` sends synthetic payloads of 1 through 1375 bytes to an ephemeral UDP port on loopback through the real sender and pinned common-c. It checks the header, timestamp rollover, payload after standard decryption, session restart, rejected sizes and missing negotiation. OpenSSL is the reference receiver. With Mbed TLS development files installed, set `TEST_MBEDTLS=1` to exercise both OpenSSL and the Switch's Mbed TLS sender path. This test opens no audio device and does not measure voice quality.

`contacts.cpp` checks that the touchpad tracks at most five contacts, sends lifts before slot reuse and retries failed cancellations within the active session. `touchpad.c` checks the wire format and the ordered queue.

`applist.cpp` and `command_session.py` test per-app menu discovery, changed IDs and labels, duplicate confirmation, cancellation, view destruction and lost acknowledgements. The command sender is a stub.

`connection.py` runs the connection, launch and touch paths against local workers. It covers out-of-order replies, cancellation before and during startup, a destroyed view, cache updates, error isolation and touch input without home indicator timers. The reconnect tests cover stale HUD text, spinner transitions, one dialog per failure and the separate no-video warning. `profile.py` checks the FEC and profile restart paths with timeouts, cancellation and stale results.

The same test runs the Switch 1 exit path against a simulated activity stack. It checks nested dialogs, pending animations, loss of focus, an unrelated full-screen activity, user acknowledgment of errors and preservation of the catalog underneath the stream.

`profile.py` also posts decoder and transport failures from worker threads. It exercises the automatic retry limit, two events for one connection, incomplete playback at 30, 40 and 60 FPS, repeated draws of the old frame, renewed playback, profile and FEC changes, sleep and a terminal stop without quitting the host app. It also checks both exit choices with a queued decoder restart, a pending completion and deferred recovery after sleep.

`decoder.py` feeds complete units to the Switch decoding method with scripted output at 30, 40 and 60 FPS. It covers zero-picture callbacks, intermittent errors, delayed and batched output, sleep, output on the deadline, the first keyframe request, a single queued restart and the unnegotiated path. It substitutes the codec and clock.

The sparse-input cases vary the interval from 500 ms to 10 s. They cover the former one-second boundary, unchanged pixels with fresh output, a picture just as the timeout expires, callbacks during loss of focus, suspension between and inside decode calls, a clock rollback and a gap longer than the receiver timeout. `profile.py` verifies that the streaming session forwards both focus transitions to the decoder.

For intervals across the ten-second boundary, `decoder.py` varies the delay by 1 to 499 ms. It checks a single queued restart during continuous rendering, output on the next call, inactive Foundation, a late, interrupted or stale render clock, clock reversal, a complete loss of focus and a suspended session. `profile.py` checks that render ticks continue on an empty queue and stop when the window is unavailable or the session is suspended.

`overlay_session.py` runs the Foundation tab callbacks against simulated controls. It changes the active session before a selection returns and again during dismissal, checks tab lifetime and verifies capabilities on refocus. It never contacts a host or opens a microphone.

`catalog.py` runs the Switch app list methods against local host and timer stubs. It verifies recovery from one read timeout, errors in both reads, a host change, input blocking, destruction during the wait and interaction with the poll after a quit. `session.cpp` checks host and route matching. `launch.py` and `connection.py` check that the transport timeout reaches the UI callback.

`focus.py` applies the Switch 1 patch to a temporary copy of the pinned Borealis files. It exercises input dispatch, focus restoration and keyboard removal with checked iterators, a mock view tree and a stub keyboard sender. It checks a saved focus from a removed view, actions changed by their own callbacks, the end of an interrupted touch and held keys on close. The focus loss cases check key releases, a rejected release and retry, stale taps, held confirmation and motor stop. The four shortcut cases use the client mapping and check extra taps, held buttons, rejected input, an overlapping touch and closing before the pulse ends. It cannot establish the cause of the B39 crash. It checks rejected releases after the keyboard closes, suppression of a new press behind a pending modifier, and a connection change with both a pending release and a visible keyboard.

`overlay_mouse.cpp` runs the Switch 1 mouse button handler against a local sender. It checks both triggers, swapped buttons, interrupted clicks, failed sends, duplicate releases and resuming with a trigger held. It does not connect to a PC or send physical input.

`vertices.py` runs the patched Switch 1 NanoVG vertex upload and flush paths against a checked memory pool and command ring. It covers empty text on startup, an empty batch after a draw, failed allocations, recovery, resizing, data reuse and the order of the wait and submission. GPU draw commands are replaced by a check of the vertex binding and its contents.

`deko_mapping.py` runs the Switch 1 video renderer’s binding and draw methods on the host. It simulates an exhausted descriptor table, missing frame data, a failed memory mapping, and rejected luma or chroma writes. It checks ring completion, draw counts, retry of both planes and reuse of a valid binding with and without post-processing. The simulated queue counts submissions without running GPU commands.

A refused final pass after a successful intermediate pass must keep the submission count unchanged. `pacing.py` covers a rejected picture later submitted on a hold, one skip on replacement, latency, 1% lows and queue resets. `profile.py` exercises the ten-second draw timeout and the common retry limit at 30, 40 and 60 FPS. It includes an unavailable window, suspension, a scheduler gap and a simultaneous worker request.

The renderer also runs at a simulated 60 Hz before a pause and 30 Hz afterwards. Both a completed measurement and a partial one must be discarded. The first fresh window contains seven submissions over 200 ms. The connection test checks that changing streams clears the per-second loss baseline. The profile test checks that suspending a session clears its display sample while keeping its cumulative network count.

`scripts/foundation-build.sh` also runs `python3 -B tests/foundation/switch_tls.py build/switch/Moonlight.elf` with devkitA64 on PATH. It checks both GameStream error functions in the linked Switch 1 binary for the libnx thread pointer helper and C++ destructor registration. Direct reads of TPIDR_EL0 here can crash the client on a network error. Check timeout handling and thread exit on the console separately.

`nro_labels.py` checks all populated title records and verifies that the staged translations are embedded in the Switch 1 NRO. It checks the app name, author credits and version placeholder and compares the other translation keys to the original resources.

Run the same fixtures with AddressSanitizer and UndefinedBehaviorSanitizer on Linux. For a separate ThreadSanitizer pass on the statistics producer and reader, use Clang with its compiler runtime installed.

```bash
SANITIZE=1 bash tests/foundation/run.sh
CXX=clang++ python3 -B tests/foundation/decoder.py -g -O1 -fsanitize=thread
CXX=clang++ python3 -B tests/foundation/connection.py -g -O1 -fsanitize=thread
```

## Paired HTTPS on Linux

Install the libcurl and OpenSSL development packages and the OpenSSL command-line tool in addition to the dependencies above. Run from the repository root.

```bash
python3 -B tests/foundation/https_loopback.py
SANITIZE=1 python3 -B tests/foundation/https_loopback.py
python3 -B tests/foundation/session_loopback.py
SANITIZE=1 python3 -B tests/foundation/session_loopback.py
```

Both scripts create temporary client and server identities, use loopback only and leave real pairings untouched.

`https_loopback.py` checks the Switch Foundation HTTP adapter, public key pin, probe size and nonce, cancellation, connection reuse and the order of bitrate and ABR requests. Only the specific disabled-controller response should switch a running ABR session to local control. The server also returns a valid XML body with a failed HTTP status to check that a failed bitrate restore stays visible.

`session_loopback.py` uses the GameStream HTTP adapter, XML reader and session functions. It tries an empty body, a missing acknowledgment, truncated XML and a valid reply for each of launch, resume and quit. It checks the 12 requests in order and verifies the game ID after each response. The bitrate probe, random bytes and logging are stubs. This test does not start a video stream.

## Controlled video packet loss

Use a disposable build directory for each client. Keep the two normal builds used for packaging and unmodified performance comparisons separate. The fixture discards incoming video packets **only on the receiver** for ten seconds, starting 45 seconds after the first packet in the process. It leaves audio, input, the host and the router alone. Restart the NRO for each run.

For the Foundation client, follow [the build instructions](../../docs/Foundation-integration.md#build-and-verify) on a clean checkout. Pass the resulting disposable `client/build/switch` directory to `loss-build.sh`. For the upstream control, use the same SDK and the following commands from the root of this branch. CMake 3.19 or newer is required for the test include. It copies one translation unit into the build tree and leaves the original common-c submodule untouched.

```bash
set -eu
repo=$(git rev-parse --show-toplevel)
control=$(mktemp -d)/client
git clone --no-checkout --no-hardlinks "$repo" "$control"
git -C "$control" switch --detach 5a53717d001ef2d42b1fc67911e59cb5956e6e7e
git -C "$control" submodule update --init --recursive --depth 1 --jobs 4 \
    extern/borealis extern/CImg extern/moonlight-common-c extern/mdns
export DEVKITPRO="$(realpath "${DEVKITPRO:?Set DEVKITPRO using scripts/foundation-sdk.sh}")"
export DEVKITA64="$DEVKITPRO/devkitA64"
export PATH="$DEVKITPRO/tools/bin:$DEVKITA64/bin:$PATH"
export SOURCE_DATE_EPOCH=1796752379 TZ=UTC
cmake -S "$control" -B "$control/build/switch" -DCMAKE_BUILD_TYPE=Release \
    -DPLATFORM_SWITCH=ON -DUSE_DEKO3D=ON \
    -DCMAKE_PROJECT_Moonlight_INCLUDE="$repo/tests/foundation/baseline-loss.cmake"
git -C "$control" restore --source=HEAD --worktree -- resources/shaders
cmake --build "$control/build/switch" --target Moonlight.nro -j4
build="$control/build/switch"
bash tests/foundation/loss-build.sh "$build" uniform
bash tests/foundation/loss-build.sh "$build" burst
sha256sum "$build"/TEST-ONLY-*.nro
```

The `uniform` pattern drops one in 25 packets. The `burst` pattern drops four consecutive packets per 100. The final group may be incomplete. Use identical scenes, display, codec, bitrate, wireless link and filters. Record whether ABR is enabled. Capture the frame gaps at decoder input and the local presentation counter before and after each window. Older clients label these gaps as network losses. Waiting for a reference frame or flushing a full decoder queue can also cause a gap. Check that the session stays connected. On Foundation, also observe the bitrate target, delivered video payload, FEC and the time until the target returns to its starting value. A sampled indicator can miss short events.

The injected runs compare clients under a repeatable packet discard pattern. They cannot measure link capacity, actual radio loss, traffic on the wire, or a user's perception of latency. The upstream instrumented NRO is a control for this experiment only. Use the unmodified upstream binary for normal playback comparisons.

**Never distribute a test fixture.** The script restores the copied C source after each build. Object files may still contain the fixture. Do not use this directory for release builds. Check hashes before removing the temporary NROs from the console. The packaging test checks exclusions for a lab marker, an instrumented queue and renamed binaries containing a lab overlay.
