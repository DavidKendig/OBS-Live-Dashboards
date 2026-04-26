# OBS Livestream Dashboards

A collection of themed, self-contained HTML dashboards designed to be used as **OBS Studio Browser Sources**. Each dashboard displays a countdown timer to the next scheduled livestream, links to streaming platforms, and transitions to a live indicator when the stream begins.

## Dashboards

### Guild Wars 2 Dashboard (`GW2LivestreamDashboard.html`)
A fantasy-themed dashboard inspired by Guild Wars 2, featuring a rotating background slideshow of concept art, gold accents, and the official GW2 logo. Counts down to **every Tuesday at 9 PM Eastern**.

### HITMAN Dashboard (`HitmanLivestreamDashboard.html`)
A sleek, tactical-themed dashboard with a crosshair target logo, scan line effects, red accent lighting, and barcode decorations. Counts down to **every Tuesday and the 1st & 3rd Thursday of each month at 9 PM Eastern**.

### Twitch / Game Night Dashboard (`TwitchLivestreamDashboard.html`)
A cyberpunk-styled dashboard with an animated canvas background (neon orbs, wave lines, shooting streaks), floating particles, and Twitch purple/neon green color scheme. Counts down to the **1st & 3rd Thursday of each month at 9 PM Eastern**.

## Features

- **Automatic Countdown Timers** — Each dashboard calculates the next scheduled stream in Eastern Time (handles EST/EDT automatically) and counts down to the second.
- **Live State Detection** — Dashboards transition from countdown to a "Now Livestreaming" indicator when the stream window begins, and display a "Thanks for Watching" message afterward.
- **Platform Links** — Each dashboard includes links to YouTube, Rumble, and Twitch channels.
- **QR Code** — A mobile-friendly QR code is displayed in the corner on desktop screens so viewers can easily pull up the page on their phones.
- **Seasonal Effects** — Snow falls during the Christmas season (December 18 - January 1).
- **Fully Self-Contained** — Each dashboard is a single HTML file with no build step. Fonts and icons are loaded from public CDNs.
- **Responsive Design** — Layouts adapt to different resolutions and screen sizes.

## How to Use in OBS Studio

### Adding a Dashboard as a Browser Source

1. **Open OBS Studio** and select the scene where you want the dashboard (e.g., a "Starting Soon" or "Be Right Back" scene).
2. In the **Sources** panel, click the **+** button and select **Browser**.
3. Give the source a name (e.g., "GW2 Countdown") and click **OK**.
4. In the Browser Source properties, choose **one** of the following methods:

#### Option A: Local File

1. Check the **Local file** checkbox.
2. Click **Browse** and navigate to the `.html` file you want to use (e.g., `GW2LivestreamDashboard.html`).
3. Set the **Width** and **Height** to match your canvas resolution (e.g., `1920` x `1080`).
4. Click **OK**.

#### Option B: URL (if hosted)

If you host the HTML files on a web server or GitHub Pages:

1. Leave the **Local file** checkbox unchecked.
2. Paste the URL into the **URL** field (e.g., `https://yourdomain.com/GW2LivestreamDashboard.html`).
3. Set the **Width** and **Height** to match your canvas resolution (e.g., `1920` x `1080`).
4. Click **OK**.

### Recommended OBS Settings

| Setting            | Value                  |
|--------------------|------------------------|
| **Width**          | `1920`                 |
| **Height**         | `1080`                 |
| **FPS**            | `30` (or match canvas) |
| **Custom CSS**     | *(leave empty)*        |
| **Shutdown source when not visible** | Checked |
| **Refresh browser when scene becomes active** | Checked |

> **Tip:** Enabling "Refresh browser when scene becomes active" ensures the countdown timer resyncs every time you switch to the scene.

### Using as a Full-Screen Scene

For a "Starting Soon" or "BRB" screen, make the Browser Source fill the entire canvas:

1. After adding the source, right-click it in the Sources panel.
2. Select **Transform** > **Fit to screen**, or press **Ctrl+F**.
3. The dashboard will now fill your entire stream output when that scene is active.

## Customization

Since each dashboard is a single HTML file, you can easily customize them:

- **Stream Schedule** — Edit the JavaScript countdown logic to change the target day/time.
- **Channel Links** — Update the YouTube, Rumble, and Twitch URLs and usernames in the HTML.
- **QR Code** — Change the URL parameter in the QR code `img` tag to point to your own page.
- **Colors & Fonts** — Modify the CSS `<style>` block to match your branding.
- **Background Images** — (GW2 dashboard) Swap out the background slideshow image URLs.

## Streaming Channels

- **YouTube** — [@SwampDogLivestreams](https://www.youtube.com/@SwampDogLivestreams)
- **Rumble** — [@SwampDogGames](https://rumble.com/c/swampdoggames)
- **Twitch** — [@SwampDogGames](https://www.twitch.tv/swampdoggames)

## License

This project is licensed under the [MIT License](LICENSE).

**Disclaimer:** The Guild Wars 2 dashboard is a fan project and is not affiliated with ArenaNet or NCSOFT. Guild Wars 2 content and assets are trademarks of ArenaNet, LLC. The HITMAN dashboard uses the HITMAN logo and is not affiliated with IO Interactive.
