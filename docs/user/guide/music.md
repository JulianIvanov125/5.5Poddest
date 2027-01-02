---
title: "Music"
weight: 20
description: "Browse your library, use Now Playing and the visualiser, rate songs and build On-The-Go playlists."
---

## Finding something to play

Choose **Music** on the main menu. You will see these lists:

- **Playlists** (including On-The-Go, described below)
- **Artists**, **Albums**, **Compilations**, **Songs**, **Genres**, **Composers**
- **Album Flow**: the covers of your albums side by side. Turn the wheel to go through them; press **Select** to turn a cover over and see its songs, then **Select** again to play one, or **Menu** to turn it back. It opens at the album that plays. From Now Playing, press **Select** and **Play** together to open it. Hold **Select** on a cover for its menu. If the row is missing after an update, tick it in **Settings > Music Menu**.
- **Recently Added**: the songs copied last, newest first.
- **Smart Mixes**: songs that have something in common, played shuffled. Each has a page with the covers of nine of its albums: turn the wheel to go through them and press **Select** to play one. Hold **Select** for its menu: **Songs** lists them, and choosing one plays the list from there, in order; **Hide Mix** takes the mix away, and **Restore Hidden Mixes** brings all of them back. **Recently Added** has the 100 songs copied last, in a library of more than 200. **Forgotten Favourites** are songs you played three times or more, but not among your last 500 plays; **Never Played** are songs with no plays at all. **Most Played** has about 100 songs, the ones with the most plays. Then come your largest genres and decades. A mix needs at least 50 songs. For a mix of your own, hold **Select** on a song, or in Now Playing, and choose **Start Mix**: that song plays, then songs like it, by the same artist or of its genre and about its time.
  **New Smart Playlist**, the last page, makes a playlist of your own rules: a genre, an artist, a decade or a single year, a rating, how often and when the songs were played, how new they are, how many there may be and which are taken first. It is worked out again every time, so it follows your library. It is saved as you make it and comes first in Smart Mixes; open it to play, change or delete it, or hold **Select** and choose **Songs** to see them. You can have eight.
- **History**: what you listened to, by year. **Highlights** puts the year on one screen: songs and hours, the song, artist and album with the most plays, and the hours of the day when you listen; turn the wheel for the years before and **All Time**. Each year is kept for good. Turn off **Keep History** and nothing more is noted. **Top Songs**, **Top Artists**, **Top Albums** and **Top Genres** have the most plays. **Discoveries** are songs you first played in that period. **Play Mix** plays the top songs shuffled. **Months**, **Over the Years**, **Decades** (when the music is from) and **Hours of the Day** are charts: turn the wheel to go from bar to bar. **Milestones** are the plays with a round number. Then come the number of songs and the hours, and **Clear History** at the end deletes the plays of the period, after asking. Press **Select** on **Period** for another year or **All Time**. A song counts once you have heard half of it, or 4 minutes, if it is at least 30 seconds long; podcasts, audiobooks and videos do not count. It starts with the first song played after the update, and needs the right date. **Last.fm Log** writes each song played to `.scrobbler.log` on the iPod's disk, for a program on a computer that sends such files to Last.fm.
- **Audiobooks** (see [Audiobooks](audiobooks.md))
- **Search**

Turn the wheel to move, press **Select** to open something, and **Menu** to go back. In a long list, spin the wheel fast and a big letter appears so you can jump to that part of the alphabet. A small speaker mark on the right shows which song is playing.

![Music menu](../images/music-music-menu.png)
<!-- screenshot: scripts/docs_shots.sh; generator in tests/ui/docs/images.tsv -->

**Search:** pick **Search**, then use the wheel to choose letters: Latin, Cyrillic and digits. Only the letters that lead to something in your library are shown, so there are fewer of them with every letter you type. Results appear as you type, with their covers. **Next** adds a space and **Previous** deletes. Press **Play** or **Menu** to hide the letters and see the results.

