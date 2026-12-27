# SamTV

A calm, full-screen TV app for a Windows PC next to your television. Add your own M3U playlist or Xtream login and use everything from the keyboard: live TV, movies, series, downloads and YouTube's TV page.

The app is named after its author, Sam.

![Home screen](docs/home.png)

**SamTV is only a player. It contains no channels, playlists, films or accounts, and none are offered or linked here. You must have the right to watch and download whatever you add.**

## What it does

- **Profiles.** Up to eight, each with its own source, library, favorites, history, player settings and YouTube sign-in.
- **Live TV, movies and series** from an M3U playlist (address or local file) or an Xtream login. Written to stay quick with very large lists.
- **Programme guide** next to the channel names and in the player (Xtream only).
- **Playback with mpv**: 4K, HDR switching, audio and subtitle choice, Dolby passthrough, night mode, picture size, speed, and it remembers where you stopped a film.
- **Downloads** of movies and episodes. They pause while you watch and continue where they stopped.
- **YouTube** opens YouTube's own TV page, with the normal sign-in code. SamTV does not block or change ads.

Spotify has a tile on the home screen, but **it is not implemented**. The page behind it only says so.

| Profiles | Live TV |
| --- | --- |
| ![Profiles](docs/profiles.png) | ![Live TV](docs/live.png) |
| **Movies** | **Create a profile** |
| ![Movies](docs/movies.png) | ![Create a profile](docs/profile-form.png) |

The channels, titles and posters in these pictures are made up.

## Requirements

- Windows 10 or 11, 64-bit
- [mpv](https://mpv.io), installed separately: `winget install shinchiro.mpv`
- For YouTube: the Microsoft Edge WebView2 Runtime, which Windows 11 already has. If it is missing: `winget install Microsoft.EdgeWebView2Runtime`

## Install

1. Download the zip and the `.sha256` file from [Releases](../../releases).
2. Optional: compare `Get-FileHash .\SamTV-1.0.0-windows-x64.zip` in PowerShell with the `.sha256` file.
3. Extract the whole folder anywhere and start `SamTV.exe`.

The program is **not signed**, so Windows SmartScreen may say that it protected your PC. If you trust this download, choose *More info* and then *Run anyway*. You can also build it yourself, see below.

If mpv is missing, SamTV tells you when you play something. A copy of `mpv.exe` next to `SamTV.exe` works too.

To remove SamTV, delete its folder and `%LOCALAPPDATA%\SamTV`. Downloaded films are in `Videos\SamTV`.

## Keys

| Where | Key | Does |
| --- | --- | --- |
| Everywhere | Arrows, Enter, Esc | Move, open, go back |
| Profiles | E / Delete | Edit / delete the profile |
| Lists | Any letter | Search |
| | Tab | Change the order |
| | Hold Enter | Favorite; for movies and episodes a menu with download |
| | Page Up, Page Down, Home, End | Jump |
| Recently watched, Saved | Delete | Clear the list / delete the download |
| Player | Enter or M | Menu: subtitles, audio, picture |
| | Up, Down | Next channel (live), volume (film) |
| | Left, Right / Page Up, Page Down | 10 seconds / 5 minutes in a film |
| | Space, A, S, I | Pause, next audio track, next subtitle, technical details |
| YouTube | Hold Esc | Leave when the page does not respond |

To switch, edit or delete a profile later, open *Settings*, then *Switch, edit or delete a profile*.

## Your data

- Everything stays in `%LOCALAPPDATA%\SamTV`. There is no telemetry and no account.
- Playlist addresses and logins contain passwords. They are encrypted with Windows DPAPI for your Windows account, and the stream addresses in the library are encrypted with a key that is protected the same way. Other programs running under your account could still ask Windows to decrypt them.
- Many providers use plain `http://`. In that case your login travels over the network without encryption; SamTV cannot change that.
- SamTV contacts your provider, the servers that host your list's logos and posters, and YouTube when you open it.
- *Find subtitles online* in the player sends the title of the film to `strem.io` (Cinemeta and OpenSubtitles add-ons), only when you choose it.

## Limits

- No programme guide for M3U playlists, no catch-up, no recording.
- A playlist may only point to network streams (`http`, `https`, `rtmp`, `rtsp`, `rtp`, `udp`, `srt`, `mms`).
- Text entry needs a keyboard; there is no on-screen keyboard.
- Profiles separate the lists. They are not protected with a password.
- YouTube shows its TV page only to TV browsers, so SamTV introduces itself as one. YouTube can change or stop this at any time, and its [terms](https://www.youtube.com/t/terms) apply to you.

## Build

In [MSYS2](https://www.msys2.org), UCRT64 shell:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,qt6-base,qt6-declarative,qt6-svg,webview2-loader}
cmake -G Ninja -B build && cmake --build build
ctest --test-dir build --output-on-failure
./package.sh    # makes the zip in dist/
```

`ui_test` drives the real interface off screen with a made-up provider. `build/ui_test docs` renews the pictures on this page.

## Licence

SamTV is free software under the [MIT License](LICENSE). It ships with Qt and other libraries under their own licences, see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

SamTV is an independent project. It is not affiliated with, endorsed by or sponsored by Samsung, YouTube, Google, Spotify, Roku, mpv, Stremio, OpenSubtitles or any TV provider. All names belong to their owners.
