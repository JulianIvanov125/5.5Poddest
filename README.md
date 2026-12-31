# 5.5Poddest

Firmware for the **iPod Video 5.5G (and 5G)**: menus and a Now Playing screen that feel like the original's, almost every audio format, video, audiobooks, album covers everywhere, Cyrillic, and syncing from the Mac's Finder.

**It is a fork of [ProkBox5g](https://github.com/prokbox/prokbox5g) by prokopto-dev**, which is itself a fork of [Rockbox](https://www.rockbox.org). The interface, the video player and most of what you see here are their work. Thank you! The first part of the changes below is offered back to ProkBox5g in [pull request 19](https://github.com/prokbox/prokbox5g/pull/19). For the original project, its releases and its guide, go [there](https://github.com/prokbox/prokbox5g).

> 5.5Poddest is not Apple software. It is an independent fork, and Apple Inc. has not made, approved, endorsed or supported it in any way. It contains no Apple software. iPod is a trademark of Apple Inc. It is not an official ProkBox5g or Rockbox build either: please report problems with it here, not to them.

<p align="center">
  <img src="docs/user/images/readme/navigation.gif" width="640" alt="Moving through the menus, an album and Now Playing">
</p>

## What this fork adds

The pictures show a made-up test library in the simulator.

### Album Flow

Your albums' covers side by side. Turn the wheel to go through them, press Select to turn a cover over and play one of its songs. **Music > Album Flow**.

<p align="center">
  <img src="docs/fork/album-flow.gif" width="480" alt="Album Flow: going through the covers and turning one over">
</p>

### Lyrics that follow the song

Lyrics with times are shown in large letters, and the page follows the song. They come from the song's own tags or from an `.lrc` file beside it. Lyrics stay open from song to song until you close them.

<p align="center">
  <img src="docs/fork/lyrics.gif" width="480" alt="Large lyrics that move with the song">
</p>

### Light and dark, and seven accent colours

**Settings > Appearance**. Now Playing can also take its colours from the cover.

<p align="center">
  <img src="docs/fork/themes.gif" width="480" alt="Choosing the dark theme and an orange accent">
</p>
<p align="center">
  <img src="docs/fork/now-playing.png" width="320" alt="Now Playing, light">
  <img src="docs/fork/now-playing-dark.png" width="320" alt="Now Playing, dark">
</p>

### Repeat and brightness on Now Playing

Press Select to step through the controls. The brightness is in the video player too.

<p align="center">
  <img src="docs/fork/repeat.png" width="320" alt="The Repeat shelf: Off, One, All, Album">
  <img src="docs/fork/brightness.png" width="320" alt="The brightness bar">
</p>

### Smart Mixes and playlists

Mixes the player makes by itself: recently added, never played, by genre, by decade and more. Playlists synced from the computer have covers and the number of songs.

<p align="center">
  <img src="docs/fork/smart-mixes.png" width="320" alt="Smart Mixes">
  <img src="docs/fork/playlists.png" width="320" alt="Playlists with covers">
</p>

### Search with covers

It finds Cyrillic names, and shows the cover beside each result.

<p align="center">
  <img src="docs/fork/search.png" width="480" alt="Search results with covers">
</p>

### Ten-band equaliser and effects

Ten bands to set with the wheel, and equaliser files for headphones. Crossfeed, mono, Sound Check by song or by album, and song speed from 50 to 200%.

<p align="center">
  <img src="docs/fork/equaliser.png" width="320" alt="The ten bands">
  <img src="docs/fork/effects.png" width="320" alt="The Effects page">
</p>

### Three ways to connect

When you plug the player in, it asks: **Sync with Computer** (the Finder syncs songs, covers, playlists and star ratings, after a [one-time setup](docs/user/guide/usb-and-syncing.md#let-the-computer-sync-the-player)), **Disk**, or **USB DAC**, which makes it a sound card for the computer. macOS mounts a 512 GB player in about 9 seconds, where it gave up after 20.

<p align="center">
  <img src="docs/fork/connect-as.png" width="320" alt="Connect As: Sync with Computer, Disk, USB DAC">
  <img src="docs/fork/usb-dac.png" width="320" alt="The USB DAC screen">
</p>

### Video

A Music Videos list by artist. Films that did not start or lost their sound now play, seeking is steadier, and the decoder does about 30% less work for the same picture.

<p align="center">
  <img src="docs/fork/music-videos.png" width="480" alt="Music Videos by artist">
</p>

### Ukrainian, and Cyrillic everywhere

The whole interface in Ukrainian, Cyrillic in every list, and text fonts nearer the original's.

<p align="center">
  <img src="docs/fork/ukrainian.png" width="480" alt="A page in Ukrainian">
</p>

### And smaller things

- Covers load ahead, stay in memory for a small library, and are sharper in the main menu.
- Songs with no tags get their names from the synced library.
- Shuffle goes back through the songs you heard, and shows the whole library's count.

## What comes from ProkBox5g

MP3, AAC, Apple Lossless, FLAC, Ogg Vorbis, Opus, WAV, AIFF, WMA and many more, without gaps between the tracks of an album. H.264 films and TV shows. Audiobooks and podcasts with chapters, a saved place and a choice of speed. A visualiser, ratings, On-The-Go playlists, clocks, alarms, a stopwatch, a screen lock, notes, contacts and calendars. English, German, Dutch and Japanese.

Every change to Rockbox's own files is listed in [docs/changes-from-rockbox.md](docs/changes-from-rockbox.md).

## Before you try it

- It has run on **one player**: a 5.5G with 512 GB of flash storage and 32 MB of memory, with a Mac. Hard drives, the 5G, Windows and Linux are untested. Album Flow, the effects, the brightness bar and the faster decoder are checked in the simulator and not yet confirmed on a real player.
- **Back up your music first.** If the computer offers to restore or update the player while it is syncing, refuse: a restore erases it.
- On the player it still calls itself ProkBox.

## Install

1. Install ProkBox5g 0.9.0 first, following its [guide](https://prokbox.github.io/prokbox5g/guide/getting-started/), and check that it starts.
2. Download the zip from [Releases](https://github.com/JulianIvanov125/5.5Poddest/releases) and compare it with `SHA256SUMS`.
3. Connect the player as a disk and copy the `.rockbox` folder from the zip over the one on the player. Let it **merge and replace**: your settings and library are in that folder. In the Finder choose **Merge** if it offers it, or use `ditto .rockbox /Volumes/YOUR_IPOD/.rockbox` in Terminal.
4. Eject the player and restart it: hold Menu and the centre button.

To go back, copy the folder from ProkBox5g's own zip the same way.

## Build

You need GCC 16 for ARM (`arm-none-eabi-gcc`), a native compiler, and Python 3 with Pillow for the zip's Japanese, Korean and Chinese fonts.

```sh
mkdir -p build/fw && cd build/fw
../../tools/configure --target=22 --type=n --ipodui --compiler-prefix=arm-none-eabi- </dev/null
make -j8 && make zip
```

The original project's README, with the full build notes, is in [docs/README-ProkBox5g.md](docs/README-ProkBox5g.md).

## Videos and music for it

[iPod Converter](https://github.com/JulianIvanov125/Ipod-Converter) prepares video and music for the iPod: the right size and bitrate, tags and covers.

## How it is made

The changes in this fork are written with Claude Code (AI), and tried on a real player by JulianIvanov125.

## Licence

GNU General Public License, version 2 or later ([docs/COPYING](docs/COPYING)), like ProkBox5g and Rockbox. Credits are in [CREDITS](CREDITS), and each library and font keeps its own licence.
