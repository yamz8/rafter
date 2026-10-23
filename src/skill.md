---
name: rafter
description: |
  Work with Rafter construction site diaries (.rafter files): read and write
  a day's weather, crew, work done, delays, and visitors, add site photos,
  link Corbel punch items, search past entries, and export daily or weekly
  report PDFs. Use for any request about a site diary, daily log, daily
  report, or a .rafter file.
---

# Rafter

A Rafter diary is one `.rafter` file (SQLite) holding one entry per day and
the day's photos. Change it only through the `rafter` command; none of its
commands need a display.

## Commands

Days are `YYYY-MM-DD`, `today`, or `yesterday`.

- `rafter new site.rafter --name "Harbor St" [--units metric|imperial]
  [--corbel site.corbel]` creates a diary.
- `rafter days site.rafter --json [--from DAY] [--to DAY]` lists the days
  written, with workers, delay hours, and photo counts.
- `rafter show site.rafter 2026-10-24 --json` shows one day in full.
- `rafter log site.rafter today --weather rain --high 14 --low 8
  --weather-note "Showers until noon" --append "Poured level 2 slab"` writes
  weather and work done (`--work` replaces the text, `--append` adds a line).
  Skies: clear, partly-cloudy, overcast, rain, storm, snow, fog, wind.
- `rafter crew site.rafter today --trade Electrical --company "Volt & Co"
  --workers 4 --hours 8` adds a crew (`--remove` with a trade or company
  takes it off).
- `rafter delay site.rafter today --cause Weather --hours 2 --note "..."`.
- `rafter visitor site.rafter today --name "J. Ortiz" --company "City"
  --purpose Inspection`.
- `rafter photos site.rafter a.jpg b.jpg [--day DAY] [--caption TEXT]` adds
  photos; each goes to the day its EXIF says it was taken, else `--day`.
- `rafter corbel site.rafter --set site.corbel --json` links a Corbel
  project and lists its punch items; `rafter link site.rafter today 12 14`
  and `rafter unlink ...` attach items to a day by number.
- `rafter search site.rafter "rebar" --json` finds text in every entry.
- `rafter export site.rafter out.pdf --day today` or `--week today` writes
  the daily or weekly report.

Every command takes `--json`, exits 0 on success and 1 on failure, and writes
errors to stderr. `rafter <command> --help` lists its options.

## Working with the person

- If they have the diary open in the app, it shows your changes the next
  time it is reopened; tell them to reopen it.
- `rafter open site.rafter` opens the app for them; it needs their desktop,
  so do not wait on it.
- Temperatures are in the diary's unit, shown by `rafter show`.
