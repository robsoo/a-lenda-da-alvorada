# 🌅 A Lenda da Alvorada (The Legend of the Dawn)

[🇧🇷 Português](README.md) · 🇬🇧 English

A pixel-art adventure game, made with care to actually be played:
exploration, puzzles, bosses, hidden secrets, and a heroine in a cowboy
hat. It was born as a little browser game and grew into a native app for
the **Powkiddy V90**.

> *"Sofia, the night never ends..."*

Inspired by the creator's favorite game, **The Legend of Zelda: Link's Awakening** — a fan-made tribute with its own identity: Sofia, her grandfather's hat, and the sunny Sunflower Fields.

## Screenshots

|  |  |
|---|---|
| ![Sunflower Fields](screenshots/03-girassois.svg) | ![Lagoon of Stars](screenshots/02-lagoa-das-estrelas.svg) |
| ![Map](screenshots/05-mapa.svg) | ![Crystal Caverns](screenshots/04-cavernas.svg) |
| ![Prisma, the Weaver](screenshots/06-prisma.svg) | ![Crystal Heart](screenshots/01-coracao-de-cristal.svg) |

## The story

The **Crystal of the Aurora** has shattered, and the night refuses to end.
Sofia — a brave girl with a braid and light-brown skin — takes her father's
sword and the **cowboy hat inherited from her grandfather**, who once
guarded the village, and sets out to reunite the crystal's fragments and
bring the dawn back.

Along the way she meets Dona Lina, Tomas, Marina, Bia the blacksmith, Rui
the fisherman, Elder Sora, and Otto the merchant — and faces guardians, a
lake serpent, a pirate captain, the Eclipse Queen, and much more. After
the dawn, the adventure continues through the Sunflower Fields and the
Crystal Caverns.

## The game

- **72 rooms** connected in a linear, pre-architected metroidvania-style
  world: village, forest, temple, lake, harbor, glass desert, eclipse
  tower, sunny sunflower fields, and crystal caverns.
- **12 bosses** with sealed doors, telegraphed attacks, and AI that reads
  the distance, varies its moves, feints, and goes into a fury — each one
  grants a permanent power (Aurora Spin, Stone Skin, Blade of Light, Serene
  Tide, Perfect Reflection, and more).
- **Metroidvania-style map** with place names, points of interest (shops,
  NPCs, checkpoints, bosses, chests), and Sofia marked where you are.
- **Real secret rooms**: no outline and no location hint on the map. Just a
  little jingle and sparkles in the air when you enter a room that hides
  something... the rest is up to you. 😉
- **Items and equipment**: a stunning boomerang, a bow with fire and ice
  arrows, bombs, a chain hook, a wind cape, a stone hammer, a lantern, ice
  boots, reinforced and mirrored shields — and a certain cape that only
  thorough explorers will find.
- **Varied puzzles**: blocks and buttons, crystals, bells, light mirrors,
  weight plates in sequence, slippery ice, and more.
- **Twilight Mode**: a remixed, harder campaign with a timer and its own
  save, for those who already beat the game and want to suffer a little.
- **Boss Arena**: a boss rush against all 12 bosses, with healing between
  fights.
- **Dusk visuals**: amber and violet palette, fireflies, detailed 16-bit
  pixel art — with the sunny Sunflower Fields as a contrast.
- **Synthesized music and sound effects**, dialogue in Portuguese and
  English, any button advances conversations, and **Continue** resumes
  exactly where you left off.

## Controls (Powkiddy V90)

| Button | Action |
|---|---|
| D-pad | Move / navigate menus |
| **Y** | Sword (hold and release = Aurora Spin) |
| **A** | Use item / talk / interact / confirm |
| **B** | Roll (dodge with brief invincibility) / back |
| **X** | Swap equipped item |
| **L** | Change arrow type (normal / fire / ice) |
| **R** | Guard with the shield (hold) |
| **Select** | Open the map |
| **Start** | Pause |
| **Select + Start** | Save and exit |

The shield also blocks frontal projectiles on its own, without pressing
anything — but it won't protect your back. Just saying.

## How to install on the Powkiddy V90 (MiyooCFW)

1. Download the game package from the **Releases** page of this repository
   and unzip it.
2. Copy the `games/lenda-auralia/` folder to the `games/` folder on your
   memory card.
3. Copy the shortcut file to `gmenu2x/sections/games/` on the card.
4. Turn on the V90, open the games menu, and choose **A Lenda da Alvorada**.

To update to a newer version, just copy over your current installation —
your save is kept. No firmware changes needed: to uninstall, delete the
folder and the shortcut.

## How to build

### V90 version (`v90/`)

Requires the Miyoo static-uClibc toolchain (Docker image
`miyoocfw/toolchain-static-uclibc`). Point `MIYOO` to the extracted
toolchain root (or `/opt/miyoo` inside the official Docker image):

```sh
cd v90
make MIYOO=/path/to/toolchain   # builds lenda-auralia.elf (ARM, static)
make test                       # desktop build + validation + selftest
```

The game runs on SDL 1.2 over the framebuffer: a 160×120 logical
resolution scaled ×2 with nearest-neighbor to the 320×240 screen,
preserving the pixel art without blur.

## Versions

- **Powkiddy V90 (native)** — the complete version: 72 rooms, 12 bosses,
  map, Twilight Mode, and Arena. Source code in [`v90/`](v90/).
- **Web** — the same adventure in the browser, with keyboard and touch
  controls.
- **2D Platformer** — a platformer sequel with the same characters is in
  development. 👀

## Credits

- **Created by Robson** — Zelda fan, designer, director, and official
  tester of every version on his V90.
- **Muse** — creation partner: programming, pixel art, and music.
- **Honorable mention to Gemini**, which created the first version of the
  game, from which all of this was born.

Made to be played and beaten by anyone. If you find a secret room, don't
tell anyone where it is. 🤫
