# SoulFu: Back From The Dead

3D action RPG in C (SDL2 + OpenGL 1.x), originally 32-bit only. The whole game is one translation
unit: `source/soulfu.c` `#include`s every other `.c` file, so build with `make`, never compile
files individually.

## Build and run

- macOS (Apple Silicon or Intel): `brew install pkg-config sdl2 sdl2_net libvorbis libogg jpeg-turbo`, then `make`.
  The Makefile builds 64-bit on Darwin; other platforms still use `-m32`.
- Submodules (`sdp`, `slc`, `ssc`, `s3mc`) must be initialised: `git submodule update --init --recursive`.
  `sdp` and `slc` need a final `return 0;` in `pack()` / `to_lan()` to build with Apple clang
  (fix is not upstream; apply it locally if `make` fails with "Error 1" in the data step).
- `make` builds the `debug` target (`-g -DDEVTOOL`), the tools, the `.LAN`/`.RUN` files and `datafile.sdf`.
- Run from the repo root (`./soulfu`): it reads `datafile.sdf` from the current directory, writes
  `LOGFILE.TXT` (startup info, window/drawable sizes) and `CONFIG.DAT`.
- Game assets/scripts live in `datadir/` (`*.SRC` scripts are compiled to `*.RUN` by `ssc`).

## 64-bit port: how pointers work (important)

The engine stores pointers in 4-byte fields (datafile index, object records, compiled scripts) and
the script VM does arithmetic on them (`base + offset`). To keep that working:

- `source/arena.c`: every game allocation (`malloc`/`calloc`/`free` are macros for `sf_*`) comes from
  one contiguous 2 GB virtual arena. A pointer is stored as its 32-bit offset from the arena base.
- Use `ptr_to_u32(p)` / `u32_to_ptr(v)` / `u32p(v)` to convert, `sdf_read_ptr(loc)` / `sdf_write_ptr(loc, p)`
  for 4-byte slots. Never cast a pointer to `int`/`unsigned int` directly, and never use
  `*((T**) record+off)` on records: those slots are 4 bytes, `T*` is 8.
- Pointers outside the arena (static buffers, literals) get a 16 KB window at `0xF0000000+`; offsets
  beyond that window are not supported.
- Small values (< 0x1000) pass through unchanged so `NULL` and sentinels like `1` keep working.
- Arrays of slots (`frame_data_start`, `texture_file_data_block`, ...) are `unsigned int*`, not `unsigned char**`.
- Find leftovers with: `cc -fsyntax-only -Wint-to-pointer-cast -Wpointer-to-int-cast -Wincompatible-pointer-types -Isource ... source/soulfu.c`
  (use `-Wno-everything` first, `-w` would hide them).

## Other platform gotchas

- Casting a negative `float` to `unsigned` wraps on x86 but saturates to 0 on arm64. Go through `int`
  first: `(unsigned short) (int) (f)`. This already broke character facing/movement once; look for it
  when something "always goes one way". `-fsanitize=float-cast-overflow` finds more.
- `display.c`: the game renders at `screen_x * screen_y`; `display_set_viewport` letterboxes it into the
  real window (fullscreen/HiDPI) and `display_window_to_game_x/y` map the mouse the same way. Go through
  these for any new viewport or mouse code.
- `char` signedness and `long` size differ from the original target; prefer fixed-width types.

## Not yet verified on 64-bit

Combat, spells, save/load, network game, long play sessions, 32-bit Linux builds.

## Adding a language

Files to touch: `language/<NAME>.txt` (Latin-1, same 329 lines/numbering as `ENGLISH.txt`), `#define` in
`datadir/DEFINE.TXT`, `SystemSet(SYS_LANGUAGEFILE, ...)` in `datadir/LANGUAGE.SRC`, a flag block in
`datadir/WMAIN.SRC` (plus a 64x32 `datadir/=<FLAG>.PCX`), and the `translated_paused` array in `source/soulfu.c`.

- **Datafile names are max 8 characters** (`PORTUGUESE.LAN` overflows a stack buffer in `sdf_find_index`
  and aborts at startup). Use short names like `PTBR`.
