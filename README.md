### v1.0.8
- **Add-on Options & Deletion Safeguards**: Moved add-on deletion to the controller Options button with a dedicated pop-up menu and follow-up confirmation modal ("Are you sure you want to delete this add-on?").
- **Official Trailers & In-App Previews**: Integrated movie and TV show official trailers into the Details screen with on-screen preview cards, dedicated "Play Trailer" buttons, and Triangle (△) shortcut.
- **Resume vs Restart Playback**: Added playback options prompt allowing users to choose between resuming from where they left off or restarting from the beginning (0:00).
- **Fine-Tuned Next Video Popup**: Added settings slider to configure next episode autoplay popup duration in 1-second intervals (3s–60s).
- **Comprehensive Subtitle Customization**: Added settings for subtitle size (Small, Normal, Large, Extra Large), text colors (Crisp White, Cinema Yellow, Electric Cyan, Light Green, Warm Gold), border/outline styles (Translucent Box, Solid Black Box, Text Outline & Shadow, Minimal), and timing delay offset (-10.0s to +10.0s in 0.1s / 100ms intervals).

# Stremio PS4

<img src="sce_sys/icon0.png" alt="Stremio PS4 icon" width="160">

An unofficial, native [Stremio](https://www.stremio.com) client for
jailbroken PlayStation 4 consoles. It's designed for the TV and the
DualShock 4, and plays the streams from your Stremio add-ons on the console
itself.

## Features

- **Sign in with a QR code:** scan it with a phone that's logged in to
  Stremio. No typing on the TV.
- **Home:**
  - Continue watching, with progress and new-episode badges.
  - Rows from your add-on catalogues.
- **Search** across all your add-ons, with an on-screen keyboard.
- **YouTube:** anonymous video and playlist/album search, public playlist ID
  or URL loading, and supported on-demand playback, even before signing in to Stremio.
  Search defaults to videos. Select the on-screen Filter key to cycle through
  Videos (relevance), Popular videos (view count), Playlists, Videos and playlists,
  and Playlist ID / URL. Changing filters reruns the current search.
  Scroll near the end to load more results; search is bounded to 200 results
  and 20 pages per type (at most 30 items per response). Repeated tokens or
  oversized pages stop pagination rather than silently skipping results.
  ABC changes letter case. Press L2 for the PS4 system keyboard
  when entering a URL. Search opens a full-width result grid; press Circle
  to edit the search, or return from an open playlist to its results.
  Choose a playlist, then a video;
  following entries play automatically.
- **Library:** everything in your Stremio library as a poster grid, filtered
  by type and sorted by recently watched, name or most watched. Add or
  remove titles from their details page with △.
- **Details:** description, seasons and episodes, and every stream your
  add-ons offer, with a filter to show one add-on's streams at a time.
  Torrent streams from Torrentio show their size and seeders, coloured by
  how quickly they are likely to start (green 15+, amber 5–14, red under 5).
- **Torrent streams play on the console itself,** with no streaming server
  or PC. A built-in engine downloads the pieces in playback order into
  memory, and shows its progress (peers, speed) while loading.
- **Player:**
  - Plays MKV and MP4, H.264, HEVC (including 10-bit), AAC, AC3/E-AC3, DTS
    and more. Decoding is done in software with FFmpeg, and it handles
    1080p.
  - The screensaver downloads a visually reviewed collection of Wikimedia
    Commons images. Settings can disable categories or exclude individual
    images and show their source and license. Saved images work offline; a
    bouncing clock is shown when none are available.
  - Subtitles embedded in the video (text and Blu-ray/DVD image subtitles)
    or from subtitle add-ons such as OpenSubtitles.
  - Audio track selection.
  - Remembers your subtitle and audio languages.
  - Optional SponsorBlock skipping for external YouTube playback; it is off by
    default and requires explicit consent in Settings. When enabled, the app
    queries SponsorBlock with the YouTube video ID. SponsorBlock API/database
    data is attributed to [SponsorBlock](https://sponsor.ajay.app/) and licensed
    under [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/);
    see its [API/database license and terms](https://github.com/ajayyy/SponsorBlock/wiki/Database-and-API-License).
    This app includes an integration only; SponsorBlock code and its database
    are not bundled.
- **Synced with your account:** watch progress is saved to your Stremio
  library, so you can continue on any device.
- **Add-on recovery:** if account add-on sync fails, previously saved local
  add-ons remain available. Changes made while sync is unavailable are local
  only; a locally removed add-on may reappear when account sync recovers.
- **Appearance:** In the theme studio, select a color and press Cross to open
  the saturation/brightness square. Use the D-pad or left stick to move,
  L2/R2 for hue, L1/R1 for larger hue steps, and Square for fine/coarse
  adjustment. Cross confirms the color; Circle cancels it. In the studio,
  Square shows advanced roles, Triangle resets, R2 applies, and Circle
  cancels. Low-contrast palettes cannot be applied; subtitles stay separate.
  UI and Home row scales range from 70% to 105%; older saved values outside
  that range are clamped. Display & Interface also offers centered overscan
  presets for televisions that crop the edges.
  The Home, Discover and Library headers recede while scrolling; navigate
  back up to their controls. The dock reappears when focused or switching tabs.
  Settings groups subtitles separately from playback, alongside display,
  screensaver, storage, and account options.

The screensaver only accepts exact image bytes listed in
`src/core/curated_wallpapers.h`; it does not automatically add search results.
To update the collection, visually review the complete image for people,
verify its reuse license and attribution, then pin the reviewed download's hash
and provide its source, license and any changes. Changed remote bytes are
rejected until reviewed again.
Cars have their own screensaver category; the Porsche 944 image is fitted
without cropping and may have black bars on widescreen displays. Five wide
source images are 1920 pixels across but less than 1080 pixels tall, so
they are upscaled when filling the display.

## Requirements

- A jailbroken PS4 or PS4 Pro running [GoldHEN](https://github.com/GoldHEN/GoldHEN).
  Playback was previously tested on firmware 11.02. Firmware 5.05 has
  reported add-on and playback failures and requires further testing; support
  for other firmware versions has not been verified.
- A Stremio account with add-ons that provide **torrent streams** (e.g.
  Torrentio) or **direct (HTTP/HTTPS) streams** (e.g. a debrid service).

## Installing

1. Download `stremio-ps4-<version>.pkg` from the
   [releases](../../releases), or [build it yourself](BUILDING.md).
2. Copy it to the console, for example with GoldHEN's FTP server, into
   `/data/pkg/`.
3. Install it with GoldHEN's Package Installer.
4. Open **Stremio PS4** and scan the QR code.

## Controls

| Button | Action |
|---|---|
| D-pad | Move |
| × | Select / play-pause |
| ○ | Back |
| L1 / R1 | Previous / next tab (Home, Discover, Search, YouTube, Library, Add-ons, Settings); on a details page, the add-on filter |
| □ (Stremio sign-in) | Open YouTube without signing in |
| △ / □ / ○ (YouTube keyboard) | Space / backspace / clear query |
| ◀ ▶ (in the player) | Seek 10 s (presses add up) |
| ▲ / OPTIONS (in the player) | Volume / audio and subtitles |
| ▼ (YouTube player) | Slide up related videos; ◀ ▶ choose and × plays |
| L1 / R1 (YouTube playlist) | Previous / next playlist video |

## Limitations

- **Torrents are download-only:** the app never uploads or seeds. Pieces
  are kept in memory (about 200 MB at most), not on disk, so going back
  more than a few seconds, or to a part watched long ago, downloads it
  again. Torrents with few reachable peers can take 10–20 s to start.
- **Seeders and size only show for Torrentio.** The app reads them from the
  stats line Torrentio adds to each stream; streams from other add-ons show
  their own text, without the badge.
- **YouTube playback is limited** to public on-demand videos with direct
  H.264/AAC streams up to 720p, either separate video and audio or a muxed MP4.
  Separate streams use the FFmpeg player even if the hardware player is selected.
  YouTube may restrict individual videos, clients, or networks; age-gated,
  ciphered, unsupported-format and live/HLS videos remain unavailable.
  Playlist listings load up to 5,000 entries across at most 250 pages; large
  lists can take time to load. Private playlists and YouTube account sign-in
  are not supported. Playlist IDs are case-sensitive.
- **YouTube ads and sponsorships:** direct media playback is not an ad blocker.
  SponsorBlock can skip community-reported sponsor segments only when enabled
  with consent in Settings; the service receives the YouTube video ID and your
  IP address. Queued lookups are cancelled when you opt out, but a request
  already in progress cannot be recalled.
- **Non-Latin subtitles** (Arabic, Hebrew, Persian, Chinese, Japanese,
  Korean, Hindi and other Indic scripts, Thai...) are drawn with bundled Noto
  fonts and shaped with HarfBuzz. Files in legacy encodings are converted
  using the subtitle's language. Styling (ASS colours, positions) isn't kept.

What's planned next is in [docs/ROADMAP.md](docs/ROADMAP.md).

## Building

See [BUILDING.md](BUILDING.md). `./build.sh ps4` builds the package
reproducibly in Docker. The technical background is in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Contributing

Bug reports and pull requests are welcome; see
[CONTRIBUTING.md](CONTRIBUTING.md).

## License

Stremio PS4 is free software, licensed under the
[GNU General Public License v3.0](LICENSE). It bundles FFmpeg (LGPL 2.1),
HarfBuzz (MIT), the Inter and Noto fonts (SIL Open Font License) and stb
(public domain), and parts of
its logic are ported from stremio-core (MIT, © 2019 SmartCode OOD); see
[BUILDING.md](BUILDING.md#licences-of-bundled-components).

## Disclaimer

This project is not affiliated with, endorsed or sponsored by Stremio (Smart
Code OOD) or Sony Interactive Entertainment. "Stremio" is a trademark of
Smart Code OOD; "PlayStation", "PS4" and the PlayStation button symbols are
trademarks of Sony Interactive Entertainment Inc. They are used only to
describe what this app works with.

Stremio PS4 is homebrew for jailbroken consoles. Running it is at your own
risk. It uses Stremio's public API and add-on protocol, and it doesn't host
or provide any content. What you watch comes from the add-ons you install.
