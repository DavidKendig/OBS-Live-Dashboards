# OBS Live Dashboard

Copyright © 2026 David Kendig. Free software under the [GNU Affero General Public License v3.0](LICENSE).

A Windows app for running a stream in **OBS Studio**. The **Pre/Post Stream** tab sets the broadcast times for a collection of themed countdown dashboards. The **Livestream** tab controls a webcam feed with the background removed. The **BRB** tab runs the be right back screen and its timer. The **Chatstream** tab is a work in progress and does nothing yet. The dashboards also work on their own as OBS local files.

## Use the app

Build it once with [`Build.ps1`](#build-and-check), then open **OBS Live Dashboard.exe**. Keep it in this folder beside the dashboards, DLLs, `models`, `web`, `assets`, `Music` and `.local`. Keep it open while streaming. You can minimize it.

### Pre/Post Stream

1. Pick a **Dashboard**. The preview shows it before, during and after the stream. OBS switches to the picked dashboard right away, even on air.
2. Choose the date and time of the **Current stream** and the **Next stream** in Eastern time, then a **Stream length** in 15-minute steps. When that time is up, the dashboard switches from live to post-stream and counts down to the next stream.
3. Choose **Save schedule**. All dashboards share it. Browser sources already open in OBS update within a few seconds.
4. Choose **Copy source URL**. In OBS, add a **Browser** source, leave **Local file** unchecked, paste the URL and set **1920 × 1080**. You only do this once. The source follows the picked dashboard and covers every phase. The app shows **Source connected** when OBS is reading it.

The post-stream screen stays up for the rest of the day and for at least six hours. After that the page returns to a plain countdown. The app must be running when OBS loads a copied URL. A page that is already loaded keeps counting if the app closes, and follows your picks again when the app is back. HTML files added to this folder appear in the list the next time the app opens.

### Livestream

1. Select a camera, open its privacy shutter and choose **Start camera**. Allow a few seconds for the first frame.
2. Choose **Copy source URL** on this tab and add it to OBS as a **Browser** source at **1920 × 1080** and **30 fps**. The app shows **Source connected** when OBS is reading the feed.
3. Check the preview before going live. Use OBS for your microphone, game audio, recording and streaming.

Under **Dashboard**, choose what appears behind you. The source URL stays the same, and OBS follows the change.

- **Traveller**, **Path of Exile 2** and **Twitch Rochester Skyline** play the dashboard's animated artwork without its countdown and links.
- **Transparent (no background)** sends only you to OBS. Place the source above your game capture or another scene. **Head only** follows your face and hides everything below your chin. Turn it off to show your whole outline. The checkerboard in the preview marks the see-through area.

**Stop camera** releases the webcam and removes the person from the output. The background keeps running. Closing the app also ends capture. The app always opens with the camera off.

- **Mirror video**, **Zoom**, **X axis** and **Y axis** apply to the person. X moves left and right, and Y moves down and up. The backdrop stays in place. Zoom in before moving up to keep the bottom of the camera image out of view.
- **Edge cleanup** removes faint areas along the cutout. Lower it if hair or clothing disappears. Good front lighting and separation from the wall help.
- The Path of Exile 2 backdrop has weather controls. **Auto** follows the dashboard's seasonal weather and reduced motion preference. **Rain** and **Snow** pick an effect explicitly. **Still** pauses all motion. Lightning can be switched off separately.
- Double-click the preview to enlarge it. Press **Esc** to return. Adjustments persist locally. To change devices, stop capture and select another camera.

### BRB

1. Pick a **BRB screen**. The preview shows what OBS shows.
2. Choose **Copy source URL** on this tab. In your BRB scene, add a **Browser** source, leave **Local file** unchecked, paste the URL and set **1920 × 1080**. You only do this once.
3. Choose **5**, **10**, **15** or **20 min**, or enter a **Custom time** such as `12` or `7:30` and choose **Start**. The timer starts right away. Then switch to your BRB scene in OBS.

Another quick time restarts the timer, and **Stop timer** leaves the screen up without a countdown. When time is up, the screen says so for 10 minutes. A running timer carries on if you close the app or pick another screen.

#### Add a BRB screen

Add a page to this folder with a name that starts with `BRB`, such as `BRBCampfire.html`, and reopen the app. It appears in the list as Campfire. Load `brb-timer.js` in the page to get the timer:

```html
<h1 id="time"></h1>
<script src="brb-timer.js"></script>
<script>
  // state is idle, running or done. time is the countdown, such as 04:59.
  BreakTimer.watch(({state, time}) => {
    document.getElementById('time').textContent = {idle: 'Back soon', running: time, done: "We're back!"}[state];
  });
</script>
```

A BRB page also works in OBS as a local file without the app. It then counts down 10 minutes each time it loads.

### Connect an AI assistant

The app includes an [MCP](https://modelcontextprotocol.io) server. Choose **Connect an AI assistant** at the bottom of the window to copy the setup with the right path filled in. For Claude Code it looks like this.

```powershell
claude mcp add --scope user obs-live-dashboard -- "C:\path\to\OBS Live Dashboard.exe" --mcp
```

For Claude Desktop and other MCP apps, add this to their configuration file and restart them.

```json
{ "mcpServers": { "obs-live-dashboard": { "command": "C:\\path\\to\\OBS Live Dashboard.exe", "args": ["--mcp"] } } }
```

| Tool | What it does |
| --- | --- |
| `get_status` | Reads the schedule, its current phase, the break timer and the camera state |
| `list_dashboards` | Lists the dashboards, the picked one, the BRB screens and the OBS URLs |
| `select_dashboard` | Picks the dashboard that OBS shows |
| `set_schedule` | Sets the current stream, next stream and length |
| `start_break`, `stop_break` | Runs the timer on the BRB screen |
| `start_camera`, `stop_camera`, `refresh_cameras` | Controls the webcam |
| `adjust_camera` | Sets the background, head only, X, Y, zoom, edge cleanup, mirror, weather and lightning |

Keep the app window open. The assistant starts the program a second time with `--mcp`, which passes requests to the open app over stdin and stdout. The window shows changes as they happen and keeps any schedule edits you have not saved. A connected assistant can turn on your webcam. To disconnect every assistant, remove it from their settings. The key they use is in `.local/mcp.key`. Keep it private.

### Troubleshooting

| Symptom | What to check |
| --- | --- |
| No camera or access denied | Check Windows Settings → Privacy & security → Camera → Let desktop apps access your camera. Close other apps or OBS capture sources using that webcam, then refresh the camera list. |
| Only the background appears | Check **Start camera**, the lens cover, room lighting, and the preview. The model can miss people or misclassify parts of the room. Check the preview before broadcasting sensitive content. |
| Blank or disconnected OBS source | Start OBS Live Dashboard first. Switch away from the scene and back or refresh the browser source in OBS. Use **Copy source URL** again if you changed the local key. |
| Head only shows the whole outline | The app has not found a face yet. Look at the camera and check the lighting. |
| Low frame rate | The lower-right status shows DirectML or CPU while active. CPU fallback can be slower. Reduce GPU load, minimize the app or use **Still**. |
| Missing Windows components | Install the x64 Visual C++ runtime, Microsoft Edge WebView2 Runtime and, on Windows N, the Media Feature Pack. |

## Edit the schedule by hand

Keep [`StreamSchedule.txt`](StreamSchedule.txt) and [`stream-schedule.js`](stream-schedule.js) beside the dashboard HTML files. The app writes `StreamSchedule.txt` for you. Without the app, edit that file in a text editor such as Notepad and save it. Dashboards open in OBS pick up the change within a few seconds. Elsewhere, refresh the page.

For two specific broadcasts, enter both dates and times in **Eastern time**. For example, the following schedule starts on December 15 at 9 PM, shows the live indicator for an hour, then counts down to December 17 at 8:30 PM.

```text
Start = "2026-12-15 9:00 PM"
Next = "2026-12-17 8:30 PM"
LiveMinutes = 60
```

- **Daily schedule** — A time alone, such as `Start = "9:00 PM"`, with `Next = ""` repeats nightly. Saving from the app replaces it with the dates shown there.
- **One broadcast** — Enter a date and time in `Start` and leave `Next = ""`. After the final live window the pages show that the next broadcast is still to be announced.
- **Two broadcasts** — Keep the quotes and use `YYYY-MM-DD` with either `8:30 PM` or `20:30`. A time without a date means today for `Start` and the day after `Start` for `Next`. Include both dates to keep the same schedule across reloads on different days.
- **Live window** — Set `LiveMinutes` to a whole number from 1 to 1440. The indicator follows the schedule independently of OBS broadcast status. A projected second broadcast gets its own live window.

For hosted pages, publish both supporting files and the `assets` folder alongside the HTML, then upload the updated text file whenever the times change. For direct desktop browser previews, use a trusted copy of the schedule file because the browser loads its settings as a local script.

## Dashboards

### Traveller and Space Bar

Open [the scene preview](assets/traveller-preview.html) to browse the five views with the bottom tabs or keys **1–5**. The preview leaves the active OBS sources alone.

- In **Pre/Post Stream**, select **Traveller**. The [orbital dashboard](TravellerLivestreamDashboard.html) follows the shared schedule from countdown through live and post-show.
- In **Livestream**, select **Traveller** to put the animated courier and planet behind the camera feed. The camera stays off until you start it.
- In **BRB**, select **Space Bar**. The [bar scene](BRBSpaceBar.html) follows the app’s timer. Opened as a standalone local file, it counts down ten minutes. The smiling android leads the toast from behind the counter. The five guests join in one by one. Keep all six `crew-*.webp` files with `space-bar-stage.webp` in the `assets` folder.

Keep the `assets` folder, `brb-timer.js`, `stream-schedule.js` and `StreamSchedule.txt` alongside these two pages. Both scenes work offline and support reduced motion.

### Twitch Rochester Skyline ([`TwitchRochesterDashboard.html`](TwitchRochesterDashboard.html))
The Rochester, NY skyline stands against a neon sunset, with its lights and reflections moving on the water. A large game controller floats above the countdown, and fireworks go off when the scheduled broadcast starts.

The artwork is drawn in code. The fonts and QR code are embedded. Keep both shared schedule files beside the HTML for offline use in OBS. Set `ANIMATE_CITY = false` to stop the animated skyline or `SHOW_QR = false` to hide the QR code. The browser's reduced motion setting also stops the animations.

## Features

- **Automatic Countdown Timers** — Each dashboard calculates the next scheduled stream in Eastern Time (handles EST/EDT automatically) and counts down to the second.
- **Live State Detection** — Dashboards transition from countdown to a "Now Livestreaming" indicator when the stream window begins, and display a "Thanks for Watching" message afterward.
- **Platform Links** — Each dashboard includes links to YouTube, Rumble, and Twitch channels.
- **QR Code** — A mobile-friendly QR code is displayed in the corner on desktop screens so viewers can easily pull up the page on their phones.
- **Seasonal Effects** — Snow falls during the Christmas season (December 18 - January 1).
- **No Build Step for Dashboards** — Open a dashboard directly from the folder. Some themes load fonts, icons or artwork from public CDNs.
- **Responsive Design** — Layouts adapt to different resolutions and screen sizes.

## How to Use in OBS Studio

### Adding a Dashboard as a Browser Source

1. **Open OBS Studio** and select the scene where you want the dashboard (e.g., a "Starting Soon" or "Be Right Back" scene).
2. In the **Sources** panel, click the **+** button and select **Browser**.
3. Give the source a name (e.g., "Pre-stream Countdown") and click **OK**.
4. In the Browser Source properties, choose **one** of the following methods:

#### Option A: Local File (works without the app)

1. Check the **Local file** checkbox.
2. Click **Browse** and navigate to the `.html` file you want to use (e.g., `TwitchRochesterDashboard.html`).
3. Set the **Width** and **Height** to match your canvas resolution (e.g., `1920` x `1080`).
4. Click **OK**.

#### Option B: URL

Paste the URL copied from OBS Live Dashboard with **Local file** unchecked. The app must be running.

If you host the HTML files on a web server or GitHub Pages:

1. Leave the **Local file** checkbox unchecked.
2. Paste the URL into the **URL** field (e.g., `https://yourdomain.com/TwitchRochesterDashboard.html`).
3. Set the **Width** and **Height** to match your canvas resolution (e.g., `1920` x `1080`).
4. Click **OK**.

### Recommended OBS Settings

| Setting            | Value                  |
|--------------------|------------------------|
| **Width**          | `1920`                 |
| **Height**         | `1080`                 |
| **FPS**            | `30` (or match canvas) |
| **Custom CSS**     | *(leave empty)*        |
| **Shutdown source when not visible** | Checked for local files, unchecked for URLs copied from the app |
| **Refresh browser when scene becomes active** | Checked for local files, unchecked for URLs copied from the app |

> **Tip:** Sources that use a URL from the app stay in step by themselves. Leaving both options unchecked keeps the right page ready before you switch to the scene.

### Using as a Full-Screen Scene

For a "Starting Soon" or "BRB" screen, make the Browser Source fill the entire canvas:

1. After adding the source, right-click it in the Sources panel.
2. Select **Transform** > **Fit to screen**, or press **Ctrl+F**.
3. The dashboard will now fill your entire stream output when that scene is active.

## Customization

- **Stream Schedule** — [Set both broadcast times in the app](#prepost-stream).
- **Channel Links** — Update the YouTube, Rumble, and Twitch URLs and usernames in the HTML.
- **QR Code** — Change the URL parameter in the QR code `img` tag to point to your own page.
- **Colors & Fonts** — Modify the CSS `<style>` block to match your branding.

## Local processing and files

Media Foundation handles camera input. ONNX Runtime runs Robust Video Matting using DirectML with a CPU fallback. The C++ worker keeps recurrent state between frames and discards it on stop. For the head only view, the Windows face detector finds your face on this PC, and the outline carries it through frames where you look away. The worker sends a masked full-size JPEG and corresponding 960 × 540 alpha plane together. The preview and OBS use the same canvas compositor. Slow readers skip to the latest frame. The app does not record video or capture audio.

The HTTP server listens only on `127.0.0.1:17863`. The source URL gives read access to the live output from this PC. The dashboard URLs share its private key. Keep them private along with `.local/output.key`, `OBS Live Dashboard.json`, and any OBS collection exports or backups containing it. The app uses a separate, temporary control URL. Camera settings are in `.local/scene.json`, the picked dashboard is in `.local/dashboard.txt`, the BRB screen and timer are in `.local/brb.json` and the schedule is in `StreamSchedule.txt`. Keep the original output key across rebuilds to retain the OBS connection.

## Build and check

Close OBS Live Dashboard and any AI assistant connected to it before rebuilding. Use Visual Studio 2026 or 2022 Build Tools with Desktop development with C++, the Windows SDK and the Visual Studio CMake component. From PowerShell, run

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\Build.ps1
```

The script fetches pinned packages and model weights on first build, checks their SHA-256 hashes, builds C++20 for x64 and stages the executable and DLLs here. The webcam pipeline runs without Python. The downloaded packages are cached in `deps`. Run `tools/Import-Dashboard.ps1` to refresh the camera weather animation. Run `tools/Setup-OBS.ps1` to export a scene collection with the camera source for **Scene Collection → Import** in OBS.

With the app closed, use these local diagnostic commands. The first checks the server, dashboards, device enumeration, CPU and DirectML using synthetic data. The second briefly turns on the first camera and exercises the output endpoint. Both write only a text report to `.local/test.txt`.

```powershell
Start-Process '.\OBS Live Dashboard.exe' -ArgumentList '--self-test' -WindowStyle Hidden -Wait
Get-Content .local\test.txt
Start-Process '.\OBS Live Dashboard.exe' -ArgumentList '--camera-test' -WindowStyle Hidden -Wait
Get-Content .local\test.txt
```

## Artwork and music

The public GitHub repository leaves out the image files, the music and the built app. The Twitch Rochester Skyline dashboard is complete because its artwork is drawn in code. The app and the other dashboards still run without them and show plain backgrounds. To use your own artwork, add files at the paths marked as left out. Git ignores them there.

| File | Used by | On GitHub |
| --- | --- | --- |
| `assets/citadel.webp` | Path of Exile 2 dashboard and camera backdrop | Left out |
| `assets/poe2-logo.png` | Path of Exile 2 dashboard | Left out |
| `BRBTavern.png` | Tavern BRB screen | Left out |
| `assets/traveller-orbit.webp` and `assets/traveller-courier.webp` | Traveller dashboard and camera backdrop | Left out |
| `assets/space-bar-stage.webp` and `assets/crew-*.webp` | Space Bar backdrop and six separate character sheets for the toast | Left out |
| `src/stream.ico` | App icon, read when building | Left out |

## Credits

Background removal uses [Robust Video Matting](https://github.com/PeterL1n/RobustVideoMatting) MobileNetV3 FP32. The upstream project is GPL-3.0. The C++ stack includes Microsoft ONNX Runtime, DirectML, WebView2, cpp-httplib and nlohmann/json. See [licenses](licenses/) for upstream terms and notices. Review those terms if distributing a build.

## Streaming Channels

- **YouTube** — [@SwampDogLivestreams](https://www.youtube.com/@SwampDogLivestreams)
- **Rumble** — [@SwampDogGames](https://rumble.com/c/swampdoggames)
- **Twitch** — [@SwampDogGames](https://www.twitch.tv/swampdoggames)

## License

Copyright © 2026 David Kendig. See [NOTICE](NOTICE).

OBS Live Dashboard is free software. You can redistribute it and modify it under the terms of version 3 of the [GNU Affero General Public License](LICENSE) as published by the Free Software Foundation. It comes with no warranty. If you run a modified version for others over a network, you must offer them its source code.

The license covers this project's own code. Third-party components keep their own terms, listed under [Credits](#credits). The embedded fonts use the SIL Open Font License. Game names, logos and artwork belong to their owners and are not licensed here.

**Disclaimer:** This is an unofficial fan project. It is not affiliated with or endorsed by the owners of any game names, logos or artwork in this repository. Those remain the property of their owners.
