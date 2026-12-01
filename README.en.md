# Haiku Softphone

*Other languages: [Русский](README.md), [Italiano](README.it.md).*

A SIP softphone for Haiku OS, built on [`libre`](https://github.com/baresip/re)
(SIP/SDP/RTP stack; PJSIP is not available on Haiku) and the Media Kit
(audio capture and playback). Works with Asterisk/FreePBX: registration,
outgoing and incoming calls, full-duplex G.711 µ-law audio (8 kHz, mono,
20 ms frames).

Deskbar icon (an owl), call notifications, call recording, audio filters for
the microphone and the headphones (stereo included) with a settings window,
and an interface in eight languages.

## Features

### Calls
- Registration on a SIP server with digest authentication; the "Profile" tab
  (server, AOR address, login, password). Saving restarts the engine without
  restarting the program.
- Outgoing calls: manual dialling (Enter in the "Call to" field also
  dials), a dial pad, call history, and an address book from `~/people`
  (People contacts; right-click chooses the work, home or mobile number, or
  adds a new one).
- Until the PBX answers, the headphones play a "connecting" tone (your own
  file: `sounds/connecting.*`, see "Settings files"), then the ringback
  tone. "Early media" (183 Session Progress) is played at once; if the PBX
  only sends 180 Ringing, the phone plays the ringback itself.
- Incoming calls: 180 Ringing, a ringtone, "Answer"/"Decline" buttons.
- **Call recording.** The red-circle button under the dial pad (during a
  call): the first press starts recording (the circle blinks red and
  grey), the second stops it; recording also stops when the call ends.
  File: stereo WAV, 8 kHz, 16 bit, in
  `~/config/settings/Haiku-Softphone/recordings/`, named
  `Out-YYYY-MM-DD_HH-MM-SS-number.wav` (`In-` for incoming calls). The left
  channel is the microphone after the plugins (what the other party hears),
  the right channel is the other party's voice before the headphone
  plugins. Remember: in many countries recording a call requires telling
  the other party.
- **Mute.** The microphone button below the record button: a black
  microphone means the other party hears you, a red crossed-out one means
  they do not (silence is sent). The microphone level meter keeps showing
  the real level. Outside a call both buttons do nothing.
- **Call history.** A recorded call is marked "R". Double-click a row to
  call back. Right-click opens a menu: call back, listen to the recording
  (system player), copy the number, add to the address book (a window with
  name, number type, number, email, company; the file is created in
  `~/people`), show the recording in Tracker (opens the `recordings`
  folder).

### Windows and indicators
- **State on the tab.** A coloured dot to the left of the extension: grey
  means no answer yet, green registered, yellow an incoming call, blue a
  call in progress, red an error or no connection. The last message is
  shown in the tooltip above the tab.
- **"Info" window** (the button next to "Cancel"): an event log in the level
  meter colours (dark green background, green text, errors in orange), the
  last 1000 lines kept in memory. "Keep a log" writes everything to
  `~/config/settings/Haiku-Softphone/log/softphone-YYYY-MM-DD.log` (one file
  per day, at most 5 MB; addresses and numbers stay in it). "Verbose" turns
  on an extended log: SIP message trace (first line, addresses, size;
  passwords are never written), local address and RTP port, codec and media
  address, the first packet, RTP statistics every 5 s (received, lost,
  jitter, sent) and a total when the call ends, and repeated "Registration:
  200 OK" lines. Verbose lines are technical English and are not translated.
- The "Info" and "Contacts" windows dock to the main window and move with it
  (drag them by the frame to detach).
- **Deskbar.** An "owl eye" icon with a state dot (grey - not registered,
  green - registered, blinking yellow-orange - incoming call, blue - in a
  call, red - error). Click shows or hides the window, right-click opens a
  menu. Closing the window with the close button minimises the program to
  the Deskbar (calls are still received); "Quit" exits.
- **Notifications** from Haiku for incoming, missed and declined calls and
  for the start of a conversation; clicking one shows the window.
- Level meter: the left track is the microphone, the right one the headphones.

### The "Settings" and "About" menus
- **Locale.** "Default" (the system language) or any of the eight languages
  (each named in its own language). The choice is stored in the `language`
  file in the settings folder and takes effect after a restart (the program
  offers to restart).
- **Audio.** The "Audio parameters" window with "Microphone" and
  "Headphones" panels. One row is one plugin: a drop-down list, a "-" button
  (remove from the chain) and a hexagon button (plugin settings). An empty
  row appears at the bottom as soon as the previous one is filled. The row
  order is the chain order: files in the plugins folder are numbered by
  position (`10_name.so`, `20_...`; `H10_name.so` for headphones). Plugins
  are copied from `../plugins` (the folder above the program's folder;
  `*.so` files directly there and in subfolders `name/name.so` are found).
  A new chain takes effect from the next call.
- **Plugin settings** (the hexagon). A universal window: the plugin
  describes its own parameters (name, default, "from" and "to", step,
  description) and the window draws sliders (0/1 parameters become
  checkboxes). "Save" writes the plugin's config, "Reset" restores the
  defaults. If there is no config yet, it is created as soon as the plugin
  is added.
- **About -> Help** opens a short help window (translated into all
  languages): what the program is, codecs, plugins, the library SIP is built
  on, the license and authorship.

## Project layout

```
main.cpp, gui.*      the application and window (BApplication/BWindow), tabs,
                     contacts, "Info" window, history, menus, notifications
sip_engine.*         the engine: SIP/RTP (libre), Media Kit, G.711, recording,
                     plugin chains; knows nothing about the window (messages only)
recorder.*           call recording to stereo WAV
audio_window.*       the "Audio parameters" window (devices, volume, plugin chains)
audio_devices.*      Media Kit device list/opening, microphone and headphones test
plugin_settings_window.*  the universal plugin settings window
help_window.*        the "Help" window
settings.*           profile settings, language, folders, audio.conf
tray.*, eye_icon.h   the Deskbar icon (a replicant) and its icon
events.*             texts of engine events (translatable)
plugin_api.h         the plugin interface (version 1)
plugin_host.*        loading plugin chains, reading their parameters
libre-patches/       libre patches for Haiku (script + pif.c.diff)
BUILD_LIBRE_ON_HAIKU.md  how to build libre on Haiku
plugins/             ready-made plugins: each has its own folder and Makefile,
                     common/ (shared headers), a top Makefile, README
icons/               icon sources (SVG): the owl with a handset, and the eye
translations/*.tsv   translation dictionaries (en -> language)
tools/               mkcatkeys.sh, check_translations.py, make_hpkg.sh (package)
softphone.rdef       signature, flags, version and the application icon
README.md, README.en.md, README.it.md   the description in three languages
LICENSE              the MIT license
```

Dependencies: `main -> gui -> sip_engine`, `gui -> settings`; the engine
knows nothing about `gui`. The GUI calls engine methods (`Call`, `Hangup`,
`AnswerIncoming`, `RejectIncoming`, `StartRecording`, `SetMute`, ...); the
engine answers the GUI only through a `BMessenger`.

Threads: the GUI; the `libre` thread (`re_main`); the Media Kit capture thread
(`BMediaRecorder`); the playback thread (`BSoundPlayer`); the recording thread
(`recorder`). Any access to `libre` from outside its thread is wrapped in
`re_thread_enter()`/`re_thread_leave()`.

## Building

You need Haiku with `gcc`, `make`, the development headers, and a built
`libre` in `~/re` (headers `~/re/include`, library `~/re/build/libre.so`).
Building `libre` on Haiku (four patches and a ready script) is described in
`BUILD_LIBRE_ON_HAIKU.md`; the patches are in `libre-patches/`.

The program is built with the Haiku makefile-engine:

```sh
make catkeys            # locales/en.catkeys from the sources
tools/mkcatkeys.sh      # locales/<language>.catkeys from translations/
make                    # the program (the icon from softphone.rdef is embedded)
make bindcatalogs       # embed the translation catalogs
```

Without translations a plain `make` is enough. After editing
`B_TRANSLATE(...)` strings, check the dictionaries:
`python3 tools/check_translations.py`. Plugins are built separately
(`cd plugins/gate && make`, or `make` in `plugins/` for all of them).

Run:

```sh
LD_LIBRARY_PATH=~/re/build ./softphone
```

**Deskbar and `libre.so`.** The Deskbar icon is a replicant: the Deskbar
loads the program's executable into itself, so `libre.so` must be where the
loader will find it (for example `~/config/non-packaged/lib/`). Without it
the program starts from a terminal with `LD_LIBRARY_PATH`, but the Deskbar
icon will not appear.

## Settings files

Everything lives in `~/config/settings/Haiku-Softphone/`:

| File | What |
|---|---|
| `settings` | the profile: server, AOR, login, password (a flattened `BMessage`) |
| `language` | the interface language from the "Locale" menu (no file - the system language) |
| `audio.conf` | general audio settings; `antialias=0` turns off the low-pass filter before downsampling |
| `plugins/` | the `*.so` plugins and their `*.conf` configs |
| `sounds/connecting.wav` | your own "connecting" sound while dialling (also `.mp3`, `.ogg`, `.flac`, `.aiff`); it loops, so put pauses in the file itself. No file - a quiet "pi-pip" tone |
| `recordings/` | call recordings |
| `log/` | the working log (if "Keep a log" is on) |
| `call_history.txt` | call history (the fifth field of a row is the recording names); an old file from the current folder is migrated automatically |

The old files (`Haiku-Softphone-settings`, `Haiku-Softphone-audio.conf`) are
migrated on first start.

## Filter plugins

Put a `.so` into `~/config/settings/Haiku-Softphone/plugins/` (or pick a
plugin in the "Audio parameters" window) - from the next call the sound goes
through it. Two chains, by file name:

- `10_gate.so`, `20_echo_church.so` ... - the **microphone** (your voice, going
  to the other party);
- `H10_compressor.so`, `H20_stereo_expander.so`, `H30_light_hall.so` ...
  (the letter `H`) - the **headphones** (the other party's voice).

The order is alphabetical by file name. Stereo plugins (with a
`softphone_plugin_process_stereo` function) turn on stereo output in the
headphone chain. The recommended headphone chain:

    H10_compressor.so -> H20_stereo_expander.so -> H30_light_hall.so

Ready-made plugins: a low-cut (50-250 Hz), a de-esser, a gate, two echoes,
a flanger, "bad line", a compressor, a stereo expander, a "light hall" and
two joke ones - "Michael Jackson" (chorus) and "Robot". Building, parameters
(`softphone_plugin_params`) and writing your own plugin are in
`plugins/README.md`. Plugin names and descriptions are not translated.

## Installing into the system (hpkg)

The program is meant to be installed by a package into `/boot/system/apps/Haiku-Softphone/`:

- plugins (`*.so`, or in subfolders `name/name.so`) are in `plugins/` there;
  the "Audio parameters" window looks for them first in `plugins/` next to
  the program, then in `../plugins` (the build tree), and copies the chosen
  ones to `~/config/settings/Haiku-Softphone/plugins/`;
- a default "connecting" sound may be put in `sounds/connecting.*` next to
  the program (the user's file in the settings folder takes priority);
- everything writable (profile, language, history, recordings, log, plugin
  configs) lives in `~/config/settings/Haiku-Softphone/`, so the program's
  folder stays read-only;
- `libre.so` must be where the loader finds it (for example
  `/boot/system/lib/`): the Deskbar icon needs this too.

### Building the package

```sh
tools/make_hpkg.sh              # build everything and package it
tools/make_hpkg.sh --no-build   # package what is already built
VERSION=0.9.1~beta2 tools/make_hpkg.sh
```

The script (run it on Haiku) builds the program, the translation catalogs
and all plugins, lays the files out in `package-build/stage` and creates
`package-build/haiku_softphone-<version>-1-<arch>.hpkg` with `package
create`. The package also contains `libre.so` (from `~/re/build`, or
`LIBRE_DIR=...`); dependencies: `haiku` and `openssl3`. To check the layout
without packaging use `--stage-only`. To install, copy the `.hpkg` to
`~/config/packages/` (for yourself) or `/boot/system/packages/` (for everyone).

## License

© 2026 Stanislav Korobov. Haiku Softphone is free software under the MIT
license (the `LICENSE` file). SIP is provided by [libre](https://github.com/baresip/re)
(Creytiv.com, Alfred E. Heggestad and contributors; BSD 3-Clause). The
program was created with the help of the AI Claude (Anthropic).

## Icons

`icons/softphone_owl.svg` is the application icon (its HVIF is embedded in
`softphone.rdef`); `icons/softphone_owl_eye.svg` is the eye for the Deskbar
(HVIF in `eye_icon.h`; the state dot is added by the program). To change the
drawing: Icon-O-Matic -> Import SVG -> edit -> Export as HVIF/rdef, then
update `softphone.rdef` and/or `eye_icon.h`.

## Translations

Dictionaries are `translations/<language>.tsv` (`English string<TAB>translation`):
`ru`, `de`, `fr`, `es`, `it`, `be`, `eo`. To add a language: a file
`translations/xx.tsv`, the code in `LOCALES` in the `Makefile`, the language
name in `tools/mkcatkeys.sh` and an item in the "Locale" menu (`gui.cpp`),
then `tools/check_translations.py`. The de, fr, es, it, be and eo
translations have not been checked by native speakers.

## Known limitations

- **No echo cancellation (AEC).** Without headphones the other party may hear
  their own echo.
- **One call at a time.** A second incoming call gets `486 Busy Here`; there
  is no call waiting or second line. One profile.
- **The password** is stored in the settings file in plain text.
- **A missed call** is detected only if the engine saw the caller cancel (CANCEL);
  otherwise an incoming call may "hang" in the window.
- **Microphone resampling** is linear interpolation: enough for voice.
- Capture formats: `B_AUDIO_SHORT`/`FLOAT`/`INT`/`UCHAR`; otherwise the buffer
  is dropped (the level meter stays at zero).
- Only G.711 µ-law (A-law is also accepted on receive), no encryption (SRTP/TLS).
- "Show in Tracker" opens the recordings folder but does not select the file.

## Audio troubleshooting

If the level meter does not move during a call:
1. In Cortex, check that the application's node is connected to the system
   audio input.
2. The log ("Info") shows the capture format and filter chains when the call
   is established; if the format is not in the list above, that is the cause.
3. If sound goes only one way, look at how the RTP packet is built
   (`rtp_send()` in `sip_engine.cpp`: `RTP_HEADER_SIZE` bytes must be reserved
   before the payload). Turn on "Verbose" in the "Info" window: it shows SIP
   and the RTP statistics.
4. If a plugin is suspected, remove it in the "Audio parameters" window (the
   "-" button) or delete its file from `plugins/`; loading errors are printed
   to the terminal.
