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
- **Discover:** browse add-on catalogues and use their available filters.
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
- **Add-ons:** browse installed, official and community sources, install
  available add-ons and remove installed ones with a confirmation.
- **Details:** description, seasons and episodes, and every stream your
  add-ons offer, with a filter to show one add-on's streams at a time.
  Torrent streams from Torrentio show their size and seeders, coloured by
  how quickly they are likely to start (green 15+, amber 5–14, red under 5).
  Details can also show trailers, cast and recommendations when available.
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
  - Remembers subtitle and audio languages; subtitle size, color, style,
    position and timing are adjustable.
  - Resume or restart, optional next-episode autoplay with a configurable
    countdown, and an intro-skip prompt when matching timing data is available.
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
- **Settings and updates:** adjust language, display, playback, subtitles,
  screensaver and image disk cache settings. The updater can check GitHub
  Releases and download an available package for installation through
  GoldHEN; it does not install the package itself.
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

## Changes since 1.5.2

The following summarizes the source changes through **1.7.1**, not a list of
GitHub releases for every intermediate development version:

- Added anonymous YouTube search, supported separate video/audio playback,
  public playlist and album search, playlist navigation and related videos.
  Search filters, paging and the full-width results grid followed.
- Expanded add-on management, details, library, player and subtitle controls,
  including autoplay, intro prompts, trailers, language selection and image
  disk-cache settings. YouTube activity is kept separate from Stremio watch
  progress and library history.
- Added theme presets and the custom color studio, the curated screensaver,
  TV overscan controls and the 70–105% scale range. Browsing headers and
  dock recede while scrolling, with content viewports expanding into the
  available space.
- Improved error handling, image conversion, player and network worker cleanup,
  and startup diagnostics. These changes do not establish that all freezes
  or startup delays are resolved on PS4.
- In 1.7.1, restore previously saved local add-ons after a failed account
  sync and avoid replacing the cloud list with an incomplete local collection.
  The release also includes additional notices and corresponding source and
  relinking materials for the statically linked FFmpeg build.

### Screensaver image collection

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
  An earlier version was tested on firmware 11.02; the published 1.7.1
  package has not been tested on PS4. Firmware 5.05 has reported add-on and
  playback failures that are not confirmed fixed; other firmware versions
  also require testing.
- A Stremio account with add-ons that provide **torrent streams** (e.g.
  Torrentio) or **direct (HTTP/HTTPS) streams** (e.g. a debrid service).

## Installing

1. Download `stremio-ps4-<version>.pkg` from the
   [releases](../../releases), or [build it yourself](BUILDING.md).
2. Copy it to the console, for example with GoldHEN's FTP server, into
   `/data/pkg/`.
3. Install it with GoldHEN's Package Installer.
4. Open **Stremio PS4** and scan the QR code.

The QR code signs in to **Stremio**, not YouTube. For anonymous YouTube
access without a Stremio sign-in, press □ on the sign-in screen.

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

## Settings

Settings is organized into **Display & Interface**, **Playback**,
**Subtitles**, **Clock & Screensaver**, **Storage**, and **Account,
Language & Updates**. Use Display & Interface to adjust UI/Home scale and
overscan if the TV crops the picture. Storage controls the image cache and
can clear it. Playback contains decoder, autoplay and SponsorBlock options.
Account, Language & Updates includes language selection, update checks and
sign-out.

## Troubleshooting

- **Add-ons show a network error:** check connectivity and the add-on
  service. If account synchronization fails, only add-ons previously saved
  locally can be recovered; local changes may not sync and removals can
  reappear after synchronization resumes. This does not fix a network or
  TLS failure.
- **A stream fails or stalls:** availability depends on the add-on, source,
  network and, for torrents, reachable peers. Try another stream. The
  reported firmware 5.05 add-on and playback failures still need a console
  investigation.
- **YouTube cannot play a video:** the video may not offer a supported direct
  format to the app. Try another public on-demand video; see the format and
  service restrictions below.
- **The picture is clipped:** adjust the centered overscan preset and UI
  scale in Display & Interface, and check the TV's own picture settings.
- **A freeze recurs:** note the app version, firmware, stream type and last
  action. The app log is `/data/stremio_ps4.log`; GoldHEN can provide a
  kernel log as described in [BUILDING.md](BUILDING.md#debugging-on-the-console).
  Review and redact logs before sharing: they may contain account identifiers,
  add-on URLs or tracker tokens. A previously reported freeze remains
  undiagnosed.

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

The historical [roadmap](docs/ROADMAP.md) contains outdated entries for
features now present; it is not a current release checklist.

## Building

See [BUILDING.md](BUILDING.md). `./build.sh ps4` builds a package
using Docker; it is not guaranteed to be byte-for-byte identical to a
published release. The technical background is in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

The [1.7.1 release](https://github.com/rieuxmin/Stremio-PS4/releases/tag/v1.7.1) provides the PS4 package
and a separate source-and-compliance ZIP. The ZIP contains the release
source, component sources and notices, build configuration, application
objects and materials for relinking against a modified FFmpeg. See
[relinking instructions](docs/RELINKING.md). It is a snapshot of the
published release; later repository documentation changes are not
retroactively included in that ZIP.

## Contributing

Bug reports and pull requests are welcome; see
[CONTRIBUTING.md](CONTRIBUTING.md).

## License

Stremio PS4 is free software, licensed under the
[GNU General Public License v3.0](LICENSE). It bundles FFmpeg (LGPL 2.1),
HarfBuzz (MIT), OpenOrbis runtime components, the Inter and Noto fonts
(SIL Open Font License) and stb (public domain / MIT). Parts of its logic
are ported from stremio-core (MIT, © 2019 SmartCode OOD), and the YouTube
integration includes attributed code; see
[BUILDING.md](BUILDING.md#licences-of-bundled-components) and
[YouTube notice](src/youtube/NOTICE).

## Disclaimer

This project is not affiliated with, endorsed or sponsored by Stremio (Smart
Code OOD) or Sony Interactive Entertainment. "Stremio" is a trademark of
Smart Code OOD; "PlayStation", "PS4" and the PlayStation button symbols are
trademarks of Sony Interactive Entertainment Inc. They are used only to
describe what this app works with.

Stremio PS4 is homebrew for jailbroken consoles. Running it is at your own
risk. It uses Stremio's public API and add-on protocol, and it doesn't host
or provide any content. What you watch comes from the add-ons you install.
