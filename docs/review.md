# Review

Checked against `d91bdf7` on this machine (Omarchy, Qt 6.12.1). `bin/test` is green: 22 passed, 0 failed, 271 ms. None of the failures below are covered by those tests. There is no window test and no command-line test, which is why they stayed green.

Reproductions used `build/rafter` and a small `QQmlEngine` probe. Times and paths below are from that run.

## Wrong day, unit, or file

### The calendar is a day behind anywhere west of UTC

A `QDate` handed to QML becomes a JavaScript `Date` at UTC midnight. The calendar then reads it with `getFullYear()`, `getMonth()`, and `getDate()` (`CalendarPanel.qml` month/year bindings and `onDayChanged`; `Main.qml` `stepMonth`). Those are local components, so west of UTC they are the previous day. The header uses `toLocaleDateString`, which stays correct, so the title and the calendar disagree.

In `America/Los_Angeles`, 1 November 2026 is reported as 31 October. Page Down, which builds the next month from those getters, lands on 30 November instead of 1 December:

```text
QDate Nov 1 -> JS: {"iso":"2026-11-01","y":2026,"m":10,"day":31}
PgDn from Nov 1:   {"fromY":2026,"fromM":10,"fromD":31,"next":"Mon Nov 30 2026 GMT-0800"}
```

The same probe in `Asia/Jerusalem` and `UTC` kept 1 November. Clicking a day is fine: a local-midnight JavaScript date converts back to the right `QDate` in both zones. The bug is only in reading a `QDate` back through JavaScript getters. It is invisible on a machine east of UTC, which is most of the reason it was not caught.

`PgUp` / `PgDn` are also the only navigation keys that stay enabled while a text field has focus (`Main.qml`). Every other day key checks `!win.typing`. In a work log, Page Up jumps a month instead of scrolling, and west of UTC it jumps to the wrong day.

Fix: stop using JavaScript date getters on `backend.day`. Expose year, month, and day from C++, or format with `Qt.formatDate`, and move month stepping to `QDate::addMonths`.

### Switching °C and °F relabels the numbers

Settings writes `meta.units` and nothing else (`Backend::setImperial`). Temperatures already stored are not converted, and nothing warns that a 20°C day is about to read as 20°F.

```text
rafter log site.rafter 2026-10-21 --weather rain --high 20 --low 7
rafter show site.rafter 2026-10-21
# 2026-10-21
# Weather: rain, 20/7°C

sqlite3 site.rafter "UPDATE meta SET value='imperial' WHERE key='units';"
rafter show site.rafter 2026-10-21
# Weather: rain, 20/7°F
```

That update is what the °F button does. `rafter show --json` returns `high` and `low` and no unit, so an agent cannot tell which scale the numbers are in. The skill text says the unit is shown by `rafter show`.

The window accepts a Danish comma (`7,5`). The command line does not:

```text
rafter log site.rafter 2026-10-22 --high 7,5
# --high is a number from -80 to 160.
```

`Command::number` uses `QString::toDouble`, which is always the C locale. The window goes through `parseNumber` and `QLocale`.

Fix: convert existing highs and lows when the unit changes, or refuse the switch once any temperature has been written, and say so. Put `units` on every JSON command that prints a temperature. Parse CLI numbers the same way the window does.

### A legal JPEG fill byte drops the camera date

`exifTakenTime` treats every `0xFF` as the start of a marker that has a length. JPEG allows any number of fill bytes before a marker. One fill byte before the EXIF APP1 segment makes the parser miss the date, and the photo is filed on the fallback day instead of the day it was taken:

```text
taken.jpg      → 2026-03-15    EXIF DateTimeOriginal 2026:03:15 09:14:05
padded.jpg     → 2026-11-01    the same EXIF, one 0xFF fill byte, --day 2026-11-01
after-jfif.jpg → 2026-03-15    a JFIF APP0 segment, then the same EXIF
```

The add-photos filter offers `*.heic`. This Qt's `QImageReader` cannot read HEIC (`bmp` through `webp`, no `heic`). A fake `.heic` fails with `Unsupported image format`. WebP, TIFF, and PNG are readable, but their capture time is never read, because the parser returns immediately unless the file starts with a JPEG start-of-image.

There is no command and no control to move a photo onto another day, and importing the same file again stores a second row. `taken.jpg` added twice produced two rows for 2026-03-15. A retry after a partial `rafter photos` failure therefore duplicates the ones that already landed. The adds are not one transaction.

