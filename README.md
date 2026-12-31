# SyncBox5g

Firmware for the **iPod Video 5.5G (and 5G)** that plays almost every format, shows Cyrillic, and can still be **synced from the Mac's Finder** like the original.

**It is a fork of [ProkBox5g](https://github.com/prokbox/prokbox5g) by prokopto-dev**, which is itself a fork of [Rockbox](https://www.rockbox.org). The interface, the video player and most of what you see here are their work. Thank you! The changes below are offered back to ProkBox5g in [pull request 19](https://github.com/prokbox/prokbox5g/pull/19). For the original project, its releases and its guide, go [there](https://github.com/prokbox/prokbox5g).

> SyncBox5g is not Apple software. It is an independent fork, and Apple Inc. has not made, approved, endorsed or supported it in any way. It contains no Apple software. iPod is a trademark of Apple Inc. It is not an official ProkBox5g or Rockbox build either: please report problems with it here, not to them.

<p align="center">
  <img src="docs/fork/connect-as.png" width="320" alt="The Connect As screen: Sync with Computer or Disk">
  <img src="docs/user/images/readme/main-menu.png" width="320" alt="Main menu with album art beside it">
</p>

## What this fork adds

**Sync and USB**
- Sync from the Finder without leaving the firmware: songs, covers and playlists. When a computer is connected the player asks **Sync with Computer** or **Disk**. This needs a [one-time setup](docs/user/guide/usb-and-syncing.md#let-the-computer-sync-the-player)
- Star ratings go both ways with the Mac's Music app
- macOS mounts a 512 GB player in about 9 seconds; before, it gave up after 20

**Languages**
- Cyrillic in the menus, and a Ukrainian interface

**Library**
- Music Videos have their own list, by artist
- Playlists synced from a computer show under Music > Playlists, each with the cover of its first song
- Covers load ahead, and are kept in memory for a small library

**Now Playing and video**
- A Repeat shelf, lyrics that stay on the screen, smoother scrolling of long titles
- Films that did not start or lost their sound now play; smoother playback and steadier seeking

Every change to Rockbox's own files is listed in [docs/changes-from-rockbox.md](docs/changes-from-rockbox.md).

## Before you try it

- It has run on **one player**: a 5.5G with 512 GB of flash storage and 32 MB of memory, with a Mac. Hard drives, the 5G, Windows and Linux are untested.
- **Back up your music first.** If the computer offers to restore or update the player while it is syncing, refuse: a restore erases it.
- On the player it still calls itself ProkBox.

## Install

1. Install ProkBox5g 0.9.0 first, following its [guide](https://prokbox.github.io/prokbox5g/guide/getting-started/), and check that it starts.
2. Download the zip from [Releases](https://github.com/JulianIvanov125/SyncBox5g/releases) and compare it with `SHA256SUMS`.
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