**Shuffle Songs** is on the main menu. Choose it to play your whole library in random order. **Shuffle Albums** below it plays whole albums, each in its own order, one after another at random. You can hide either in **Settings › Main Menu**.

## Now Playing

Start a song and you land on **Now Playing**. It shows the cover, title, artist, album, how far through the song you are, and the time left.

![Now Playing](../images/music-now-playing.png)
<!-- screenshot: scripts/docs_shots.sh; generator in tests/ui/docs/images.tsv -->

- **Wheel:** volume.
- **Play/Pause:** pause and resume.
- **Next** / **Previous:** tap to skip. Press and hold to fast-forward or rewind inside the song.
- **Select:** step through extra controls, in this order:
  1. **Scrubber.** Turn the wheel to slide to another point in the song. It jumps there when you stop turning.
  2. **Rating.** Turn the wheel clockwise to give 1 to 5 stars, or counter-clockwise to remove them. With **Settings › Appearance › Half Stars** on, each click is half a star.
  3. **Lyrics**, only if the song has lyrics. Turn the wheel to scroll. If the lyrics have the time of each line, they are shown in large letters: the line being sung is black, at the top, and the page follows the song. After you turn the wheel, the page stays where you left it for 4 seconds, then follows again.
  4. **Notes**, only if the file has a comment: the same page, with the comment. To leave it out, turn off **Settings › Appearance › Song Notes**.
  5. **Info**: the format and quality of the song, and what the headphones get.
  6. **Visualiser** (see below).
  7. Back to normal.

  If you do nothing for a few seconds, it returns to the normal view by itself.

Shuffle, repeat, song speed and brightness are in the **Control Center**: press **Select** and **Menu** together (see [Settings](settings.md)).

A small **E** after the title marks a song its publisher calls explicit.

### Lyrics that follow the song

The times of the lines come from the lyrics saved in the song, if they are in the LRC form (`[01:23.45]words`), or from an `.lrc` file (UTF-8). The player looks for the file in this order:

1. next to the song, with the song's file name;
2. in a folder named **Lyrics** at the top level of the player, as `Artist - Title.lrc`;
3. in the same folder, as `Title.lrc`.

If a line also has the time of each word (`<01:23.45>word`), the words turn black one by one as they are sung.

Songs synced with a computer get random file names, so use the **Lyrics** folder for them. In the file's name, write `_` for `* / : < > ? \ |` and `'` for `"`.

If you leave a menu untouched while music plays, Now Playing comes back on its own after a short while. Press **Menu** to return to where you were.

## The visualiser

The visualiser fills the screen with moving pictures that follow the music. To use it, press **Select** on Now Playing until the extra controls reach the visualiser step. The screen stays lit while it shows. The visualiser never interrupts the music.

- **Change the style:** press and hold **Select** to pick one of five: Bars, Mirror, Scope, Spectrogram and Radial. The player remembers your choice.
- **Volume:** turn the wheel; a volume bar shows for a moment.
- **Leave:** press **Select**.

![Visualiser](../images/music-visualiser.png)
<!-- screenshot: scripts/docs_shots.sh; generator in tests/ui/docs/images.tsv -->

Showing the visualiser uses more battery than normal playing, because the screen stays on.

## Ratings

Rate songs on Now Playing as described above. Ratings are saved on the player and show up in the song's info.

Songs synced with iTunes, Finder or the Music app keep the same stars, half ones too, on both sides: the computer's are taken after each sync, and yours are left for the computer to read at the next one. If a song was rated on both since the last sync, the player's stars stay. The computer's stars are read while nothing is playing.

## Up Next

While music plays, hold **Select** on a song, an album, an artist or a genre in a list:

- **Play Next** puts it after the song that plays; then the music goes on as before.
- **Play Last** puts it at the end. It isn't there while **Shuffle Songs** plays, which has no end.

To see what follows, hold **Select** in **Now Playing** and choose **Up Next**. Press **Select** on a song of the list to go to it, or hold it for **Remove from Up Next** and **Clear Up Next**; neither is there while **Shuffle Songs** plays.