Photos with an empty `taken` sort first (`ORDER BY taken, id`), because an empty string sorts before an ISO timestamp. The test comment in `photosAreFiledByTheDayTheyWereTaken` says the undated photo should be last; the assertion expects it first.

Fix: skip `0xFF` fill bytes, and skip standalone markers that have no length. Do not offer HEIC unless a plugin can read it. Read EXIF from the other containers the picker already accepts, or say that only JPEG dates are used. Add a way to move a photo to the day on screen. Reject a file whose bytes are already in the diary. Put undated photos last.

## Reports and search

### The weekly "Workers" total is a sum of daily headcounts

Six people on Tuesday and the same six on Wednesday print as 12 workers. The trades table calls that same sum worker-days. From `pdftotext` of `rafter export week.pdf --week 2026-10-21`:

```text
Tue 20 Oct    6 workers    48 worker-hours
Wed 21 Oct    6 workers    48 worker-hours
Week          12           96              "2 days recorded"

Concrete      12 worker-days    96 worker-hours
```

`writeWeeklyReport` does `workers += e.workers()` and prints it under the column headed "Workers". A crew of 6 on site all week reads as 30 or more.

The week box in the window has a third definition. `Backend::week` counts only days that have an entry row. The calendar footer counts `marks`, which includes photo-only days. The PDF counts a day if it has an entry or photos. Three "days written" numbers for one week.

### A long weather note is cut off in the PDF

`Document::text` draws a single elided line. Work done wraps. The weather note does not. A repeated note exported with `--day 2026-10-22` came out as:

```text
Wind
Wind from the westWind from the westWind from the west…Wind fro…
```

Draw the note with `paragraph`, the same way work done is drawn.

### Search does not see the sky, and it stops at 200 without saying so

A day set to rain, note "Wet morning", did not match `rafter search rain`. The only hit was a delay whose text contained the word "rain". The sky is a field of the day, and the README says search finds text in every field.

Search also stops at `limit = 200` and still exits 0. A diary with 400 days whose work contained "slab" returned 200 hits and no truncation flag. The same scan runs on the GUI thread on each keystroke (`Store::search` loads every entry, one query batch per day). Four hundred days took 156 ms here. A multi-year diary will hitch, and the window will not say that later hits were dropped.

Include the weather name in the search text. Return a `truncated` flag, or page. Do the scan off the GUI thread once it is more than a handful of days.

### A punch item's floor is not kept

Corbel's floor is the plan name (`plans.name`). The link row remembers number, title, trade, and status:

```sql
CREATE TABLE links (
  id INTEGER PRIMARY KEY, entry_id INTEGER NOT NULL REFERENCES entries(id),
  position INTEGER, number INTEGER, title TEXT, trade TEXT, status INTEGER);
-- 1|1|0|12|Cracked tile|Tiling|0
```

The report fills the floor from the live Corbel file. When that file is gone, the floor column is blank even though the title and trade survive. Store the floor (and the assignee, if the report should keep it) with the link. There is no schema migration path yet: `Store::open` accepts any `user_version` from 1 up to `SchemaVersion` and never upgrades.

## Omarchy integration

### The window does not follow a light theme

The README says Rafter follows the Omarchy theme as it changes. It follows the accent, and red, yellow, and green for punch status. Everything else is hardcoded dark:

```qml
color: "#0e0e10"
Material.theme: Material.Dark
readonly property color panel: "#16161a"
readonly property color line: "#2a2a31"
readonly property color muted: "#9a9aa3"
```

`Theme::readColor` only looks up `accent`, `red`, `yellow`, and `green`. It never reads `mode`, `background`, or `foreground`. Shipped light themes include catppuccin-latte, flexoki-light, lupine, rose-pine, and white, all `mode = "light"`. On those, the desktop is light and Rafter stays a dark window. Weather icons are requested as `#ffffff`. Hover fills are `#24242a`.

Rounding is polled: `m_roundingPoll` runs `hyprctl -j getoption decoration:rounding` every second for the life of the process. Hyprland already announces `configreloaded` on its event socket once the new value is in effect. The poll also never stops while the window is inactive. The midnight "today" timer is the same kind of poll, every 60 seconds, also while inactive.

The color regex requires quotes. `accent = #112233` does not match. `accent = "#112233" # comment` does. Current Omarchy themes quote their colors, so this is latent, but it is the format the theme files are allowed to use.