- The font (`=ASCII.PCX`) has accented lowercase letters (Latin-1 0xE0-0xFF) but no accented capitals
  (0xC0-0xDF): don't start words with accented capitals.
- The selected language is byte 67 of `~/.soulfu/CONFIG.DAT`.

## High resolution and HD textures

- Resolutions: `screen_sizes_xy` in `source/soulfu.c` (slot 15 = `{0,0}` = native desktop size); the list shown in
  `datadir/WSETTING.SRC` is built with `StringAppend` because `ssc` limits a string literal to ~126 characters.
- The window is HiDPI (`SDL_WINDOW_ALLOW_HIGHDPI`); Native uses `SDL_WINDOW_FULLSCREEN_DESKTOP` so the drawable is 2x on Retina.
  Anisotropic filtering (max 16x) is applied only to textures without a color key.
- Textures (`datadir/*.JPG`, color-keyed `=*.PCX` sprites, `=ASCII.PCX`) were upscaled with Real-ESRGAN
  (`realesrgan-x4plus-anime`, 4x, capped at 512 because the loader rejects larger textures). Originals are in git history.
  Sprites keep their color key (pixel 0,0, in palette index 255) and the mask was rebuilt at high resolution.
- Not upscaled on purpose: window UI (`=WIN*`), flags, `=NET*`, and map tiles `=MP*` (tiling textures would show seams).

## Gamepad

- `source/input.c` / `source/gamepad.c` open pads with `SDL_GameController` and write them into the same `joystick_*` arrays as old joysticks,
  using fixed virtual button indices (`GP_BTN_*` in `source/gamepad_logic.h`, 16 of them). `joystick_is_gamepad[slot]` tells them apart; the mapping is
  fixed (ZL = left weapon, ZR = right weapon, X = special 1 (jump), Y = special 2 (talk), A/B = menu only (activate/cancel, not game actions), D-pad down = inventory, D-pad left/right/up = status panels, Back = map in the top right corner, Start = Escape, left stick = move, right stick = camera, LB/RB = zoom) and
  `CONFIG.DAT` is untouched. The player's device must still be set to a joystick in the controls window (one time).
- Pure logic (dead zone, focus neighbour, key repeat) lives in `source/gamepad_logic.h` and is tested with `make test`.
- Menus: widgets call `gp_ui_register(kind, x0, y0, x1, y1, object, item, sub)` while their window is drawn (see `WINDOWIMAGE`, `WINDOWSLIDER`,
  `WINDOWMINILIST`, `WINDOWINPUT` in `runsrc.c`). `gp_ui_update()` (after `input_read()`) moves the focus, puts `mouse_x/y` on the widget and turns A into a
  left click, B into Escape. During a game only the windows listed in `gp_ui_game_windows` capture the pad (HUD windows must not). In a menu the right stick moves a free cursor; outside menus L3/R3 toggles it.
- To make a new kind of widget navigable, register it in its opcode; no script changes are needed.
- Test shell note: there is no `timeout`; run `./soulfu &`, `sleep`, `kill`.
- Inventory/equipment: while a WSTATUS panel is open (`SYS_PADINVENTORY`), its slots (`RowIcon`, sentinel alt text `2` = `GP_KIND_ITEM`) are focus targets.
  A picks up (mouse button held) and A again drops, B cancels or closes the panel, ZL/ZR/X/Y over an item equip it into that slot (left, right, special 1, special 2), RB is a right click (use/equip), X is a right click only in other menus. Alt text `1` = plain button.

## Dodge

- `ITEM_DODGE` (id 5, `datadir/IDODGE.SRC`) is a normal item like Talk: equip it in any of the 4 action slots (it starts in the inventory, `item08`, of new
  characters; existing saved characters don't get it). It hops toward the left stick (backwards with no stick) and attacks/spells still work during the hop.
- The hop uses `ACTION_JUMP` on purpose (items only accept STAND/WALK/JUMP/DOUBLE). The script sets `dodge` (safety timer), `dodgex`, `dodgey` (velocity * 100 + 128,
  character bytes 218/220/221); `charact.c` holds that constant horizontal velocity until landing, then stands still until `ACTION_JUMP_END` ends.
- The icon `=IDODGE.PCX` is a placeholder (the Jump icon with red/blue swapped).
