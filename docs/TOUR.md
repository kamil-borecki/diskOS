# A tour of diskOS 1.2.3

diskOS is a touch interface for the FiiO Snowsky Disc's 360x360 screen. Local playback uses the player supplied by the installed stock firmware; Beam plays through the selected receiver. The available player controls differ on V2.09, V2.28, V2.40, and V2.57; unavailable firmware-specific controls say "Not on this firmware". AirPlay Receiving is offered on V2.40 and V2.57 only.

[Home](../README.md) | [Install](INSTALL.md) | [Docs](README.md)

## On this page

- **Getting around:** [Home](#home), [Quick Settings](#quick-settings), [Volume](#volume), [Back and Home gestures](#back-and-home-gestures), [Screensaver and screen off](#screensaver-and-screen-off).
- **Listening:** [Now Playing](#now-playing), [Now Playing menus](#now-playing-menus), [Ratings and Engine DJ](#ratings-and-engine-dj), [Beam](#beam), [AirPlay Receiving](#airplay-receiving), [Up Next](#up-next), [Song Info and lyrics](#song-info-and-lyrics), [Equalizer](#equalizer).
- **Your library:** [Library](#library), [Search and keyboard](#search-and-keyboard), [Favourites and History](#favourites-and-history), [Playlists](#playlists), [Books and chapters](#books-and-chapters), [Browse Files](#browse-files).
- **Make it yours:** [Settings](#settings), [Playback](#settings-playback), [Audio](#settings-audio), [Network](#settings-network), [Display](#settings-display), [Library](#settings-library), [Controls](#settings-controls), [Battery & Power](#settings-battery--power), [Device](#settings-device), [Eight themes](#eight-themes).
- **Network and apps:** [Wi-Fi and Bluetooth](#wi-fi-and-bluetooth), [Apps, Last.fm, and weather](#apps-lastfm-and-weather).
- **Updates and safety:** [Updates, startup, and power](#updates-startup-and-power), [Limits](#limits), [Safety and stock UI](#safety-and-stock-ui).

## Getting around

### Home

Home shows the time, date, battery, current song, and a weather glance when weather is enabled. Tap Library to browse music, Search to find a song, the play button to pause or resume, or the current song to open Now Playing. In halo, the now-playing island's border shows playback progress. Tap the weather glance, including "Weather unavailable", to open Weather. Swipe left to Apps, swipe down from the top edge for Quick Settings, or use the left-edge right swipe to go back from other screens.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/home.png" width="220" alt="Home"><br><sub>Home with a playing song</sub></td>
</tr>
</table>

### Quick Settings

Pull down from the top edge to open the drawer and swipe up to close it. Drag Brightness at the top; an optional row adds previous, play or pause, and next. Choose up to six tiles under Settings > Controls > Quick Settings, or five when playback controls are shown. A tap acts immediately; holding Wi-Fi, Bluetooth, EQ, Shuffle, Gapless, High Gain, DRE, Outdoor, or Theme opens its full setting.

| Tile | Tap action |
|---|---|
| Wi-Fi; Bluetooth | Toggle the radio. |
| EQ | Switch between Off and the last preset, starting with Rock. |
| Search; Rescan; Source; Screen off | Open Search, start or stop a library scan, open Audio Source, or turn the screen off. |
| Shuffle; Favourite; Lyrics; Timer | Toggle Shuffle, toggle the current song's favourite state, open Lyrics, or open Sleep Timer. |
| Gapless; High Gain; DRE | Toggle the named audio setting; High Gain reports unsupported firmware when its command is unavailable. |
| ReplayGain; Outdoor; Theme | Open ReplayGain, toggle Outdoor Mode, or cycle to the next theme. |
| Beam | Open the Beam picker; lit, with the receiver's name, while you are beaming. |

Wi-Fi, Bluetooth, EQ, Search, Rescan, and Source are the initial tiles. The other tiles, including Beam, and the playback controls start hidden until selected in the tile picker. Tiles that depend on a song or supported firmware can report why an action was refused. The drawer's handle is at the bottom, where the swipe up that closes it starts.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/quick-settings.png" width="220" alt="Quick Settings"><br><sub>Initial drawer</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/quick-settings-picker.png" width="220" alt="Tile picker"><br><sub>Available tile switches</sub></td>
</tr>
</table>

### Volume

Press a volume key to change the level when that key action is set to Adjust Volume; the on-screen volume display appears with the new value. Drag its arc to set a level; it closes by itself shortly after the last change. Audio > Max Volume caps the value sent to the player. Volume key press, double press, and long press actions can be changed on V2.57.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/volume.png" width="220" alt="Volume"><br><sub>Volume arc and number</sub></td>
</tr>
</table>

### Back and Home gestures

Swipe right from the left edge to go Back one page. Swipe up from the bottom edge of the screen to go Home. Going Home closes the screens above it; Library next opens at its top level. Slow left-edge Back swipes also work where another control does not own the gesture.

### Screensaver and screen off

After the Screensaver delay, the screen enters idle dimming; Cover and Vinyl savers open automatically only during playback. Vinyl with a cover keeps your chosen brightness. The Screen Off delay then turns the panel fully off unless set to Off. Choose Cover, Analog, Minimal, Digital, Vinyl, or Custom under Saver Style, which opens a list of choices. Set Screensaver to Off to skip the saver and dimming stage; Screen Off still turns the panel off at its own delay. Touch wakes diskOS idle dimming and Screen Off; use the power button if the stock player put the panel to sleep.

Song text appears while playing and hides when paused; optional weather appears where the style has room. The smaller, raised Analog dial leaves room for song text. Vinyl hides song labels while showing a spinning cover, but keeps text when no cover is available. Titles and artists refresh between tracks from a CUE sheet or SACD ISO, even when their file path is shared.

Custom shows your own picture: put JPG, PNG, BMP or GIF files in the CustomCover folder on the SD card, then choose Saver Style > Custom > Choose Image. Stills must be at most 16 MiB and 8,000,000 pixels. A preview screen opens first; JPG, BMP and PNGs above 2 MiB or 1024 pixels on either side show a placeholder; Use Image applies it, and Use Saved Image reselects the last one. An animated GIF must be 4 MiB or smaller and no larger than 364 x 364, and it animates only while the screen is lit. Overlays adds Time, Date, Battery, Now Playing and Weather; Font offers Theme, Plain, Digital, Mono and Rounded; Position puts the text at the top, centre or bottom. If the image cannot be used, the saver shows Minimal.

Time and Date start on, using the Theme font at the bottom. Preview shows the complete result, with labelled sample track or weather data when needed. Tap Save to keep overlay, font and position changes; leaving Custom without saving discards them. Custom weather uses the last reading, marks older readings Cached and hides them after two hours. No new weather requests start while Custom or Preview is visible; an existing request can still finish. The Analog saver shows the correct hands immediately, and Something keeps its clock colon steady on Home and the saver.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/screensaver.png" width="220" alt="Screensaver"><br><sub>Default saver style</sub></td>
</tr>
</table>

## Listening

### Now Playing

Now Playing shows the current song, elapsed and remaining time, playback controls, play mode, and a rating star; most themes also show cover art and album. Tap previous, play or pause, and next for transport; tap the star to rate the current music track (see [Ratings and Engine DJ](#ratings-and-engine-dj)), and tap the mode icon to cycle Sequential, Shuffle, Repeat One, Repeat All, and Single. Drag the progress control to seek, tap visible cover art for full-screen art (the current track's sharp cover, edge to edge), and tap the moon to choose a sleep timer; a book also offers End of chapter. Swipe left across the page to the Options hub, or open its context and tuning panels with the on-screen side controls; a deliberate right swipe returns, while a short drag on the seek control stays a seek. The Beam button beside the star opens the Beam picker.

The Display > Now Playing choice sets Cover or a spinning Vinyl image. halo and something place art inside a round seek ring; hi-fi adds an LCD-like time readout, blueprint adds cover crop marks, and stone uses a thick ring and pill-shaped play key. Bauhaus splits the art and controls with a straight seek bar, zine tapes art above a highlighter-style bar, and terminal hides art for a text readout and straight bar. Vinyl freezes when paused and spins while the screen is showing a playing track that has cover art; a missing cover uses a still placeholder where art is shown.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/now-playing.png" width="220" alt="Now Playing"><br><sub>halo cover layout</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-terminal.png" width="220" alt="Terminal Now Playing"><br><sub>Terminal's straight seek bar</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-hifi.png" width="220" alt="Hi-fi Now Playing"><br><sub>Hi-fi faceplate layout</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-bauhaus.png" width="220" alt="Bauhaus Now Playing"><br><sub>Bauhaus split layout</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-blueprint.png" width="220" alt="Blueprint Now Playing"><br><sub>Blueprint cover layout</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-stone.png" width="220" alt="Stone Now Playing"><br><sub>Stone's rounded controls</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-zine.png" width="220" alt="Zine Now Playing"><br><sub>Zine's paper layout</sub></td>
</tr>
</table>

### Now Playing menus

The Options hub opens Beam (its value shows where the sound goes: This Disc or the receiver), Up Next, full-screen art, Equalizer, Song Info, Lyrics, the current Album or Artist, and Add to Playlist for a music track. For an audiobook it instead offers Chapters, Book details, Equalizer, and full-screen art. The separate context panel provides Favourites, Rating, Add to Playlist, Song Info, and Album or Artist shortcuts. The tuning panel has left and right controls for Play Mode and Equalizer, plus a Custom EQ shortcut; tap a row or arrow to make the shown choice and use Back to return.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-options.png" width="220" alt="Options"><br><sub>Music options hub</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/now-playing-tuning.png" width="220" alt="Tuning"><br><sub>Play mode and EQ controls</sub></td>
</tr>
</table>

### Ratings and Engine DJ

Rate the playing track from 0 to 5 stars in the Now Playing context panel (the three-dot icon, headed Options), on the Rating row. Tap a star to set that rating; tap the star that matches the current rating to clear it. The row is dimmed, with a toast saying why, when there is no local file to rate: nothing playing, AirPlay Receiving, or a CUE or ISO sub-track. Ratings are kept on the Disc and are always available there.

Now Playing shows the rating where the Favourites heart used to be: an empty star for an unrated track, or a filled star and the number of stars. Tap it to open the same picker. It is dimmed, and a tap says why, whenever the Rating row would refuse; for a book the sleep-timer moon takes its place. Favourites stay in the context panel and on the Quick Settings tile.

Sharing with Engine DJ works only through the Engine library on the Disc's own SD card (`Engine Library/Database2/m.db`), when the Disc is used as a USB drive by Engine DJ hardware. Engine does not read rating tags from files, so diskOS writes no tags. What to expect:

- Only tracks the Engine hardware has already loaded from that card get stars in Engine. A rating you give a new track on the Disc reaches Engine after the hardware has loaded that track once and the card is back in the Disc.
- Stars set on the Engine hardware show on the Disc after the card returns, including on the Rating row of the track that is playing. If a track's rating was changed on the Engine hardware since the last sync, the hardware's rating wins over any change made to that track on the Disc in the meantime, even a later one.
- Before its first change to an Engine library, the Disc makes a one-time backup next to it (`Engine Library/Database2/diskOS/m.db.<uuid>.bak`). Each Engine library gets its own backup file (a library Engine has recreated is a new one), each about the size of `m.db`, which can be hundreds of megabytes. diskOS never removes these files; delete the ones you no longer need yourself.
- If the backup cannot be made (not enough free space, or a write error), the Disc writes nothing to Engine and says so once per card session: "No space for the Engine backup" or "Couldn't sync ratings with Engine". While a Disc rating is waiting for that backup, no ratings are synced in either direction (Engine playlists are not affected, see below): stars set on the hardware do not show on the Disc either until the backup succeeds.
- Other errors that stop a sync (for example a damaged Engine library) also show "Couldn't sync ratings with Engine - ratings kept on the Disc" once per card session. A sync that only has to wait, for example while the library is being rescanned, is tried again later without a message.
- Only known Engine library versions are written to: schema 3.0.0 to 3.0.3 (Engine DJ 4.5 and 5.x). Only 3.0.3 has been checked on a real library; 3.0.0 to 3.0.2 are accepted from the schema published by the libdjinterop project. For an unknown version, syncing pauses with a one-time message and ratings stay on the Disc until diskOS adds support.
- The Disc's clock stamps Engine's "last edited" time for the changes it makes, so a wrong clock on the Disc gives a wrong timestamp.
- Verified on one card and library so far. Other cards or Engine versions may differ; the version check and the log are the safeguard. The log lines start with `enginedb:`. You can read them when `mq_ui` is started over SSH in Debug Mode as described in the [UI development workflow](DEV_WORKFLOW.md#4-hot-reload-the-important-part), which writes them to `/usr/data/diskos_boot.log`.

Engine DJ's playlists on the card are also shown on the Disc, read-only: see [Engine DJ playlists](#engine-dj-playlists).

For a local music track that the Engine library on the card matches, Now Playing also shows Engine's tempo and key at the start of the album line, for example `128.0 BPM · 8A · Album`: the BPM with one decimal from Engine's analysis, and the key in Camelot notation. diskOS only reads these values and never writes them back; they are refreshed whenever ratings sync. The key is left out when Engine has none, and for tracks Engine has not marked as analysed even if it holds a key for them (for example from the file's tags). Nothing is shown while beaming or for books, and the values are cleared when the card has no Engine library or an unsupported one. Themes that hide the album line show the tempo and key alone on it.

### Beam

Beam plays the current music on a speaker or TV on your Wi-Fi. Open it from the Beam button on Now Playing, the first row of the Options hub, or the optional Beam tile in Quick Settings (add it under Settings > Controls > Quick Settings). The picker lists the Cast and AirPlay devices it finds, each tagged with its type; AirPlay 1 receivers are tagged "AirPlay 1". Use the same home Wi-Fi as the receiver: guest networks may block discovery.

If Wi-Fi is off, tap Wi-Fi settings to connect. Use Search again to refresh the picker after no devices are found or a search fails. Tap a device to connect; Cancel stops a connection attempt. The Disc keeps playing until the receiver is ready.

AirPlay PIN pairing uses a keypad on the Disc; enter the digits shown by the receiver and tap Pair. Successful pairing is remembered. If pairing fails before PIN entry, Beam keeps the failure on screen so you can try again. After a PIN or verification failure, Forget pairing clears the saved pairing before retrying. Password-protected AirPlay 1 receivers are not supported.

While you beam, the Disc stays quiet. Play, pause, skip, seek, volume keys and the volume dial act on the receiver. On V2.57, the physical play/pause key also pauses and resumes the Cast or AirPlay receiver when the key reader is available, without starting local playback. Other firmware keeps its previous key behavior. A press early in the handoff can cancel it. Now Playing says "Beaming to" with its name, or "Paused -" with its name when paused. Before starting, set all three volume-key actions (Press, Double Press and Long Press) to Adjust Volume under Settings > Controls. If they need changing, the picker explains this before listing devices and its Controls button opens that category directly. You cannot change them to Switch Track during Beam.

Compatible AirPlay receivers show the track's cover, title, artist and progress. TV remotes can play, pause and skip to the next or previous track where supported. Cast and AirPlay covers update with the track; Beam waits up to 15 seconds for a cover that is not ready when playback starts.

Library selections, Favourites, playlists and play modes control the remote queue. Up Next shows that queue and lets you jump to a track. During AirPlay beaming, hold an upcoming track for Play next, Remove from Up Next or Cancel. Unsupported entries show why they cannot play; automatic progression reports skipped tracks. Favourite toggles for the playing track are unavailable while beaming, lyrics follow the remote track, and Song Info hides the Disc's output sample rate. Cast listening can scrobble to Last.fm when enabled; AirPlay sending and receiving do not.

A Cast receiver Stop keeps the same song stopped on the Disc. Disc Play reloads it from its last usable reported position, or its known start position; invalid retained positions fall back to zero. This can be earlier than the actual stop.

Stop beaming ends the session. When the current track can continue on the Disc, it also resumes the last playback position once the receiver is known to have stopped. If Cast has no track to resume, the Disc stays paused. Cast also offers Play on Disc. After a different remote queue was selected, only the current track returns to the Disc. During AirPlay beaming, Play on Disc opens a confirmation: it can continue the original queue or, when that queue cannot be restored, play only the current track. Returning playback no longer briefly plays from 0:00 or flashes 0:00 on the clock. If stopping the receiver was not confirmed, the Disc warns that the TV may still be playing; stop it first. Choose Keep beaming to cancel the return while the session is active.

Beam to Cast supports MP3, AAC, Opus, Ogg Vorbis, and 16- or 24-bit FLAC and PCM WAV up to 96 kHz, in mono or stereo. Google Home Mini receivers accept FLAC up to 48 kHz. ALAC, AIFF, WMA, APE, DSD and WavPack cannot be sent to Cast. AirPlay decodes mono or stereo MP3, FLAC and PCM WAV at 8-384 kHz, and converts AAC, ALAC, Opus, Ogg Vorbis, WMA, APE and DSD for the receiver as it plays. AirPlay output is 44.1 or 48 kHz at 16 or 24 bits, depending on receiver support; AirPlay 1 uses 44.1 kHz at 16 bits. The Beam screen shows the output rate and bit depth and offers a Volume button. Unsupported files, SACD ISO files, CUE tracks and audiobooks cannot be beamed and say so.

Remote sessions hold off idle shutdown while in use. The sleep timer ends remote playback. Cast control messages are encrypted, but the Disc does not check the receiver's identity. Music and artwork are sent over plain HTTP on your local network. Use a network you trust. See [Privacy](PRIVACY.md) for network details.

### AirPlay Receiving

On V2.40 and V2.57, choose AirPlay Receiving as a source (Quick Settings > Source, or Settings > Network > Audio Source), then pick SNOWSKY DISC on your iPhone or Mac. The Disc must be on Wi-Fi. The row is hidden on V2.09 and V2.28.

The receiving view follows your theme and shows the track, artist and cover the sender provides. Use previous, play/pause and next to control playback. When the sender provides usable timing, Now Playing shows progress or elapsed and remaining time, depending on the theme. Timing stays hidden when it is unavailable.

If Wi-Fi disconnects, open Wi-Fi settings from the receiving screen. A failed or uncertain start offers retry. Options contains Return to Local and Source. Return to Local takes you back to local playback; if asked "Stop receiving and return to the Disc's music?", choose Return or Cancel. A sleep timer ends receiving. Idle power-off stays blocked while AirPlay Receiving is selected, including failed or uncertain receiving states.

### Up Next

Open Up Next from the music Options hub to see the current song and the player's upcoming order. Tap the current row to return to Now Playing, or tap an upcoming row to jump there. The list refreshes when the track or play mode changes and reports when the player's queue is being rebuilt. It shows at most 100 upcoming rows, with the rest summarized; local playback has no add, remove, or reorder action. During Beam it shows the remote queue; AirPlay offers the hold actions described above. Choosing a row returns directly to the existing Now Playing screen, without adding another copy to Back history.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/up-next.png" width="220" alt="Up Next"><br><sub>Current and upcoming songs</sub></td>
</tr>
</table>

### Song Info and lyrics

Song Info displays the current file's available title, artist, album, genre, format, sample rate, bit depth, bitrate, channels, duration, size, folder, and filename. Unknown bit depth, bitrate, channel count, and size are hidden; unknown sample rate and duration show "-". For a book the labels change to Author, Progress, and Total length, with Narrated by when available. Scroll the page to see lower fields and use Back to return.

Lyrics first looks for a local .lrc beside the song, then lyrics embedded in its tags; with Online Lyrics enabled it can look up missing words over Wi-Fi. Timed .lrc lines follow the track position and can be scrolled by hand; plain lyrics can be read as a scrolling page. The online switch affects diskOS's lookup only, so local or embedded words still work when it is Off. Tap Back to return to the song.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/song-info.png" width="220" alt="Song Info"><br><sub>Available track details</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/lyrics-timed.png" width="220" alt="Timed lyrics"><br><sub>Timed local lines</sub></td>
</tr>
</table>

### Equalizer

The Equalizer row offers Off, Jazz, Rock, R&B, Hip-Hop, Pop, Dance, Classical, Retro, Sibilance 1 and 2, and USER1 through USER10. Custom EQ shows ten fixed bands from 32 Hz to 16 kHz plus a master level; choose a USER slot, scroll sideways to reach more bands, and drag its sliders within -12 to +12 dB. The controls leave space for longer fitted page titles. If a slot cannot be read, the previous curve and slot stay visible; editing is refused until a successful read. Retry the slot selection. On firmware where the stock curve can be written, changes save to that slot and are sent to the player. On V2.57 the editor works like the stock one: each change edits one band of a ten-band USER preset, keeps the other bands and their Q values, and the saved row is read back after each change. Advanced parametric presets made elsewhere stay view-only.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/equalizer.png" width="220" alt="Equalizer"><br><sub>Ten-band editor</sub></td>
</tr>
</table>

## Your library

### Library

Library opens Songs, Albums, Artists, Genres, Playlists, Favourites, Folders, Books, and History. History contains Most Played and Recently Played. Tap a category and then an item to open its next level; tap a song to play it, or use Play and Shuffle at the top of a song list. Hold an album, artist, or genre row to play its songs, and use the Add to Playlist row inside an album, artist, or genre song list to add that displayed group. Drag along the outer edge to scroll a long list, or tap the A-Z control and a letter to jump; the left-edge right swipe remains Back.

Songs is the complete indexed music list. Artists and Genres open a list of their albums plus All Songs, while Albums opens an album's cover and tracks. Album View can switch the Albums list to Cover Flow: flick or drag the covers, use the rim to move through them, tap the centered album to open its tracks, or hold it to play the album. Cover Flow loads the covers it shows; until a cover is ready it shows a placeholder. Album Art Cache can also prepare covers in the background.

Artist, album artist and album sort tags set the order of Artists, Albums, A-Z and Cover Flow after a rescan; the names shown do not change. Missing or blank artist tags appear together under "Unknown artist"; open or play that group to find its songs. Returning from Now Playing to the top-level Songs, Albums, Artists, or Genres lists no longer reloads them. Back and returns from another screen restore the list position with the opened item in view. After a rescan, Cover Flow removes deleted albums and retries a failed reload.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/library.png" width="220" alt="Library"><br><sub>Library categories</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/all-songs.png" width="220" alt="All Songs"><br><sub>Indexed song list</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/artists.png" width="220" alt="Artists"><br><sub>Artist groups</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/artist-albums.png" width="220" alt="Artist albums"><br><sub>All Songs and album drill</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/genres.png" width="220" alt="Genres"><br><sub>Genre groups</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/album.png" width="220" alt="Album"><br><sub>Cover and track list</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/cover-flow.png" width="220" alt="Cover Flow"><br><sub>Album cover browsing</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/alphabet.png" width="220" alt="Alphabet"><br><sub>A-Z jump control</sub></td>
</tr>
</table>

### Search and keyboard

Tap Search on Home or in Quick Settings, then tap the wider search field below the page title to open the on-screen keyboard. Search matches indexed song, artist, and album information and shows song results; tap a result to play it, or tap X to clear the query. The keyboard has case, number and symbol, space, backspace, OK, and cancel controls; hold backspace to clear the field. Search shows at most 80 results and asks you to narrow a longer match list. Text over the input limit shows "Text too long" instead of being cut short.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/search.png" width="220" alt="Search"><br><sub>Empty search field</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/keyboard.png" width="220" alt="Keyboard"><br><sub>Text entry keys</sub></td>
</tr>
</table>

### Favourites and History

Use Add to Favourites in the Now Playing context panel, or enable the Quick Settings Favourite tile, to change the current song's state. Library > Favourites lists loved tracks; tap one to play it and hold one to remove it. Play and Shuffle act on the Favourites list. A failed favourite removal shows an error. Favourite toggles for the playing track are unavailable during Beam. History's Most Played and Recently Played lists let you tap a song to play it; their order follows listening history rather than the alphabet.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/favourites.png" width="220" alt="Favourites"><br><sub>Loved tracks</sub></td>
</tr>
</table>

### Playlists

Library > Playlists lists saved playlists with song counts. Use the field below the title to search playlist names and All/Engine to show every playlist or only Engine-linked ones. Tap New Playlist and type a name, or use Add to Playlist from the button above the Now Playing rating star, a playing song's Options panel, or a displayed album, artist, or genre group; choose a playlist in the picker. The destination picker has its own name search and All/Engine filter. Its Engine view contains editable playlists created in diskOS and mirrored to Engine; read-only playlists imported from Engine are not valid destinations. Tap a playlist to see its ordered songs, Play and Shuffle buttons, and its menu. Tap a song to play it, hold a song to remove that entry, or use the menu to Edit Name, Export to SD as M3U, or Delete Playlist after confirmation; deleting a playlist leaves music files alone. Settings > Library > Import Playlists searches the card for .m3u and .m3u8 files and imports recognized library tracks, keeping a separately named copy when a same-name list differs. Failed creation, additions, removals and imports report an error; failed creation keeps the keyboard and entered name open so you can retry.

#### Engine DJ playlists

When the card has an Engine library (`Engine Library/Database2/m.db`), its playlists appear in Library > Playlists with an `ENGINE OS` marker and follow Engine automatically. Library > Playlists is ordered by when each playlist was added, so after the first import the Engine lists follow the ones you already had, in Engine's order; a list added later in Engine comes after the earlier ones, a list Engine recreates moves to the end, and a playlist you create after the import comes after all of them. Playlists imported from Engine are read-only on the Disc:

- Names: a playlist inside folders is named by its folder path, root first, joined with ` / ` (for example `Sets / Warmup`), because the Disc has no folders. An empty title reads `Untitled`. Names are cut to 159 bytes. A name that another Engine list also has gets ` (2)`, ` (3)` and so on; a name that one of your own or a stock playlist already has (any letter case) gets ` (Engine)` added, and your playlist is left alone.
- Read-only: the playlist menu offers Export to SD only, holding a song shows "Engine playlists are read-only" and removes nothing, and the Add to Playlist picker does not list Engine playlists. Library > Playlists does list them.
- Updates: the Disc reads Engine at start-up, when it wakes, when the card returns, at the end of a scan, and after a rating is set on the Disc, together with the ratings sync (a read of an unchanged library stops early). A small "Syncing Engine..." pill appears for work that lasts long enough to see and stays until the staged playlist update finishes; it does not block touch. New, changed, renamed and deleted Engine lists are applied in small steps while you keep using the Disc, and "Engine playlists updated" is shown once when something changed. A list that Engine has emptied, or whose tracks are all gone from this card, is deleted on the Disc. A list renamed or moved to another folder with the same tracks is only renamed.
- Outgoing playlists: a playlist created with New Playlist in diskOS is editable and mirrored as a root playlist in Engine. Adding or removing songs, changing its name, or deleting it schedules another Engine sync. Existing Engine-imported playlists remain read-only and are never converted into outgoing lists. If its root title clashes, the Engine copy gets a stable ` (diskOS PID)` suffix. A semicolon in the local name is replaced with `-` only in Engine's title.
- Outgoing membership: order is preserved and duplicate Engine tracks are omitted. A song that the Disc knows but Engine has not indexed yet is left out without inventing an Engine Track row; the playlist remains pending and the song is retried on later syncs.
- Safety: before the first outgoing playlist or rating change, diskOS creates the same one-time backup under `Engine Library/Database2/diskOS/`. The playlist identity is recorded before the Engine transaction, so an interruption retries the same Engine list instead of creating duplicates. A deleted playlist stays as a hidden tombstone until its Engine row is removed.
- No changes are made while beaming (playback not on the Disc), while a scan runs, or if the card changes midway; the next trigger plans again. A list whose screen is open is not touched: one that has not been started is skipped until the next trigger, and one already being refilled waits until you leave its screen. If the Disc cannot write to its database for a moment, the update stops and is requested again, up to three times in a row. An update that is interrupted (a scan starts, the card changes, or you start beaming) can leave a list partly filled until the next update, which replaces it.

Limits:

- Only tracks on this card that the Disc has scanned are included; entries from another Engine library are skipped.
- Folders are flattened into names; smart lists are not read.
- A change made on the Disc to an Engine playlist (such as its songs or its name) is replaced the next time that list changes in Engine.
- Playlists the Disc did not import from Engine are never changed by the incoming import. A playlist created through diskOS is instead owned by its outgoing mirror. Stock playlists and M3U imports remain local. If you delete an imported Engine list in the stock player's own screens, the Disc forgets that the list was Engine's and recreates it at the next Engine or library change; a playlist you create there afterwards is treated as local, not as an Engine list.
- A playlist of your own that you later name like an Engine list shares that name until the next Engine or library change, when the Engine list gets ` (Engine)`.
- Only known Engine library versions are used, as for ratings. Reading imported playlists needs no backup; writing a diskOS-owned mirror does. A backup failure leaves the outgoing change pending while read-only imports can still update. No playlist changes are made when the card has no Engine library or an unsupported one, while the library is busy, or when Engine's playlist tables cannot be read. The log lines start with `engineplaylists:`.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/playlists.png" width="220" alt="Playlists"><br><sub>Playlist list and New Playlist</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/playlist-songs.png" width="220" alt="Playlist songs"><br><sub>Ordered playlist songs</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/playlist-menu.png" width="220" alt="Playlist menu"><br><sub>Rename, export, and delete</sub></td>
</tr>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/add-to-playlist.png" width="220" alt="Add to Playlist"><br><sub>Choose a destination list</sub></td>
</tr>
</table>

### Books and chapters

Library > Books lists indexed .m4b audiobooks separately from music, with author and saved progress. Tap a book to resume; after time away, diskOS rewinds the saved position slightly, and a finished book starts from the beginning. From a playing book, open Options > Chapters and tap a chapter to seek to its start; Book details opens the information page. The Now Playing moon offers End of chapter for books, and books stay in Single play mode. Chapters and narrator details load in the background; the chapter list shows "Loading chapters..." until ready, or "Chapters unavailable" if the information cannot be read. A failed position save shows an error; retry before relying on a new saved position.

### Browse Files

Library > Folders opens the microSD card as folders and files. Tap a folder to descend, the header Back control to ascend, or a supported file to request playback. Tapping a .cue sheet or an indexed SACD .iso starts its indexed tracks in track order. A file must already be in the library database: an unindexed selection reports "Not in library", and ordinary file playback uses the all-songs queue rather than a folder-only queue.

## Make it yours

### Settings

Settings has eight pages in display order: Playback, Audio, Network, Display, Library, Controls, Battery & Power, and Device. From Home, swipe left to Apps and tap Settings. Choose a page to reach its rows. Some rows open a picker or further controls. Short section headings inside longer pages are labels, not buttons. Scroll the pages by swiping; Settings does not use rim scrolling. Each page remembers its scroll position, choice pickers reveal the current selection, and setting shortcuts reveal the relevant row. Changing Outdoor Mode returns to its setting.

Switches sit on their rows. Tap a choice row to open its detail and use the arrows or choice list; sliders can be dragged. Equalizer and Saver Style open lists of choices. Most rows have no help line, with a few short hints such as Gain and ReplayGain. Actions such as Restart, Reset, and updates ask for confirmation where a change will be made. Firmware-specific controls explain when unavailable.

The tables show diskOS's defaults. Artists, Play Through Folders, Automatic Time, Charging Limit, Screen Rotation, and volume-key actions initially follow the saved stock-player values. Play Mode, Resume Playback, Gapless, Max Volume, and Balance keep the player's existing state at startup until a diskOS choice is saved.

### Settings: Playback

#### Playing music

| Row | Action and default |
|---|---|
| Play Mode | Sequential by default; choose Shuffle, Repeat One, Repeat All, or Single. |
| Resume Playback | Off by default; Position resumes the spot, Song reopens the last track. |
| Play Through Folders | Off by default; asks the supported stock player to continue to the next group. Available on V2.28, V2.40, and V2.57. |

#### Bedtime

| Row | Action and default |
|---|---|
| Sleep Timer | Off by default; choose 15, 30, 45, 60, or 90 minutes. Resets on restart. |
| When Sleep Ends | Pause by default; V2.57 can instead request Shut down. |

### Settings: Audio

Audio controls equalization, DAC options and output limits. SPDIF Output is available only in test builds; external USB Audio controls are absent from the normal build.

#### Equalizer

| Row | Action and default |
|---|---|
| Equalizer | Off by default; open the list of built-in and USER presets. |
| Custom EQ | Open the ten-band USER preset editor. |

#### Sound

| Row | Action and default |
|---|---|
| Gain | Off (Low) by default; switch On for High gain for demanding headphones. Unknown firmware says "Not on this firmware". |
| DAC Filter | Slow LL by default; choose Fast LL, Slow PC, Fast PC, NOS, or Wideband. |
| ReplayGain | Off by default; choose Track or Album leveling. |
| DRE | On by default; switch the player's Dynamic Range Enhancement on or off. |
| Gapless | Follows the stock setting until you choose here; switch gapless playback on or off. |

#### Output limits

| Row | Action and default |
|---|---|
| Max Volume | 120 by default; drag the cap from 10 to 120. |
| Balance | Centered at 0 by default; drag from -10 left to +10 right. |

### Settings: Network

Switch a radio on its row, tap the row to open it, rescan, and tap a listed device or network. Bluetooth Codec is available on V2.57; older bases say "Not on this firmware". Further taps are disabled while a radio starts. USB DAC makes the Disc a sound card for a computer. USB Storage gives the computer the card: eject it safely before returning to Local Playback.

| Row | Action and default |
|---|---|
| Wi-Fi | Switch the radio on the row; tapping the row while it is off turns it on, and tapping it while it is on opens scanning, connection, and saved-network details. |
| Bluetooth | Switch the radio on the row; tapping the row while it is off turns it on, and tapping it while it is on opens scanning, pairing, connection, and device details. |
| Bluetooth Codec | SBC by default; V2.57 offers AAC, LDAC Mobile, LDAC Standard, and LDAC High. The stock player applies the chosen codec; changing this row sends the choice at once. An unsupported headphone can fall back to SBC. |
| Device name | The Disc's network name (letters, digits and hyphens, up to 32 characters, starting and ending with a letter or digit) and the name Beam shows to receivers. Applies after a restart; needs a full flash of 1.2.2 or later. Reset this name returns to the stock default. |
| Bluetooth name | The name other Bluetooth devices see (printable ASCII, up to 32 characters and nine words). Reset this name returns to SNOWSKY DISC. A pending change applies when Bluetooth is available. |
| Audio Source | Open Local Playback, Bluetooth Receiving, AirPlay Receiving (V2.40 and V2.57), USB DAC, or USB Storage. Local Playback is the usual music mode. |

### Settings: Display

Display controls appearance and idle behavior. Changing theme or text size redraws the interface while music continues. Applying a theme can wait for radio work to settle; if it cannot complete, diskOS restores the previous choices and says "Couldn't apply the theme now". Outdoor Mode holds a light appearance and full brightness until switched off, then restores the saved appearance and brightness.

#### Screen

| Row | Action and default |
|---|---|
| Brightness | 40% by default; drag from 10% to 100%. Outdoor Mode holds full brightness. |
| Font Size | Medium by default; Small and Large affect list and body text, not clocks and titles. |
| Screen Rotation | Normal by default; 90, 180, or 270 degrees with a keep or revert prompt on V2.57. |
| Outdoor Mode | Off by default; light screens and full brightness. |

#### Appearance

| Row | Action and default |
|---|---|
| Theme | halo by default; open the list of eight themes. |
| Appearance | Dark by default; choose Dark or Light. |
| Accent Colour | Choose cover-derived color or a fixed color. |
| Animations | On by default; switch screen transitions on or off. |

#### Music and Home

| Row | Action and default |
|---|---|
| Now Playing | Cover by default; choose Cover or spinning Vinyl art. |
| Weather on Home | On by default; Off hides passive weather and skips startup and periodic background fetches. |

#### Screensaver

| Row | Action and default |
|---|---|
| Screensaver | 1 min by default; choose Off, 30 sec, 1 min, 2 min, or 5 min. Off skips the saver and dimming; Screen Off still applies. |
| Saver Style | Cover by default; open Cover, Analog, Minimal, Digital, Vinyl, or Custom. Custom opens image and overlay choices described under Screensaver and screen off. |
| Screen Off | 2 min by default; choose Off, 30 sec, 1 min, 2 min, or 5 min. |

### Settings: Library

#### Browsing

| Row | Action and default |
|---|---|
| Artists | By Artist by default, where featured artists ("feat.", "ft.", "featuring") get their own entry; By Album Artist uses album-artist tags as written. Unsupported firmware says "Not on this firmware". |
| Track Numbers | Off by default; show numbers in album song lists. |
| Album View | List by default; choose List or Cover Flow for Albums. |

#### Artwork and lyrics

| Row | Action and default |
|---|---|
| Online Album Art | Off by default; look up a missing album cover over Wi-Fi. |
| Album Art Cache | Covers only by default; optional background preparation When Idle or Idle & Charging. Covers share one cache on the card of up to 4 GiB that always leaves 1 GiB free; identical pictures are stored once, and older covers not on screen are removed when space is needed. |
| Online Lyrics | On by default; permit lookup of missing words over Wi-Fi. |

#### Maintenance

| Row | Action and default |
|---|---|
| Tag Encoding | Auto by default: guess legacy Cyrillic (CP1251) tags and CUE-sheet text. Western keeps the previous decoding; Cyrillic reads legacy text as CP1251. Use Rescan Library after changing the choice to apply it to existing songs; valid UTF-8 and UTF-16 tags are unchanged. |
| Rescan Library | Scan the card with progress shown; tap Stop to cancel pending scan changes. Until sort tags have been read once this row reads "Rescan for sort tags"; a rescan also reads WAV tags. |
| Import Playlists | Import recognized .m3u and .m3u8 lists from the card. |

### Settings: Controls

| Row | Action and default |
|---|---|
| Quick Settings | Open the tile picker and optional playback-control row. Choose up to six tiles, or five with playback controls; the picker shows the selected count and available capacity. Beam starts hidden. |
| Vol Keys: Press | Adjust Volume by default; on V2.57 a single press can instead Switch Track. |
| Vol Keys: Double Press | Adjust Volume by default; on V2.57 a double press can instead Switch Track. |
| Vol Keys: Long Press | Adjust Volume by default; on V2.57 a hold can instead Switch Track. |
| Back-swipe | 60 pixels by default; drag from 30 to 120 pixels to change the needed travel. |

### Settings: Battery & Power

The page opens with a battery summary with each reading on its own line: charge percentage, health, cycles and temperature. This is information, not a tappable row.

Low-battery notices warn at 10% or below and 5% or below. Each warning rearms after charging
to 12% or 7%, respectively; starting at 4% shows the 5% warning rather than both.
A full-battery notice announces 100% after charging has been observed.

On V2.40 and V2.57, a valid 0% reading while not charging shows "Battery empty" and starts
a 30-second countdown. Turn off now skips the countdown, rereads the battery state, and
follows the same playback-stop, card-drain and flush checks. Detected charging, a reading
above 0%, or unavailable battery or charging evidence cancels the countdown. If the checks
fail, diskOS keeps card access closed, withholds its power-off request and asks you to
restart. A failure while the screen is off shows the restart notice when the screen wakes.
This cannot prevent stock firmware or exhausted hardware from turning the Disc off. Other
firmware gets notices without diskOS's empty-battery shutdown.

| Row | Action and default |
|---|---|
| Charging Limit | Off by default; V2.57 can request the stock charging optimization, around 80%. |
| Idle Power-off | Off by default; V2.57 offers 5, 10, 30, 60, 90, or 120 minutes without playback or input. |

### Settings: Device

#### Language and clock

| Row | Action and default |
|---|---|
| Language | English by default; choose Simplified Chinese, Traditional Chinese, Japanese, Korean, Spanish, Portuguese, Italian, German, French, or Russian. Missing translated strings fall back to English. |
| Automatic Time | On by default; network time takes effect after the next restart and Wi-Fi connection. |
| Set Date & Time | Open the controls to set the clock by hand. |
| Time Zone | Automatic by default; open the list to choose a time zone. |
| 24-Hour Time | On by default; switch between 24-hour and 12-hour time. |

#### Startup

| Row | Action and default |
|---|---|
| Default UI | diskOS by default; choose Stock for future normal boots. |

#### Information

| Row | Action and default |
|---|---|
| Device Info | Open a dialog showing model, firmware, diskOS version and build identifier, addresses, storage, and battery charge, health and cycles. |

#### Updates

| Row | Action and default |
|---|---|
| Allow diskOS Updates | On by default when the installed image includes an update key; Off blocks download and staging, but a release check remains possible. |
| Automatic Update Checks | Off by default; when on, the Disc looks for a new release now and then over Wi-Fi and shows a one-time notice and a dot on the Update diskOS row. It never downloads or installs without your tap. |
| Update diskOS | Check for a later signed diskOS app update over Wi-Fi, then confirm download and restart. |
| Stock Update Guide | Find a stock-style update filename and explain the stock route; diskOS does not run it. |

#### Maintenance

| Row | Action and default |
|---|---|
| Restart | Confirm a restart; a busy card or failed flush can leave the device running with an error. |
| Reset diskOS Settings | Confirm reset of diskOS appearance and behavior choices, both Disc names and paired-device nicknames; music, pairings, Wi-Fi, Bluetooth, Last.fm, EQ, and audio settings remain. A new reset restarts partly completed work from defaults. If Bluetooth is off, settings reset completes and nickname clearing waits until Bluetooth is turned on; the dialog explains the wait. |
| Debug Mode | Off by default; enable temporary SSH over Wi-Fi with a new shown password. |

### Eight themes

Display > Theme has eight built-in themes; each also has a Dark and Light appearance. Tap a theme name to apply it and use Appearance to switch its variant. The theme changes fonts, colors, and layouts, while the available music and settings actions stay the same. The Now Playing screenshots above show the most visible layout differences.

Chinese, Japanese, and Korean names and titles use the stock font fallback across themes and text sizes. Gurmukhi, Devanagari, Urdu and Hebrew names use embedded Noto faces: Gurmukhi and Devanagari are shaped correctly, and Urdu and Hebrew read right to left. Zine and something retain their title faces for Latin-1 accented letters; zine also covers Cyrillic U+0400-U+045F in its own face. Theme case styling handles Latin-1, Latin Extended-A, and Cyrillic U+0400-U+045F letter pairs.

| Theme | What changes |
|---|---|
| halo | Rounded controls, a cover-centered Now Playing view, a large Home clock, and Home border progress. |
| something | Dot-matrix clock and titles, steady colon, dot arrows, and a dotted progress ring. |
| hi-fi | Faceplate rows with amber press lights, a segmented clock, and bezel-tick progress. |
| terminal | Monospace readouts, blinking header cursor, aligned playlist durations, a highlighted Now Playing label in Up Next, and a straight seek bar. |
| bauhaus | Bold capitals, geometric row bullets with press feedback, artwork in the left half of Now Playing, and a separate queue-position line. |
| blueprint | Figure numbers, row crosshairs, dimension marks, and cover crop marks. |
| stone | Uneven pebble controls, a split clock, and a fading progress arc. |
| zine | Taped headers, pressed-row underlines, typewriter text, and cut-out clock digits. |

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/theme-something.png" width="220" alt="Something Home"><br><sub>Dot-grid Home</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/theme-zine.png" width="220" alt="Zine Home"><br><sub>Paper Home</sub></td>
</tr>
</table>

## Network and apps

### Wi-Fi and Bluetooth

On Wi-Fi, use the switch to enable the radio, tap Rescan to refresh the list, tap a network to connect, and enter a password when asked. Tap a connected or saved network for its information and Forget action. Bluetooth offers its own switch and Rescan; tap a found device to pair or connect, and open a paired device's details for Connect when disconnected, Disconnect when connected, Use for audio, Rename or Forget This Device. Details load in the background with Checking or Unknown shown while information is unavailable. Connection failures identify the step that failed. The selected codec depends on what both the firmware and headphones support. Open a paired device's details and tap Rename to give it a nickname on the Disc (Use original name restores it). Nicknames use printable ASCII, up to 32 characters and nine words. Nicknames are stored on the Disc; the remote device's own name is unchanged.

Wi-Fi allows up to 75 seconds for a connection. Network details refresh as it completes; IP and router values appear only when the connection is ready.

### Apps, Last.fm, and weather

Swipe left from Home to Apps, then tap Last.fm, Settings, or an installed external app. An external app takes over the screen and touch input while it runs; its behavior depends on that app. Last.fm setup shows a QR code for entering your own API key and secret on a phone, then a second authorization step; after connection, toggle Scrobbling or tap Disconnect. Failed account or session setting saves are retried. Cast listening can scrobble; AirPlay sending and receiving do not. It is Off until you set it up; the setup page uses plain HTTP on your local Wi-Fi.

With Weather on Home enabled, tap the glance to open Weather. "Weather unavailable" is tappable too, so you can set the location before a reading is available. In Weather, choose a location manually or request automatic location. Weather shows when it last updated, and Refresh asks for a new reading. A failed or invalid reading keeps the last good one. Weather depends on Wi-Fi and the remote service, and starts no new fetch while it is off.

<table>
<tr>
<td align="center" valign="top" width="33%"><img src="tour/apps.png" width="220" alt="Apps"><br><sub>Built-in and external app tiles</sub></td>
<td align="center" valign="top" width="33%"><img src="tour/lastfm.png" width="220" alt="Last.fm"><br><sub>Scrobbling setup</sub></td>
</tr>
</table>

## Updates and safety

### Updates, startup, and power

1.2.2 users can install the signed 1.2.3 app update over Wi-Fi from Settings > Device >
Update diskOS if updates are allowed. It includes the matching cover helper and delivers
the 1.2.3 UI changes without a full flash. Fresh installs and older versions use the installer.
App updates do not replace stock firmware, the boot script or the image's minimum update epoch.
The boot-log correction and newer image minimum come with a full flash using the 1.2.3 installer.
The network name hook, per-flash identity and boot-script update-retention fix introduced in
1.2.2 require a full flash with 1.2.2 or later; see the [1.2.2 release notes](RELEASE_NOTES_1.2.2.md).
A download shows a progress bar with a percentage and a Cancel button, then Verifying and Saving.
With Automatic Update Checks on, a new release is announced once; downloading still needs your tap.
The release installer includes the diskOS release key by default; untick "Allow diskOS
updates over Wi-Fi" when flashing to omit it.
After restarting into a trial, playback can keep the update automatically. Otherwise, choose
Keep or Go back when asked. An update that fails its startup or health checks rolls back automatically.
Allow diskOS Updates can stop downloads on the Disc. Turning it off with a staged update offers
Discard or Cancel. An install without a key reports that updates are unsupported.

At startup, a light splits into two spectra across the disc, the diskOS wordmark appears
in the hub, and the hub opens to reveal the interface. The animation lasts about 2.4 seconds
and its glow follows the current theme's accent. The wordmark uses Archivo, matching the
website and installer.

The stock player handles the physical power button: one press blanks the display and another restores it. Touch wakes diskOS idle dimming or Screen Off, but a panel put to sleep by the stock player needs the power button. On V2.57, one power-button press also wakes diskOS Screen Off. Button wake restores your diskOS brightness.

When the sleep timer shuts the Disc down, or it powers off after being idle, with the screen on, the screen closes into the disc. A light travels once round the ring while the card is saved safely, and the screen fades to black when done. If saving cannot finish, the screen comes back. When the player announces a power-key shutdown, diskOS stops new card work, stops cover helpers and image previews, and attempts to drain and flush pending work before the player turns off. It joins a shutdown already in progress. It cannot guarantee flushing finishes before stock shutdown. If the player restarts, card access resumes and the library is checked again. Announcement behavior on every older firmware remains unverified. The charging icon follows the stock player's charging report and disappears when full; idle power-off does not run while charging, with AirPlay Receiving or Bluetooth Receiving selected, or using USB DAC or USB Storage. These idle holds do not cancel an explicit sleep-timer shutdown.

The physical play/pause button controls local playback through the stock player. While beaming on V2.57, it pauses and resumes the Cast or AirPlay receiver when the key reader is available; other firmware keeps its previous key behavior. The Volume Up and Volume Down keys adjust volume by default, or switch tracks according to the V2.57 Vol Keys settings. The separate Screensaver, Screen Off, Sleep Timer, and Idle Power-off choices control later idle behavior. For USB Storage, eject the card safely on the computer before changing modes; diskOS can refuse the switch when card ownership is uncertain.

### Limits

The scanner indexes common music formats and also recognizes AAC, OGG, OPUS, APE, AIFF/AIF, WMA, DSF,
DFF, DTS, external CUE sheets, and SACD ISO tracks; indexing a format does not ensure the stock
player can play it. V2.09 playlist and book playback may fail.

diskOS carries complete absolute track paths of up to 1023 bytes through the library,
playback display, lyrics, Song Info, playlists, artwork and Beam, including audiobook resume
and play history. Oversized paths are refused or skipped instead of cut short. An oversized
current-track report shows Track unavailable / Path too long. Sidecar artwork also needs
room for its filename. This is diskOS's path capacity; actual playback and the stock player's
reporting limit at that length remain unverified on each firmware. The separate stock folder
command still has a 511-byte payload limit.

Some mono FLAC, MP3, and Opus files can play slowed down, taking about twice as long
in the stock player. diskOS checks briefly for a missed track advance while the screen
is lit and checks once on wake, but advancing from one mono Opus file to another can
still leave the previous track on screen.

On V2.57, Wi-Fi can still be delayed or turned off after a restart when Bluetooth is saved on.
If Wi-Fi is off, turn it on in Settings > Network > Wi-Fi; if it shows no IP, reconnect there.

Beam: Cast and AirPlay receivers must be on the same Wi-Fi and may not appear on guest networks. Format limits are listed under Beam. Cast control messages are encrypted, but the Disc does not check the receiver's identity. Music and artwork are sent over plain HTTP on your local network. Use a network you trust.
### Safety and stock UI

Settings > Device > Default UI > Stock makes the stock interface the normal boot choice. To use the other interface for one boot, hold Volume Up from power-on until it appears; keep holding long enough for the switch to register. Both choices leave the diskOS image installed. To remove that image, the desktop installer restores a validated saved stock image or rebuilds one using **Get firmware** or **Browse...**. See [restore and recovery](INSTALL.md#restore-stock-and-recover) and [Get firmware](INSTALL.md#get-firmware).
