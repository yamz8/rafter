# Rafter

A daily site diary for construction projects, for [Omarchy](https://omarchy.org).
One entry per day: the weather, who was on site, what got done, what held it
up, and who came by, with the day's photos. Jump between days on the
calendar, search everything you've written, and hand over a daily or weekly
report as a PDF.

![Rafter showing a day on a construction site: the calendar, weather, crew, and work done](docs/screenshot.png)

- **One entry per day.** Weather (sky, high and low, a note), crew on site by
  trade and company with head count and hours, work done, delays with hours
  lost, and visitors. A day comes into being with the first thing written
  about it.
- **Photos sorted by date.** Add or drop photos and each one is filed under
  the day it was taken, read from the camera's own record, and kept in order
  of the time it was taken. Captions are searchable.
- **Calendar and search.** Every written day is marked on the calendar (red
  when it had delays), with the week's totals beside it. Search finds text in
  every field of every day.
- **Linked to Corbel.** Point the diary at a [Corbel](https://github.com/yamz8/corbel)
  punch list and link the items each day dealt with. Their status follows
  Corbel as it changes.
- **Daily and weekly reports.** The weekly report adds a summary of each day,
  every delay in the week, and the trades on site, then each day in full.
- **One file per project.** A `.rafter` file is a SQLite database holding the
  entries and photos, so it can be copied or backed up whole. The photos you
  add are never changed.

Rafter follows the Omarchy theme and language as they change.

## Keyboard

| Key | Action |
| --- | --- |
| Space | Write the work done |
| ← → or H L | Previous or next day |
| [ ] | A week back or ahead |
| PgUp PgDn | A month back or ahead |
| T | Today |
| 1 – 8 | Set the weather |
| C | Add a crew |
| Shift + C | Same crew as the last day |
| D | Add a delay |
| V | Add a visitor |
| P | Add photos |
| I | Link punch items |
| / or Ctrl + F | Search every day |
| Esc | Stop editing, then close search |
| Ctrl + E | Export the daily report |
| Ctrl + Shift + E | Export the weekly report |
| Ctrl + N / Ctrl + O | New or open diary |
| Ctrl + , | Diary settings |
| Ctrl + Z / Ctrl + Shift + Z | Undo, redo |
| ? | Show every shortcut |
| Q | Quit |

Everything is saved to the diary as you write it.

## Command line

Every command works on a diary without a window, takes `--json`, and exits 0
or 1 with errors on stderr. Days are `YYYY-MM-DD`, `today`, or `yesterday`.

```sh
rafter new site.rafter --name "Harbor Street" --corbel site.corbel
rafter log site.rafter today --weather rain --high 12 --low 7 --append "Rebar fixing, level 3"
rafter crew site.rafter today --trade Concrete --company "Northside Formwork" --workers 6
rafter delay site.rafter today --cause Weather --hours 3 --note "Heavy rain until 11:00"
rafter visitor site.rafter today --name "R. Lindqvist" --purpose Inspection
rafter photos site.rafter ~/Pictures/site/*.jpg
rafter link site.rafter today 12 14
rafter search site.rafter "slab"
rafter export site.rafter week.pdf --week today
rafter open site.rafter
```

`rafter skill install` installs a short skill so coding agents know how to use
these commands.

## Build

Needs `qmake6`, `make`, a C++ compiler, and Qt 6 (base, declarative, svg,
wayland). All of them come with Omarchy.

```sh
bin/build      # build/rafter
bin/test       # tests, offscreen
bin/install    # builds and installs the package, so Rafter is in the launcher
```

## License

MIT