## Sorting albums

In **Albums**, hold **Select** on any album and press **Select** on **Sort By** (or press **Select** and **Play** together, which opens the menu at that row) until it says what you want, then press **Menu**: **Title**, **Artist** (each artist's albums by year), **Year** or **Newest** (what you added last comes first). An artist's own albums are by year with Artist and Year. An album of several discs has a heading over each, and under an album's songs are its year, their number and length, and the copyright line if the file has one. **Album Flow** has the same order. **Songs** can be by **Title**, **Artist**, **Album** or **Year** in the same way, and plays on in that order; the shows in **Podcasts** by **Title** or with the **Newest Episode** first.

## On-The-Go playlists

An On-The-Go playlist is one you build on the player itself.

1. Find a song and press and hold **Select** on it (or on Now Playing). A menu opens.
2. Choose **Add to On-The-Go**.
3. Open **Music › Playlists › On-The-Go** to play or look at your list.

Playlist files (.m3u or .m3u8) that you copy into a folder named **Playlists** at the top level of the player also appear in **Music › Playlists**.

Playlists that iTunes, Finder or the Music app synced to the player are there too, with their songs in the same order (videos in them are left out). They are read again after each sync.

Press **Select** on a playlist to open it: its first row, **Shuffle**, shows how many songs it has and how long they last, and plays them in any order; the songs follow. Choosing a song plays the playlist from there.

To put songs into a playlist on the player, hold **Select** on a song, an album or an artist, or in Now Playing, choose **Add to Playlist**, then **New Playlist** or one of yours. The list shows the .m3u8 files of the **Playlists** folder; playlists from iTunes are changed on the computer.

To take a song out of such a playlist, open it, hold **Select** on the song and choose **Remove from Playlist**. Hold **Select** on the playlist itself for **Rename Playlist** and **Delete Playlist**; the songs stay on the player. To write a name, turn the wheel to a letter and press **Select** (hold it for a capital); **Next** is a space, **Previous** deletes, **Play/Pause** is **Done**, and **Menu** leaves the name as it was. What is playing from the playlist plays on.

Each playlist shows the covers of its first albums, up to four side by side, the number of its songs and how long they last. The lengths and covers are worked out while the wheel rests, once for each playlist, and remembered until the playlist changes. To give it a picture of its own, put a BMP of 55 × 55 pixels, 24 bits, into the **Playlists** folder, named like the playlist: `Road trip.bmp`. In the name of a synced playlist, write `%3A` for a colon and `%3F` for a question mark.

Hold **Select** in the list for **New Playlist**, an empty one, and **New Folder**. **Move to Folder** puts a playlist into a folder, a synced one too, and **No Folder** takes it out. Folders come after On-The-Go, by name; hold **Select** on one for **Rename Folder** and **Delete Folder**, which leaves its playlists in the list. They exist on the player only: the files stay where they are. There can be 16.

Hold **Select** on a playlist for its menu. **Sort By** puts the playlists by **Title** or the **Newest** first (by the date of their files). **Album Flow** shows your playlists side by side: turn the wheel to go through their covers, press **Select** to play the one in front, or **Menu** for the list.

To fall asleep to music, choose **Settings › Sleep Timer** (also in **Extras › Alarms**). Its last row, **End of Song**, pauses when the song that plays ends; for an audiobook it is **End of Chapter**. The iPod sleeps a minute later.

The same hold menu also has **Browse Album** and **Browse Artist**, to jump straight to the rest of that album or artist, and **Cancel**.

## Shuffle and repeat

Press **Select** and **Menu** together, in Now Playing or almost anywhere else: the **Control Center** has a tile for each, and every press of **Select** is the next choice, heard at once by the list that plays. They are in **Settings** too (see [Settings](settings.md)). Repeat can be **Off**, **One**, **All** or, while music plays, **Album**: the album of the song that plays.