`Material.roundedScale` is set on the window. It is not inherited; each control needs its own binding. A highlighted button (Daily report, New diary) lets Material color the caption, which is unreadable on a light accent such as kanagawa's `#dcd7ba`. Popups do not mirror. A `Popup` does not inherit the window's `LayoutMirroring`, so Arabic, Hebrew, Persian, and Urdu keep settings, the punch picker, and the photo viewer left to right.

The binary contains no `OMARCHY_LOOK_SCREENSHOT`. `omarchy agent look app -- ./build/rafter` cannot draw the window offscreen, and `--theme` / `--language` cannot be shown. Text sizes are fixed pixel sizes, so `omarchy display text size` does not reach the diary.

### `rafter skill install` misses the agent skill directory

Hype and Signed install into `~/.agents/skills/<name>/` and link that into `~/.claude/skills/`. Rafter only writes `~/.claude/skills/rafter/SKILL.md`:

```text
HOME=/tmp/rafter-review/home rafter skill install
# Installed /tmp/rafter-review/home/.claude/skills/rafter/SKILL.md
```

OpenCode, Codex, and the other harnesses on this machine load `~/.agents/skills`. The install command does not put the skill where they look.

The open diary is not watched. `src/skill.md` already tells an agent that command-line edits show up only after a reopen. Two windows on the same file have the same stale view until the next save, which re-reads SQLite. A save of one field does re-read the row first, so it will not wipe a concurrent edit of a different field, but the screen can show yesterday's text while the file has today's.

## Command line

- `rafter unlink` of a number that is not linked still prints `Unlinked` and exits 0. Nothing was removed, and a non-blank entry is rewritten so its `updated` timestamp moves.
- `rafter delay` and `rafter visitor` cannot remove or correct a row. `rafter crew` can, with `--remove`. An agent that followed the skill and logged the wrong delay cannot undo it without a window.
- `rafter corbel --clear` ignores `--json` and does not check that `setMeta` succeeded.
- `rafter new` uses `QLocale::system()` for the default unit. The rest of the app formats with the locale `Translator` set from the Omarchy language. Those two are not the same once the language and the system locale disagree.

## Smaller things

- Fields save on blur or Enter, not per keystroke. The help line "Everything is saved as you write it" is not true for the field that has focus if the process is killed.
- `Backend::openProjectAt` probes the file, then calls `m_store.open(path)` and ignores the result. `Store::open` closes the current connection first. A failure on that second open drops the diary that was open and can store an empty `lastProject`.
- Photo import, PDF export, and search run on the thread that serves the window. A folder drop has no progress and cannot be cancelled. Closing the window does not wait on them, because they are not background jobs.
- Changing a caption snapshots every JPEG on that day into the undo stack, before and after (`snapshot(day, true)`). SQLite row ids are reused, which is why a delete bumps `generation`, but a caption edit does not need to copy the bytes of the other photos.
- Deleting a photo is immediate. Undo lasts until quit. There is no confirm.
- `openProjectAt` and the command line do not set a SQLite busy timeout. Corbel reads do (`QSQLITE_BUSY_TIMEOUT=2000`). Two writers fail at once with "database is locked" instead of waiting.
- Default trade and cause names are translated when `trades()` and `causes()` are read, but those properties notify `suggestionsChanged`, not a language change. After a live language switch they stay in the old language until some other edit refreshes them. An error string kept in `m_error` has the same problem: it was translated once.
- `en.json` only carries plural forms, which is intentional. The other catalogs are da, de, es-MX, and fr. Omarchy has about fifty languages. That is a coverage gap, not a defect in the four that shipped.
- The package recipe and `bin/install` live in this repository. Other Omarchy apps keep the recipe in `omarchy-pkgs` and build with CMake, with `.github/workflows/test.yml` running the same `bin/test` on every push. There is no workflow here. `qmllint --unqualified disable src/*.qml` reports layout warnings (`width` / `height` on items inside a `Layout`) that the tests never see. On Qt 6.12 a 10×10 rectangle inside a `RowLayout` still measured 10×10, so those warnings are not a visible break today.

## What is fine

The store round-trips rows, refuses a Corbel file and a text file, and restores an entry without deleting photos unless the snapshot carried them. Undo returns to the day it changed. Crew copies from the previous crew day and skips a trade and company already listed. A normal EXIF JPEG, including one with a JFIF segment in front, is filed on the camera's day and re-encoded no larger than 2000 px on the long side, without touching the original. Corbel links remember title, trade, and status, and a linked item that Corbel no longer has is marked missing. Reports are written through `QSaveFile`. On this Qt, `directWriteFallback` already defaults to false. The portal picker subscribes to the request path before the call and replaces a dialog that never answers.
