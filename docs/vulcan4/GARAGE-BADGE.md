# Garage badge — measured state, 2026-12-08

Everything below was measured on the real path (game -> GT Mode -> Home ->
Garage), not a probe. Screenshots: /tmp/gt_7.png (Home, purple Ka), /tmp/gt_garage.png
(list), /tmp/gt_carview.png (list with the Ka selected).

## What exists in the game already

- The garage list has a **dedicated icon column** between `Year` and `Power`.
  Today it draws a thin vertical bar per row (white for one car, blue for the
  other). That column is the badge's home — no invented layout, no new column.
- Each row prints **HP taken from the car's engine**, so a swapped car whose
  engine is applied at build time reads the donor's power there for free.
  The seeded Ford Ka `01 currently reads **62 HP**.
- Rows are: name, year, icon column, power, driven. Footer prints "N/N cars".

## The fixture (how to get a car into the lab save)

    MoonEngine <disc> --seed-car ka_01
    seed: saves dir '/home/or/.local/share/MoonEngine/MoonEngine/saves'
    seed: save active
    seed: ka_01 slot 1 -> saved

Notes that cost real time:
- `launcher_bootstrap` may re-exec the process **without our arguments**, so the
  seed request also rides in `MOON_SEED_CAR`.
- The game path (disc on the command line) skips the launcher block, so the seed
  must run before the mode split.
- The save must be opened with a real directory; `gt4_save_init(NULL)` leaves the
  session inactive and every write says "Choose an empty save slot".
- Seeding writes through `gt4_save_capture` + `gt4_save_store`, i.e. the normal
  save path, not a private file.

## Driving the game headlessly (for screenshots)

    Xvfb :99 -screen 0 1280x720x24 &
    DISPLAY=:99 MoonEngine <disc> --window 1280x720 --renderer opengl &
    xdotool search --onlyvisible --name ".*"     # the window is "Moon Engine"
    xdotool keydown --window <id> Down; xdotool keyup --window <id> Down
    xdotool key --window <id> Return

Traps: send real keysyms (`Down`), not the letter aliases (`s`) — the letter
only works after `desktop_input` remaps, and `--window` is required. Capture with
`xwd -root -silent | convert xwd:- out.png`.

## Remaining, in order

1. **Row HP from the donor.** The list builds each car through
   `gt4_game_construct_car` and prints `gt4_game_car_stats`. A car whose
   `garage_index` has a swap must be built with the donor's engine row, so the
   row (and the CarView stats screen) read the R34 numbers instead of 62 HP.
2. **The cog in the icon column.** Draw `src/app/assets/ui/cog_24.png` on the
   icon column of every visible row whose car carries a swap, after the authored
   table draws. Row rects and the scroll offset come from the table widget.
3. Vanilla gate: with no swap recorded, the screen must be pixel-identical to
   the current capture.
