<p align="center">
  <img src="showcase/logo.png" alt="BlastBullets2D, the bullet hell plugin for Godot 4" width="640"/>
</p>

<h1 align="center">BlastBullets2D: the bullet hell and projectile plugin for Godot 4</h1>

<p align="center">
  <b>Fire tens of thousands of bullets, lasers and danmaku patterns in Godot 4, about 60 times faster than one node per bullet.</b><br>
  A C++ GDExtension you drive from the inspector and GDScript (or C#): bullet hells, shmups, twin-stick and top-down shooters, survivors-likes and tower defense.<br>
  Free and open source (MIT), prebuilt for Windows, macOS, Linux, Android, iOS and Web. No C++ knowledge needed.
</p>

<p align="center">
  <a href="https://github.com/nikoladevelops/godot-blast-bullets-2d/actions/workflows/tests.yml"><img src="https://github.com/nikoladevelops/godot-blast-bullets-2d/actions/workflows/tests.yml/badge.svg" alt="Tests"></a>
  <a href="https://github.com/nikoladevelops/godot-blast-bullets-2d/releases"><img src="https://img.shields.io/github/v/release/nikoladevelops/godot-blast-bullets-2d" alt="Latest release"></a>
  <img src="https://img.shields.io/badge/Godot-4.8%2B-478cbf" alt="Godot 4.8+">
  <img src="https://img.shields.io/badge/platforms-Windows%20%7C%20macOS%20%7C%20Linux%20%7C%20Android%20%7C%20iOS%20%7C%20Web-blue" alt="Windows, macOS, Linux, Android, iOS, Web">
  <img src="https://img.shields.io/badge/license-MIT-green" alt="MIT license">
</p>

<p align="center">
  <img src="showcase/clips/hero.webp" alt="Godot 4 bullet hell: spiral bullet waves from a boss in the Arcane Barrage demo, made with BlastBullets2D" width="720"/>
</p>

**Contents:** [Why](#why-blastbullets2d) · [Made for](#made-for) · [See it in action](#see-it-in-action) · [Features](#every-feature-at-a-glance) · [vs. one node per bullet](#blastbullets2d-vs-one-node-per-bullet) · [How it is so fast](#how-it-is-so-fast) · [Runs everywhere](#runs-everywhere) · [Examples](#learn-from-the-examples) · [Install](#install) · [Your first boss in 5 minutes](#your-first-boss-in-5-minutes-no-code) · [Set up your game](#set-up-your-game) · [Handle hits](#handle-hits) · [Recipes](#recipes) · [Spawning from code](#spawning-from-code) · [Performance](#performance) · [Limits](#limits) · [Multiplayer status](#multiplayer-status) · [Rules worth knowing](#rules-worth-knowing) · [FAQ](#faq) · [Reference](#reference) · [Upgrading to 5.0](#upgrading-from-4x-to-50) · [Building and testing](#building-from-source-and-running-the-tests)

## Why BlastBullets2D

BlastBullets2D is a projectile system for Godot 4, written in C++ as a GDExtension: a bullet spawner with a live pattern editor, a pattern generator and a pooled bullet engine for 2D games with a lot of projectiles. You never write C++: you add nodes, fill in resources in the inspector, and connect signals in GDScript.

- **Fast.** One volley is one MultiMesh draw and one physics area, not one node per bullet: [about 60 times less frame time and 35 times less memory](#blastbullets2d-vs-one-node-per-bullet) than the usual `Area2D` + `Sprite2D` bullet scene. The plugin's own work for 10,000 flying bullets is about **0.11 ms** per physics tick, and for 8 auto-firing bosses with homing, splitting and graze keeping ~10,000 bullets alive about **0.27 ms** (Ryzen 7 8840HS, the shipped release build). Volleys, lasers and attachments are pooled automatically.
- **Patterns without math.** `BulletSpawner2D` has **33 pattern sources** (ring, fan, spiral, flower, rose, star, heart, rain, walls with gaps, Lissajous, any `Path2D`, your own markers...) with a **live preview in the editor**, 20 one-click presets, spin, bursts, telegraphs, fire budgets and boss phase sequences.
- **Every bullet-hell system, already integrated:** homing and orbiting, bouncing, curves, wobble, gravity, `Path2D` movement patterns, graze (near misses), boids flocking, bullets that split, bullets that fire bullets, lasers (beams, bolts, curvy snakes), bullets that turn into coins, a sound mixer, slow motion, per-bullet colors and lifetimes, animated `SpriteFrames` art, particles that follow bullets.
- **Safe to use.** Every signal fires while the bullet is still alive (read it, heal it, split it), handlers may free anything, and wrong settings fail loudly with a message that says what to fix. Every feature is covered by an automated test suite (more than 3,000 tests) that also runs on the release build, under memory and undefined-behavior sanitizers, and under seeded fuzzing.
- **Documented in the editor.** Every class, property, method and signal has in-editor help (<kbd>F1</kbd> or Ctrl+click), and the inspector warns about missing setup.
- **Smooth on every screen.** Built-in physics interpolation draws bullets, their attachments, trails and lasers between physics ticks, so 120 Hz and 144 Hz monitors get smooth motion.
- **Every platform:** Windows, macOS, Linux, Android, iOS and Web, prebuilt (x86 and ARM). Version 5.0.0 runs on Godot 4.8 and newer ([Runs everywhere](#runs-everywhere)).

## Made for

- **Bullet hell and danmaku** games: boss patterns, spell cards, graze scoring, bombs that clear the screen.
- **Shoot 'em ups (shmups)**, vertical or horizontal scrollers.
- **Twin-stick and top-down shooters**, arena shooters, survivors-likes and "bullet heaven" games (auto-fire weapons, thousands of projectiles, XP gems and coins that fly to the player).
- **Tower defense and action roguelites** that need many projectiles, homing missiles, lasers and splitting shots.
- **Top-down worlds** where shots pass behind trees and in front of characters (Y-sorting, one switch).

Less of a fit: projectiles that must push rigid bodies, and 3D games.

**Videos:** [Trailer](https://www.youtube.com/watch?v=OJK7201pzsE) · [Features showcase](https://www.youtube.com/watch?v=SeyD1YVIZss) · [Tutorial part 1](https://www.youtube.com/watch?v=L10sHF4BnLs) · [Tutorial part 2](https://www.youtube.com/watch?v=R2olIyF7aPQ)

## See it in action

Every clip and screenshot below is **Arcane Barrage**, a complete bullet-hell game built only with the plugin's nodes and resources: a wizard against four bosses, six spells, graze scoring, bombs that turn bullets into gems and a 16,000-bullet stress test.

| | |
|---|---|
| <img src="showcase/clips/lasers.webp" alt="Charged laser beams sweeping the arena" width="360"/><br>**Lasers:** charged beams that sweep, lock-on and curvy snakes | <img src="showcase/clips/swarm.webp" alt="A homing, flocking swarm" width="360"/><br>**Homing and flocking:** a swarm that hunts but keeps its distance |
| <img src="showcase/clips/galaxies.webp" alt="Counter-rotating galaxies and an orbit cage" width="360"/><br>**Spin, emitters and orbiting:** bullets that fire bullets, cages that circle you | <img src="showcase/clips/stress.webp" alt="Sixteen thousand bullets" width="360"/><br>**16,000 bullets** with the boss fight running, still at a steady 60 FPS |

| | | |
|---|---|---|
| <img src="showcase/screenshots/hive_spirals.jpg" alt="Spiral waves around the Hive Mother" width="250"/> | <img src="showcase/screenshots/laser_sweep.jpg" alt="Laser beams sweeping the arena" width="250"/> | <img src="showcase/screenshots/rose_storm.jpg" alt="A rose-shaped bullet storm" width="250"/> |
| <img src="showcase/screenshots/serpents.jpg" alt="Curvy laser serpents hunting the wizard" width="250"/> | <img src="showcase/screenshots/twin_galaxies.jpg" alt="Two counter-rotating bullet galaxies" width="250"/> | <img src="showcase/screenshots/stress_16k.jpg" alt="The 16,000-bullet stress test" width="250"/> |

**Get the whole game:** the complete Arcane Barrage project (every boss, attack and spell as short, commented code, plus its art, music and sound) is a thank-you for supporters on [Ko-fi](https://ko-fi.com/realnikich) and [Patreon](https://patreon.com/realnikich). Open it to see how a full bullet hell is put together with the plugin.

## Every feature at a glance

Everything below is set up in the inspector (each node and resource has in-editor help, <kbd>F1</kbd>) and can be changed from GDScript while the game runs.

| Feature | What it gives your game | Where |
|---|---|---|
| **33 bullet patterns** | Ring, fan, spiral, multi-spiral, flower, rose, star, heart, polygons, rain, walls with gaps, waves, Lissajous curves, aimed cones, any `Path2D`, your own markers. Layers, fill-inside and 20 one-click presets | `BulletSpawner2D` → Patterns |
| **Live pattern preview** | The editor draws a dot and an arrow for every bullet before you press play | `BulletSpawner2D` → Preview |
| **Shape bursts** | Any pattern as one thing that grows out of a point, turns or closes in and stays itself: heart fireworks, imploding stars | Shape Burst |
| **Fire timing** | Fire rate, bursts, warning telegraphs, fire budgets, boss phase sequences (`spawn_pattern_list`), one-off shots | Shooting |
| **Weapon upgrades** | Power-ups as resources: more, bigger, faster, piercing or bouncing bullets, lasers that chain and reflect, a faster trigger; add them to a gun and take them away again | Bullets, Lasers, `BulletModifiers2D`, `LaserModifiers2D` |
| **Spin and movement** | Turning or swinging patterns; a spawner that travels a `Path2D` with easing while it fires, bullets inheriting its motion | Spin, Movement |
| **Bullet motion** | Speed, acceleration, speed and direction curves, gravity, wobble, spin, `Path2D` movement patterns, per-bullet lifetimes | `BulletVolleyData2D` |
| **Homing and orbiting** | Bullets that chase a group, a node, the mouse or a point, with turn rate, delay and range; bullets that circle a target | Homing, Orbiting |
| **Formations** | Bullets that fly into slots around a node, ride along as a shield, wingmen or a tail, leave on command as a salvo and come back like boomerangs | `BulletFormation2D`, Formation |
| **Escorts** | Bullets that fly around other bullets: shards circling an ice bolt, moons, an atom, a shield. They follow every curve, shoot on their own, break away to circle or dive at enemies and come back; escorts can have escorts | `BulletEscort2D`, Escorts |
| **Y-Sorting** | Top-down worlds: bullets, trails, attachments, effects and lasers pass behind trees and in front of enemies like any y-sorted node; a beam is cut where it passes something. One switch, nothing moves in the scene tree, free while off | `BulletFactory2D`, Y-Sorting |
| **Health, statuses and explosions** | Enemies that take damage, flash, burn, freeze and die without a script; 18 ready-made statuses (fire, ice, poison, lightning, lava, stone...) that stack and lie over each other, 20 explosions with area damage, camera shake and fragments. All of them can be changed, or drawn by your own shader; sprites with a shader of their own show them too (one `#include` of `shaders/status_surface.gdshaderinc` and one line) | `BulletHurtbox2D`, `BulletStatus2D`, `BulletExplosion2D` |
| **Zones** | Areas that answer the bullets they touch: shields that throw them back (as the player's own if you like), parries, bomb rings, bullets into pickups, black holes, wind and time bubbles; nothing is too fast for them | `BulletZone2D` |
| **Characters** | Enemies, bosses and a player without a script: a player with input, guns and lives, actors with states (chase, orbit, dash, navigate...), phases at a share of their health, waves of enemies that can be used again instead of copied (`BulletWave2D.reuse_characters`) and health bars. [A whole game in 16 steps](QUICKSTART.md#your-first-game-16-steps-no-script) | `BulletPlayer2D`, `BulletActor2D`, `ActorState2D`, `BulletWave2D`, `BulletHealthBar` |
| **Turrets** | A node that finds a target (nearest, weakest, the one that walked farthest...), turns to it, leads it and lets the guns under it shoot only while it points there: towers, tanks, aiming enemies, a mouse-aimed arm | `BulletTurret2D` |
| **Bounce and ricochet** | Bullets that bounce off walls and bodies (round or flat), with sparks, sounds and the wall's normal | Bounce and Ricochet |
| **Graze** | Points for near misses: up to four rings around the player | Graze, `GrazeZone2D` |
| **Flocking (boids)** | Swarms that chase together but keep their distance | Flocking, `BulletFlock2D` |
| **Splitting** | Bullets that burst into children on death, a hit, a bounce or a timer, generation after generation | Splitting, `BulletSplitData2D` |
| **Bullets that shoot** | Every flying bullet fires another spawner's whole pattern (fireworks, mines, carriers) | Emitter Bullets |
| **Ready-made weapons** | 31 of them, picked from a menu on the spawner: flamethrower, freeze ray, homing missiles, tesla coil, shotgun, water jet, fireworks... in any color. Under a `BulletTurret2D` each is a finished tower | `weapon_preset`, `apply_weapon_preset()` |
| **Lasers** | Charging and sweeping beams, beams that burn while the trigger is held, bolts, curvy snakes; walls, reflections, piercing, lock-on, presets; **lightning** in ready-made colors, shapes and textures (`LaserLightning2D`); 23 bodies drawn by a shader: flames, ice, water, plasma, rainbow (`LaserBodyLook2D`) | `LaserSpawner2D`, `LaserData2D` |
| **Bullet vs bullet** | Shots that cancel enemy bullets, beams that cut them, bullets that bounce off each other, shields and bombs | Clash, `BulletClash2D` |
| **Pickups** | A bomb turns every bullet into coins or gems that burst out and fly to the player | `BulletPickupData2D` |
| **Bullet looks** | 60 ready-made ones (fireballs, ice shards, lightning balls, poison, smoke, sand...): body, tail, particles and circling shapes drawn by one shader on the graphics card, in one draw call per volley. Any color or gradient, your own textures and shader code; bursts when a bullet hits, fires or flies | `BulletLook2D` in the bullet's data |
| **Art and effects** | `Texture2D` or animated `SpriteFrames` bullets, per-bullet colors, scale-in, trails, spawn / hit / death / bounce effects, any scene (particles, lights) riding a bullet | Appearance, Sprite Effects, Attachments |
| **Sound** | A mixer for thousands of bullets: variations, voice limits, ducking, distance and camera culling, hums that ride bullets | Sound, `BulletSoundData2D` |
| **Time and game feel** | Slow motion for the bullet world or one attack, hit-stop, area clears, despawn bounds | `BulletFactory2D` |
| **Hits you can trust** | One handler for every hit in the game, the bullet still alive in it; custom data (damage, element, team) per bullet; piercing; continuous collision for very fast bullets | Collision, [Handle hits](#handle-hits) |
| **Debugging** | See what the physics sees: every hitbox (the pool's too), marks where bullets hit, bounced and left, a card with everything about the bullet under the mouse, also while the game is paused; live monitors, setup warnings on the node, a live inspector in the examples (<kbd>F2</kbd>) | `BulletFactory2D`, [Debugging bullets](#debugging-bullets) |

## BlastBullets2D vs. one node per bullet

The usual way to make bullets in Godot is a small scene (an `Area2D` with a `CollisionShape2D` and a `Sprite2D`) instanced once per bullet. It is fine for a few hundred bullets; a bullet hell needs thousands. Here are both ways side by side, with the same bullets: same count, same circle hitbox, same speed, and every node bullet moved by **one** manager script (the cheapest way to move many nodes from GDScript).

| Bullets on screen | Frame time, one node per bullet | Frame time, BlastBullets2D | Nodes | Memory added |
|---|---|---|---|---|
| 1,000 | 0.30 ms | **0.017 ms** (18× less) | 3,002 vs **7** | 10 MB vs **0.4 MB** |
| 5,000 | 2.7 ms | **0.065 ms** (42× less) | 15,002 vs **7** | 51 MB vs **1.4 MB** |
| 10,000 | 7.9 ms | **0.13 ms** (62× less) | 30,002 vs **7** | 102 MB vs **2.7 MB** |
| 20,000 | 17.6 ms | **0.24 ms** (73× less) | 60,002 vs **7** | 204 MB vs **5.5 MB** |

Spawning 10,000 bullets at once takes 74 ms as nodes (a visible hitch) and 4.8 ms as one volley. A frame at 60 FPS has 16.7 ms for *everything* (your game logic, physics, drawing): with nodes, 10,000 bullets eat almost half of it before anything is drawn; with BlastBullets2D they take under 1%.

These bullets fly through open space, where the plugin takes their hitboxes out of the physics. In a dense fight, where most bullets touch something, most of the time is Godot's physics finding the hits, and the gain is much smaller: measure your own scene.

<sub>Median of 3 runs, Godot 4.8, Ryzen 7 8840HS, the plugin's debug build, headless (so neither side pays for drawing: with a window, the nodes also draw one canvas item per bullet while a volley is one MultiMesh draw call). "Frame time" is the whole frame: physics, the scene tree and the plugin. Reproduce it with [`tools/compare_nodes_vs_plugin.gd`](tools/compare_nodes_vs_plugin.gd).</sub>

## How it is so fast

Godot's nodes are built to be flexible, so every node pays for notifications, a transform that is kept up to date, a draw item and its place in the scene tree. A bullet needs none of that. BlastBullets2D skips it:

- **No node per bullet.** All bullets of one shot (a *volley*) live in flat C++ arrays: positions, speeds, lifetimes, homing targets, each feature in its own array. Moving 10,000 bullets is one tight loop over memory that sits side by side, with no scene tree in it and no script call per bullet.
- **One draw call per volley.** A volley is drawn by one `MultiMesh`, and its new positions go to the GPU in one upload per frame instead of one draw item per bullet.
- **One physics area per volley.** All bullets of a volley share one `Area2D` body in the physics server and one collision shape resource. Godot's physics still finds every hit; it just never creates a node, a body and a shape object per bullet.
- **Pooling everywhere.** A volley whose bullets are gone goes back to a pool and is reused by the next shot of the same size, and so are lasers and attachments (the particles or lights that ride bullets). Once the pools are warm, a running level creates no new objects; `populate_bullets_pool` can warm them while the level loads.
- **Nothing allocated per bullet, nothing sent to the engine per bullet.** Sines, cosines and inverse transforms are worked out once per tick, not once per bullet; memory is reserved once and reused.
- **You pay only for what you use.** A feature that is switched off costs one check per tick, not one per bullet: plain bullets run the plain loop.
- **Patterns are computed once.** A spawner generates its pattern when a setting changes and only moves and turns it for each shot (one small matrix multiply per bullet). Spinning or moving a spawner never rebuilds its editor preview.
- **Smart features, not brute force.** Graze is plain math in the tick (no extra physics areas), and with many targets each bullet only tests those near its path. Flocking finds neighbors through a spatial grid. Bullet-vs-bullet clashes sort bullets into grid cells and test each pair once. Laser hits test groups of beam segments with one box first. The sound mixer plays only the nearest few of thousands of events, within the voice limits you set.
- **Collision culling.** From 1,000 bullets on, those with nothing to hit nearby leave Godot's physics until something is. With 10,000 bullets it cuts the frame time by 30 to 50% in busy battles and by about two thirds in open space, with the same hits (`collision_culling_enabled` on the factory, on by default).
- **Smooth without extra work.** Physics interpolation is built in: bullets move at the physics rate and are drawn between two ticks every rendered frame, so a 144 Hz screen gets 144 smooth frames, and a bullet that only moves does a single interpolation per frame.
- **Measured, not guessed.** Every optimization was measured before and after on 64 benchmark scenarios (a regression gate rejects a slowdown), and soak tests check that memory stays flat over long play sessions.

## Runs everywhere

The release download contains prebuilt libraries for every platform Godot exports to:

| Platform | Architectures |
|---|---|
| Windows | x86_64, x86_32, ARM64 |
| macOS | Universal (Apple Silicon and Intel) |
| Linux | x86_64, x86_32, ARM64, ARM32 |
| Android | ARM64, ARM32, x86_64, x86_32 |
| iOS | ARM64 |
| Web | WebAssembly, [with or without threads](docs/web.md) |

BlastBullets2D 5.0.0 targets the Godot 4.8 API. The [Tests workflow](.github/workflows/tests.yml) builds debug and release libraries and runs exported games on Linux, Windows, macOS, Web, Android emulators and the iOS Simulator. Xcode also links the iOS device app. The runtime check verifies hits, damage, firing patterns, signals, pool reuse and resource loading. With a renderer it samples the bullet and a neighboring pixel. Headless runs report the drawing check as skipped.

### Renderers

Every feature that draws something was drawn at the same moment in each renderer and compared picture by picture, next to plain Godot nodes (`python3 tools/renderer_check.py`; Godot 4.8 on Linux, an AMD graphics chip and Mesa's software drivers). Everything works in all three:

| | Forward+ | Mobile | Compatibility |
|---|---|---|---|
| Bullets, trails, looks, bursts, explosions, lasers, lightning, statuses | reference | the same, pixel by pixel | the same, up to rounding |
| Y-sorting, 2D lights, transparent window, pixel snap, physics interpolation, any zoom | reference | the same | the same |
| MSAA 2D | yes | yes | no edge smoothing (Godot has none there) |
| Colors of bullets with HDR 2D on | like `modulate` | like `modulate` | like `modulate` |
| See-through and glowing pictures with HDR 2D on | blended in linear light: softer, additive ones darker | like Forward+ | nearly as without HDR 2D; what is brighter than white and see-through comes out brighter |
| 5,000 / 20,000 bullets, ms on the graphics card | 0.25 / 0.6 | 0.25 / 0.6 | 0.2 / 0.4 |
| The same with the Fireball look | 1.2 / 5.7 | 1.1 / 5.7 | 1.5 / 7.8 |
| First shot of a look, without / with warm-up | 37 / 3 ms | 36 / 3 ms | 63 / 3 ms |

The blending with HDR 2D is Godot's own: plain sprites change the same way. So decide on HDR 2D before you tune colors. The times are from a Radeon 780M (a laptop's built-in graphics) and only compare the renderers with each other.

**Which one?** The web uses Compatibility. On phones start with Compatibility too. On a Redmi Note 14 Pro 4G (Mali-G57 MC2), Compatibility was faster in 60 of 63 valid scenes. Median frame rates were about 120 FPS with Compatibility and 60 with Mobile. Try Mobile if you need glow or HDR 2D and measure on your phone. On desktops all three work. Choose Forward+ or Mobile for glow.

The phone comparison used the same library (`b8b868f2`) for both renderers. The latest [Compatibility results](test_project/benchmarks/devices/android-gl.md) use a newer build than the [Mobile results](test_project/benchmarks/devices/android-vk.md).

The same pages and a run with 2,000 bullets, in exported games with the release library (`python3 tools/device_check.py`):

| Device | Renderer | Pictures | 2,000 bullets, plain / Fireball look |
|---|---|---|---|
| Web, headless Chromium on the Radeon, with and without threads | Compatibility | like Compatibility on the desktop (compared without threads) | 60 / 60 frames per second |
| Redmi Note 14 Pro 4G, Android 16, 2400×1080 at 120 Hz | Compatibility | like Compatibility on the desktop | 8.3 / 13.3 ms per frame |
| The same phone | Mobile (Vulkan) | like Mobile on the desktop | 8.5 / 21.6 ms per frame |
| Android 15 emulator, x86_64, screens of 800x480, 1280x720 and 2400x1080 at 240 to 420 dpi | Compatibility | like Compatibility on the desktop | 60 / 60 |
| The same emulator, 1280x720 | Mobile (Vulkan) | like Mobile on the desktop (drawn with the emulator's software driver) | 60 / 60 |
| Windows x86_64 game, run by Wine on Linux with the Radeon | Compatibility | like Compatibility on the desktop | 0.3 / 0.8 ms per frame |
| The same game | Forward+ (Vulkan) | like Forward+ on the desktop, pixel by pixel | 1 / 1 ms per frame |

A finger moves a player that follows the mouse exactly there, at every screen size. The emulator uses the computer's processor and graphics card: a real phone is slower, so measure on yours. Wine shows that the Windows game draws the same, not what the Windows drivers do. We tested one real Android phone. We did not test Windows itself, iPhones or desktop graphics cards from other makers in this comparison.

## Learn from the examples

Open `test_project/` in Godot and press <kbd>F5</kbd>: a launcher lists three small games, one example per feature, a stress test and the test lab. Inside an example or game, <kbd>Esc</kbd> comes back to it, <kbd>R</kbd> restarts and <kbd>F2</kbd> opens the live inspector. Everything is made with the plugin's public nodes and resources only, and every scene is meant to be opened and read.

The showcase uses 120 physics ticks per second for finer aiming and shorter bullet steps, which cost about twice as much main-thread CPU for 10,000 bullets in flight and 1.6 times as much in the default stress scene on the test machine.

### Three small games ([`test_project/examples/games/`](test_project/examples/games))

| | | |
|---|---|---|
| <img src="showcase/screenshots/neon_bastion.jpg" alt="Neon Bastion, a tower defense" width="250"/> | <img src="showcase/screenshots/starfall.jpg" alt="Starfall, a bullet hell" width="250"/> | <img src="showcase/screenshots/void_runner.jpg" alt="Void Runner, a shmup" width="250"/> |
| **Neon Bastion**, a tower defense. Five towers, each one spawner set up in the inspector: aimed bolts, homing missiles that split into shards, a tracking laser that pierces, shells that burst into rings, a shield of orbiting orbs. Ten waves, build / upgrade / sell. | **Starfall**, a bullet hell. Three stages and three bosses: emitter bullets, a homing flock, sweeping lasers. Graze for score; a bomb turns every bullet into gems. | **Void Runner**, a shmup. Formations fly along curves, carriers drop power-ups that upgrade the player's weapon spawners, a mid-boss and a final boss. |

The games are built the way a Godot game usually is: every enemy, boss, creep, tower, level and piece of UI is a scene of its own, set up in the inspector. A boss scene holds its phases as nodes and each attack as a spawner node; a level is a tree of stages, waves and spawn points; health and hurtboxes are small reusable components. One hit handler on the factory serves every bullet, hit-stop goes through `BulletFactory2D.hit_stop`, and pausing the tree pauses the bullet world with it.

### The examples ([`test_project/examples/`](test_project/examples))

Each is a few nodes and one short script. <kbd>WASD</kbd> or the arrow keys move, <kbd>Shift</kbd> focuses (slow, shows the hitbox), hold <kbd>Space</kbd> or the left mouse button to fire, the mouse wheel changes the rate of fire, <kbd>M</kbd> mutes, <kbd>,</kbd> and <kbd>.</kbd> change the volume, <kbd>1</kbd>-<kbd>4</kbd> switch weapons: Rapid, Spread, Homing and Nova are four `BulletSpawner2D` nodes under the player.

| Scene | Shows |
|---|---|
| `00_first_game` | a whole small game without a script: a player, three waves, a boss with two phases, health bars. [QUICKSTART](QUICKSTART.md) builds it step by step |
| `01_ring_turret` | the smallest setup: one spawner configured in the inspector (a ring that spins), one hit handler |
| `02_homing` | bullets that chase the player, retargeted to the mouse while you hold the right button |
| `03_graze_score` | points for near misses with a two-ring graze zone |
| `04_laser` | a charging beam that sweeps the arena: phases, looks and sounds of a `LaserData2D` |
| `05_split` | orbs that burst into a ring, whose bullets split again |
| `06_boss_phases` | a boss that changes its attack at half health: phases are properties changed at the right moment |
| `07_player_gun` | a complete small fight: hold-to-fire weapons, ONE hit handler on the factory with damage from custom data, a boss strafing along a `Path2D`, a bomb that clears only the boss's bullets |
| `08_gem_pickups` | a bomb (B) that turns every bullet that can hit you into fuel cans: they burst out, a magnet pulls them in, each one chimes and counts |
| `09_shmup_boss` | a three-phase boss with a rage (a scene of its own: phases and attacks are nodes), patterns that switch, per-phase bullet colors, health bars, victory and death screens |
| `10_emitter_bullets` | bullets that shoot: carriers firing another spawner's pattern on a timer |
| `11_flocking_swarm` | a homing swarm that behaves like a flock (F switches flocking off and on) |
| `12_bounce_and_sound` | ricochets off walls, with sparks and mixed sound on every bounce |
| `13_pattern_gallery` | the shape patterns, one spawner node each, shown one after another with the spawner's own preview |
| `14_curves_and_wobble` | motion from resources alone: a speed curve, wobble, acceleration and spin, per-bullet colors |
| `15_time_and_bombs` | slow motion (`time_scale`), area clears and their `bullets_cleared` signal, despawn bounds |
| `16_bullet_clash` | bullets against bullets and beams (`BulletClash2D`): your shots and a sweeping laser cancel enemy orbs |
| `17_formation` | slots around a node (`BulletFormation2D`): a ring of blades that shields you, flies out at the cursor and comes back, and a turret halo that launches itself |
| `18_zones` | areas that answer bullets (`BulletZone2D`): a shield that sends shots back at the gun, a parry that turns them into fuel, a slow field that bends their way |
| `19_lightning` | lasers as electric arcs (`LaserLightning2D`): chain lightning that jumps from drone to drone, strikes called down with a click, every ready-made shape, texture and color on a key |
| `20_fireworks` | rockets that become hearts, stars and roses: one bullet with an emitter, one spawner with a Shape Burst; click to aim the next one |
| `21_escorts` | bullets that fly around bullets (`BulletEscort2D`): ice splinters that shoot needles and circle the first drone they find, flames that dive, an atom, a solar system; all of them wear looks, C recolors them |
| `22_y_sorting` | a top-down grove: fireballs, darts, their sparks and an arc pass behind the trees and in front of who stands behind them (Y-Sorting group of the factory); Tab shows it without |
| `23_arsenal` | all 31 ready-made weapons, one in your hand and two on towers: each is one call (`apply_weapon_preset`), C paints it in any color |
| `24_status_lab` | statuses on flying bullets (they freeze and shatter, burn and blow up, split) and stacked on tanks, and all 20 explosions on the number keys |

The test lab (`test_lab/test_lab.tscn`, also on the launcher) is a scene with a sidebar to try every feature live (bullet counts, collision, pools, physics rates); the automated test suites live in `test_project/tests/`. Press <kbd>F2</kbd> in the test lab or in any example to open the **live inspector**: every property of the factory, the spawners, their spawn and laser data and any nested resource, edited while the game runs (a refused value keeps the old one and says so), plus a button for every argument-free method.

## Install

Requires **Godot 4.8 or newer** for BlastBullets2D 5.0.0. Godot 4.5 to 4.7: use version 4.0. Coming from 4.x: [what changed](#upgrading-from-4x-to-50).

1. Download `blastbullets2d.zip` from the [latest release](https://github.com/nikoladevelops/godot-blast-bullets-2d/releases) (also on the [Godot Asset Library](https://godotengine.org/asset-library/asset/2632) and [itch.io](https://realnikich.itch.io/blastbullets2d)).
2. Extract it and copy the `blastbullets2d` folder anywhere into your project (for example `res://addons/blastbullets2d`).
3. Restart the editor. `BulletFactory2D`, `BulletSpawner2D` and `LaserSpawner2D` now appear in the **Add Node** dialog.

There is no plugin to enable: it is a GDExtension and loads by itself.

To try it first, download `blastbullets2d_test_project.zip` from the same release, extract it and open `test_project/project.godot` in Godot: the plugin is already inside, with the examples, games and test lab.


## Your first boss in 5 minutes (no code)

**Five words you will see everywhere:**

- **Factory** (`BulletFactory2D`): the node that owns, moves, draws and recycles every bullet of a level. One per level.
- **Spawner** (`BulletSpawner2D`, `LaserSpawner2D`): a node that fires: where (the pattern), when (the fire rate) and how (homing, spin...).
- **Spawn data** (`BulletVolleyData2D`): a resource that describes one kind of bullet: its art, speed, hitbox and lifetime.
- **Volley** (`BulletVolley2D`): the bullets of one shot. Signals hand you the volley and the bullet's index in it.
- **Pool**: volleys whose bullets are gone wait there to be reused, so firing costs (almost) nothing.

You need three things:

| What | Job | How many |
|---|---|---|
| `BulletFactory2D` (node) | Owns every bullet: pooling, physics, drawing, signals | One per level |
| `BulletSpawner2D` (node) | Decides **where** and **when** bullets spawn (pattern, fire rate, spin...) | One per gun, turret or boss |
| `BulletVolleyData2D` (resource) | Decides **what** a bullet is (art, speed, hitbox, lifetime) | One per bullet type |

1. **Add a `BulletFactory2D`** to your level scene.
2. **Add a `BulletSpawner2D`** (as a child of your boss, or anywhere). It finds the factory by itself.
3. **Give it bullets:** in the inspector, **Setup → Spawn Data → New BulletVolleyData2D**, then open it and set:
   - **Appearance → Texture:** your bullet image (or **Sprite Frames** for an animated bullet). Draw bullets **facing right**.
   - **Movement Speed → Shared Bullet Speed Data → New BulletSpeedData2D**, and set its **Speed** (try `200`). *Speed defaults to 0: without this the bullets stand still.*
   - **Collision → Collision Shape** (a `CircleShape2D` is the cheapest), plus **Collision Layer** and **Collision Mask** (what the bullets are, and what they hit).
4. **Pick a pattern:** **Patterns → Pattern Source → Spiral** (or any other) and set **Helper Bullets Amount**. The editor draws a dot and an arrow for every bullet that will spawn.
5. **Press play.** The spawner fires once per second (**Shooting → Shoot Interval Sec**).

> **Faster start:** select the spawner and run `apply_pattern_preset(BulletPatterns2D.PATTERN_PRESET_SPIRAL_3ARM)` from a script, or browse the presets in code completion. They set the pattern knobs for you; tune from there.

Nothing appears? Look at the warning icon on the spawner node: it says what is missing. At runtime, `print($BulletSpawner2D.get_setup_warnings())` returns the same list, and the spawner's `volley_skipped(reason)` signal tells you why a shot did not fire.

## Set up your game

### How many factories, and where

- **One `BulletFactory2D` per level scene** is the right setup for almost every game. It holds **every** bullet and laser of that level: the enemies' and the player's alike. They differ only by their collision layers and masks, never by factory.
- **Where it sits does not matter:** bullets live in world coordinates, so moving or rotating the factory (or its parent) moves no bullet. Put it at the root of your level, in the same world as your gameplay (not inside a `CanvasLayer`).
- **Spawners find it by themselves:** a spawner with an empty **Bullet Factory Path** fires into the first factory in its `World2D`.
- **Add a second factory only for a second world:** a `SubViewport` with its own `World2D` (split screen, a minimap arena) needs its own factory. Two factories in the **same** world work too, but then set every spawner's **Bullet Factory Path** (an unset one warns once and picks the first). Clashes (bullets against bullets and beams) only happen inside one factory: bullets that should cancel each other belong in the same factory. Slow motion does not need one: `factory.time_scale` slows every bullet, a spawner's `time_scale` slows one attack (its bullets follow it while `time_scale_affects_volleys` is on).
- **Scene changes:** the factory is freed with its level and takes its bullets and pools along; the next level starts clean. Pre-warm the pools of a busy level once it loads (see [Performance](#performance)) so its first shots allocate nothing.

### Which node fires what

| You want | Use | Why |
|---|---|---|
| Enemy and boss attacks, turrets, the player's gun | **`BulletSpawner2D`** | Patterns with a live editor preview, fire rate, bursts, warnings, spin, homing, graze, sound, movement: set up in the inspector, no code |
| Beams, bolts, curvy laser snakes | **`LaserSpawner2D`** | The same patterns and timing as `BulletSpawner2D`, firing one laser per pattern slot |
| Bullets that fire their own patterns (fireworks, mines) | a spawner as an **emitter template** | `emitter_spawner_path` on the firing spawner: every flying bullet fires the template's whole pattern |
| A scripted one-off (a death burst, a cutscene volley) | **`factory.spawn_volley(data)`** / **`factory.spawn_laser(...)`** | Any transforms you compute; full control from code |
| Several attacks for one boss | one spawner per attack, **or** one spawner with `spawn_pattern_list(...)` | Separate spawners can fire together and be switched on and off; a pattern list runs a sequence of overrides on one spawner and reports `pattern_list_finished` |

Share one `BulletVolleyData2D` (`.tres`) between every spawner that fires the same bullet: it is the bullet's definition. When code changes data at runtime, `duplicate()` it first, or every spawner using it changes.

### The player's gun

A `BulletSpawner2D` under the player, firing while a button is held. Its **Shoot Interval Sec** sets the fire rate: holding fires at once and then at that rate, and tapping faster never beats it.

```gdscript
extends Area2D

@onready var gun: BulletSpawner2D = $Gun

func _physics_process(_delta: float) -> void:
	gun.shooting_enabled = Input.is_action_pressed("ui_accept")
```

Give the gun's bullets a collision mask that hits enemies only, and the enemies' bullets a mask that hits the player only. A bomb then clears exactly the dangerous ones: `factory.clear_bullets_in_circle(player.global_position, 4000.0, PLAYER_LAYER)` (bullets that can hit the player's layer). `examples/07_player_gun.tscn` shows the whole loop: hold-to-fire, one hit handler on the factory, damage from custom data, a boss strafing along a `Path2D`, and a bomb.

## Handle hits

Bullets report what they hit through signals, **while the bullet is still alive**: inside the handler you can read its position, velocity and custom data, and even save it.

### Where to connect: factory or spawner

Every hit is reported **exactly once**, on one of two nodes:

| Connect on | Receives | Use it for |
|---|---|---|
| **The factory** (recommended default) | the hits of every bullet in the game: volleys from `factory.spawn_volley`, split children, pickups, bullets of a dead enemy (`orphaned_volleys` = Hand To Factory, the default), **and** every spawner that has no handler of its own for that signal | damage, score, hit sparks: rules that are the same for all bullets. One handler, connected once, never misses a bullet |
| **A spawner** | the hits of the bullets **that spawner** fired | one attack that behaves differently (this boss's ice shots freeze, this turret's bullets heal allies) |

A spawner with a handler **takes its hits away from the factory**: they are never reported twice. The choice is per signal: a spawner handling only `area_entered` still lets its `body_entered` go to the factory. So: put your general rules on the factory, and connect a spawner only where an attack needs its own behavior. Lasers follow the same rule (`laser_hit`, ...); graze is the one exception and always reaches the factory too.

### Damage per bullet type: custom data

Give bullets your own `Resource` (damage, element, owner team, ...) and read it in the handler:

```gdscript
extends Resource
# bullet_damage.gd: your own data type. Save instances as .tres files.
@export var amount := 10
@export var element := &"fire"
```

- **Shared Bullets Custom Data** (spawn data, Collision group): one value for every bullet of the volley. Read it with `volley.shared_bullets_custom_data`.
- **All Bullets Custom Data**: one value per bullet (entry `i` belongs to bullet `i`). Read it with `volley.bullet_get_custom_data(bullet_index)`, change it at runtime with `bullet_set_custom_data`.
- The two never fall back to each other: `bullet_get_custom_data` returns `null` for a bullet without its own entry. The helper below reads the bullet's own data first, then the shared one.

```gdscript
extends Node2D

@onready var bullets: BulletFactory2D = $BulletFactory2D

func _ready() -> void:
	bullets.area_entered.connect(_on_bullet_hit)   # Area2D hurtboxes (recommended)
	bullets.body_entered.connect(_on_bullet_hit)   # physics bodies: needs Collision > Monitorable on

func _on_bullet_hit(target: Object, volley: BulletVolley2D, bullet_index: int) -> void:
	var damage := bullet_data(volley, bullet_index)
	if damage != null and target.has_method("take_damage"):
		target.take_damage(damage.amount, damage.element)
	print("hit at ", volley.get_bullet_transform(bullet_index).origin)

## The bullet's own custom data, else the volley's shared custom data.
func bullet_data(volley: BulletVolley2D, bullet_index: int) -> Resource:
	var own: Resource = volley.bullet_get_custom_data(bullet_index)
	return own if own != null else volley.shared_bullets_custom_data
```

A spawner handler for one special attack takes the same arguments: `$Boss/IceGun.area_entered.connect(_on_ice_hit)`.

### Piercing and surviving a hit

- A bullet dies after **Collision → Bullet Max Collision Count** hits (default 1). `0` pierces forever. `volley.get_bullet_collision_count(bullet_index)` tells how many it has taken.
- Whether it dies is decided **after** your handler: `volley.set_bullet_collision_count(bullet_index, 0)` in the handler lets it survive this hit (a shield that reflects, a bullet that passes through allies).
- Want the bullet gone right away? `volley.disable_bullet(bullet_index)`.

## Recipes

Every snippet assumes `spawner` is a `BulletSpawner2D`, `factory` your `BulletFactory2D` and `player` a `Node2D` of yours. Each property is also in the inspector under the group named in the heading.

<details open>
<summary><b>Aim, spin, bursts and warnings</b> (Patterns, Spin, Shooting)</summary>

```gdscript
spawner.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_AIMED
spawner.helper_aimed_target = spawner.get_path_to(player)   # aims a cone at where the player is now (helper_aimed_prediction leads a target that has get_velocity())
spawner.helper_aimed_target_group = "player"                 # or by group, no wiring: the nearest member at every shot (set it in the enemy scene's inspector)
spawner.spin_enabled = true                                # turn the whole pattern while firing
spawner.spin_speed_deg_per_sec = 90.0
spawner.burst_enabled = true                               # 3 quick shots, then a pause
spawner.burst_count = 3
spawner.burst_interval_sec = 0.1
spawner.telegraph_enabled = true                           # volley_telegraphed fires 0.5 s before each shot
spawner.telegraph_sec = 0.5
spawner.max_live_bullets = 400                             # skip shots while 400 of its bullets fly
```
</details>

<details>
<summary><b>Homing bullets</b> (Homing, Orbiting)</summary>

```gdscript
player.add_to_group(&"player")
spawner.homing_enabled = true
spawner.homing_target_source = BulletSpawner2D.HOMING_SOURCE_NODE_GROUP
spawner.homing_node_group = &"player"
spawner.homing_smoothing = 4.0         # 0 snaps, higher turns more gently
spawner.homing_duration_sec = 2.0      # stop steering after 2 s (0 = forever)
spawner.home_live_volleys_to(player)   # re-aim bullets already flying

spawner.orbiting_enabled = true        # circle the target instead of hitting it...
spawner.orbiting_radius = 120.0        # ...on a 120 px ring (orbiting_direction: left, right, random or escort)
```
Retargeting (`homing_retarget_mode`, On Interval by default) re-resolves the targets every `homing_retarget_interval_sec`, so flying bullets follow new members of the group. Each pass hands the bullets their targets again, which counts as a new target: a bullet sitting on its target reports `volley_bullet_homing_target_reached` again after every pass. Turn on `homing_retarget_keeps_same_targets` to report each reach once (a pass that picks other targets still re-aims).

Orbiting uses the same targets as homing. `print("\n".join(spawner.debug_explain_features()))` explains in plain sentences what homing, orbiting and flocking will do with the current settings.
</details>

<details>
<summary><b>A moving spawner: a boss that strafes</b> (Movement)</summary>

The spawner travels along any `Path2D` while it fires, and its bullets inherit its motion.

```gdscript
spawner.movement_enabled = true
spawner.set_movement_path_node($StrafePath)            # any Path2D with a curve
spawner.movement_timing = BulletSpawner2D.MOVEMENT_TIMING_SPEED
spawner.movement_speed = 180.0                          # px/s along the path (or MOVEMENT_TIMING_DURATION + movement_duration_sec)
spawner.movement_loop_mode = BulletSpawner2D.MOVEMENT_LOOP_PING_PONG   # or ONCE, LOOP
spawner.movement_endpoint_pause_sec = 0.5               # rest at each end
spawner.movement_velocity_inherit_factor = 1.0          # bullets keep the boss's momentum (0 = none)
spawner.movement_play()                                 # also movement_pause/stop/reverse/seek; movement_autostart plays on _ready
spawner.teleport(Vector2(640, 120))                     # jump without a velocity kick
```
Easing (`movement_transition`, `movement_ease`, `movement_progress_curve`) and `movement_rotate_with_path` are in the same group.
</details>

<details>
<summary><b>Bullet motion: speed, curves, rotation, wobble, gravity</b> (spawn data)</summary>

Motion lives on the spawn data (`BulletVolleyData2D`, the spawner's `spawn_data`). Each part takes one `shared_bullet_*` value for every bullet, or an `all_bullet_*` array with one entry per bullet.

```gdscript
var data: BulletVolleyData2D = spawner.spawn_data.duplicate()

var speed := BulletSpeedData2D.new()     # start slow, then accelerate
speed.speed = 120.0
speed.acceleration = 400.0               # px/s gained per second
speed.max_speed = 600.0
data.shared_bullet_speed_data = speed

var curves := BulletCurvesData2D.new()   # or shape speed over the bullet's life with a Curve
curves.movement_speed_curve = preload("res://curves/burst_then_glide.tres")   # x: 0..1 of max_life_time
data.shared_bullet_curves_data = curves  # direction and gravity curves live here too

var spin := BulletRotationData2D.new()   # the sprite turns...
spin.rotation_speed = PI                 # rad/s
data.shared_bullet_rotation_data = spin
data.rotate_only_textures = false               # the whole bullet turns, not just its sprite...
data.adjust_direction_based_on_rotation = true   # ...and the flight follows it: curving bullets

var wobble := BulletWobbleData2D.new()   # weave side to side while flying straight on
wobble.enabled = true                    # off by default
wobble.amplitude = 20.0                  # how strongly it weaves (degrees in WOBBLE_ANGULAR mode)
wobble.frequency_hz = 3.0
data.shared_bullet_wobble_data = wobble

data.gravity = Vector2(0, 400)           # arcs (side view); gravity_delay_sec waits before it pulls
spawner.spawn_data = data
```
Bullets already flying are steered from code with `BulletVolley2D` (`all_bullets_set_speed`, `bullet_set_velocity`, `set_bullet_rotation_data`, ...).
</details>

<details>
<summary><b>Graze (near misses)</b> (Graze)</summary>

Create a `GrazeZone2D` resource (one to four ring radii around the player), then:

```gdscript
spawner.graze_enabled = true
spawner.graze_zones = [preload("res://graze_zone.tres")]
spawner.graze_node_group = &"player"          # who can be grazed
factory.bullet_grazed.connect(func(target, volley, bullet_index, zone, ring_index):
	score += 10 * (ring_index + 1))
```
Graze always reaches the factory too, so one handler counts every graze in the game, even of enemies that already died. The editor draws the rings around your player.
</details>

<details>
<summary><b>Lasers</b> (LaserSpawner2D)</summary>

Add a `LaserSpawner2D`: it has every pattern, timing, spin and movement setting of `BulletSpawner2D` and fires one laser per pattern slot. Pick a **Laser Data** preset in the inspector, or in code:

```gdscript
var lasers: LaserSpawner2D = $Boss/LaserSpawner2D
var laser := LaserData2D.create_preset(LaserData2D.PRESET_CHARGED_SWEEP)
laser.collision_mask = 2                # what it hurts
laser.wall_mask = 1                     # what stops it
laser.hit_interval_sec = 0.1            # laser_hit repeats while a target stays in the beam
lasers.laser_data = laser
lasers.laser_hit.connect(func(target, laser_volley, beam_index, hit_position):
	if target.has_method("take_damage"):
		target.take_damage(2))
```
Presets: instant beam, charged sweep, wall beam, reflecting beam, bolt, homing curvy laser, lock-on, chain lightning.
</details>

<details>
<summary><b>Ready-made weapons</b> (flamethrowers, freeze rays, missiles, tesla coils)</summary>

Pick one in **Weapon Preset** at the top of a `BulletSpawner2D` or `LaserSpawner2D`, or in code:

```gdscript
var gun: BulletSpawner2D = $Player/BulletSpawner2D
gun.apply_weapon_preset(BulletSpawner2D.WEAPON_FLAMETHROWER)
gun.apply_weapon_preset(BulletSpawner2D.WEAPON_FLAMETHROWER, Color.CYAN)   # cold fire
gun.shooting_enabled = true                                                # while the trigger is held
```
A weapon sets looks, sparks, pattern, speed and rate of fire. It keeps what is yours: the collision masks, the targets and the custom data. Everything it sets is an ordinary property, so change any of it afterwards. As a child of a `BulletTurret2D` the same spawner is a tower.
</details>

<details>
<summary><b>Lightning</b> (tesla towers, chain lightning, storms)</summary>

Any laser can be drawn as lightning: give its data a `LaserLightning2D` and pick a color, a shape and a texture preset in the inspector, or in code:

```gdscript
var tesla := LaserData2D.create_preset(LaserData2D.PRESET_CHAIN_LIGHTNING)
tesla.collision_mask = 2                # what it hurts
tesla.chain_jumps = 4                   # from target to target, the nearest one each time
tesla.chain_range = 200.0
tesla.lightning = LaserLightning2D.create(LaserLightning2D.COLOR_RED, LaserLightning2D.SHAPE_STORM)

factory.strike_lightning(player, boss, tesla)                          # from one node to another
factory.strike_lightning(Vector2(400, 0), player.global_position)      # no data: a flash that hurts nobody
factory.strike_lightning(player, boss, null, Color.RED, 2.0)           # in any color and width
factory.laser_hit.connect(func(target, laser_volley, beam_index, hit_position):
	var jump: int = laser_volley.get_hit_order(beam_index, target)   # 0 = the first target
	target.take_damage(20.0 * pow(0.7, jump)))
```
The same data works in a `LaserSpawner2D`: every beam of the pattern chains on its own.
</details>

<details>
<summary><b>Coins and slow motion</b> (World controls, pickups)</summary>

```gdscript
var coin := BulletPickupData2D.new()
coin.sprite_frames = preload("res://coin_frames.tres")
coin.value = 1
factory.pickup_collected.connect(func(target, at, volley, bullet_index, value):
	score += value)
factory.convert_all_bullets_to_pickups(coin, player)   # a bomb: every bullet becomes a coin flying to the player
var places: Array[Transform2D] = [Transform2D(0.0, Vector2(200, 50))]
factory.spawn_pickups(coin, places, player)            # a chest: coins at your own transforms, no bullets needed

coin.magnet_radius = 120.0                             # coins that lie there until the player is near
coin.merge_group = &"coins"
factory.merge_lying_pickups(&"coins", 300, coin, player)   # over 300: the farthest become one coin worth all of them

factory.time_scale = 0.3                               # slow motion for every bullet, spawner and effect
spawner.time_scale = 0.5                               # this spawner even slower (0.3 x 0.5)
factory.clear_active_bullets()                         # wipe the screen (player death, phase change)
```
</details>

<details>
<summary><b>Bombs, clears and dodging</b> (World controls)</summary>

```gdscript
# can_hit_mask picks bullets (and lasers) by what they can hit: pass the player's
# collision layer to take only what can hurt the player and spare the player's shots.
const PLAYER_LAYER := 1
factory.clear_bullets_in_circle(player.global_position, 160.0, PLAYER_LAYER)   # a hurt-flash clear
factory.convert_all_bullets_to_pickups(coin, player, PLAYER_LAYER)             # a bomb: bullets become coins
factory.end_lasers_in_rect(get_viewport_rect(), true, PLAYER_LAYER)            # and enemy beams fade out
# Cheap enough every frame: where the dangerous bullets are, and the closest one.
for p in factory.get_bullet_positions_in_circle(player.global_position, 120.0, PLAYER_LAYER):
	pass   # push your dodge AI away from p
var nearest := factory.get_nearest_bullet(player.global_position, 300.0, PLAYER_LAYER)
if not nearest.is_empty():
	print("closest danger at ", nearest["position"])
```
</details>

<details>
<summary><b>Shields, wingmen and boomerangs</b> (Formation)</summary>

A `BulletFormation2D` holds bullets in slots: put it under the player or a boss, and point a spawner's **Formation Path** at it. The spawner then fills the free slots and pauses while they are all taken.

```gdscript
# Six blades around the player. They hurt what they touch, and a key throws them.
var ring := BulletFormation2D.new()
ring.slot_count = 6
ring.radius = 90.0
ring.orbit_speed_degrees = 120.0     # they circle the player
ring.return_after_distance = 400.0   # they come back by themselves
player.add_child(ring)
player_gun.formation_path = player_gun.get_path_to(ring)   # player_gun: a BulletSpawner2D that fires blades

ring.launch(0, get_global_mouse_position())   # everybody, at the mouse
ring.launch(1)                                # or one, along launch_aim
ring.recall()                                 # back to the slots
```

Layouts: Ring (several rings, arcs), Line, Wings, Grid, Trail (a tail on the path you flew) and your own points. Seated bullets hit, graze and animate like any other; launched ones home, bounce and split again. The signals `bullet_seated`, `bullet_launched`, `formation_filled` and `formation_emptied` tell you what happened, and the editor draws the slots.
</details>

<details>
<summary><b>Bullets around bullets</b> (Escorts)</summary>

An ice shard flies, five splinters circle it, each of them shoots needles, and when an enemy comes near they go and circle that one. In the inspector that is three spawners and no code:

1. The spawner that fires the shard: switch on **Escorts Enabled**, make a new `BulletEscort2D` in **Escorts**, and name the second spawner in **Escorts Spawner Path**.
2. The second spawner (**Shooting Enabled** off): a Ring pattern of five. It is fired around every shard. To let the splinters shoot, give it **Emitter Bullets** with a third spawner.
3. In the `BulletEscort2D`: how they circle (speed, flat and tilted rings, breathing, waves), and whom they hunt (**Hunt Group**, **Hunt Range**, Circle or Dive).

```gdscript
# The same from code: any volley can escort any other one.
var ride := BulletEscort2D.new()
ride.spin_speed_degrees = 200.0
ride.hunt_group = &"enemies"
ride.hunt_range = 250.0
splinters.escort_bullets(shards, ride)   # two volleys

splinters.bullet_break_off(0, boss)      # send one off now
splinters.bullet_return_to_leader(0)     # and call it back
```

When the leader is gone its escorts fly on, scatter, stop or end with it (**When Leader Ends**). The signals `escort_broke_away`, `escort_returned` and `escort_leader_lost` tell you what happened.
</details>

<details>
<summary><b>Fire, ice, lightning, smoke</b> (Looks)</summary>

Put a `BulletLook2D` into the **Look** of a bullet's data and pick a **Preset**. The whole bullet with its tail and particles is drawn by one shader, so thousands of fireballs cost about as much as thousands of plain bullets. Everything else (hits, homing, splits, bounces) stays as it is.

```gdscript
var look := BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
look.recolor = true
look.color = Color.DEEP_SKY_BLUE        # a blue fireball; the hot core stays white
data.look = look   # data: a BulletVolleyData2D
```

A look is a list of layers (body, tail, particles, circling shapes) and bursts (at a hit, a shot, a bounce or while flying): change them, mix them from different presets, give them a gradient, your own texture or a piece of your own shader.
</details>

<details>
<summary><b>Behind the tree, in front of the enemy</b> (Y-Sorting)</summary>

In a top-down game the node that holds your characters has **Y Sort Enabled** on, so who stands lower on the screen is drawn in front. Bullets can join them:

1. On the `BulletFactory2D`, group **Y-Sorting**: switch on **Y Sort Bullets**.
2. Point **Y Sort Root** at that node. (If the factory is somewhere below it, leave it empty.)

That is all. Bullets, trails, attachments, effects, looks, lasers and pickups of every spawner now pass behind and in front of characters and trees. Nothing moves in the scene tree, and hits stay what they are.

```gdscript
factory.y_sort_root = factory.get_path_to($World)   # the node with Y Sort Enabled on
factory.y_sort_bullets = true
data.y_sort_offset = 30.0   # data: an arrow's BulletVolleyData2D. It flies 30 px above the ground: sort it by the ground
data.effect_layers[0].y_sort_offset = 30.0   # its hit spark in front of the enemy it hit
```

A long laser is cut where it passes something, so one beam runs behind the first enemy and in front of the second. **Y Sort Step** is how finely it sorts.
</details>

<details>
<summary><b>Enemies that burn, freeze and blow up</b> (Hurtboxes, statuses, explosions)</summary>

Put a `BulletHurtbox2D` under the enemy's sprite, give it the enemy's collision layer and a **Max Health**. Bullets, lasers and explosions now hurt it by themselves: it flashes, loses health and is freed when it dies. No script needed.

What a hit does stands in the bullet's (or laser's) data, group **Combat**: **Damage**, **Hit Statuses**, an **Explosion** and when it goes off. A new `BulletStatus2D` or `BulletExplosion2D` has a **Preset** menu; everything a preset sets can be changed afterwards.

```gdscript
# An ice shell: damage 3, freezes what it hits, and bursts in a frost nova.
var shell: BulletVolleyData2D = $BulletSpawner2D.spawn_data
shell.damage = 3.0
shell.hit_statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN)]
shell.explosion = BulletExplosion2D.create_preset(BulletExplosion2D.PRESET_FROST_NOVA)

# From anywhere: a blast at the mouse, a door on fire.
$BulletFactory2D.explode(shell.explosion, get_global_mouse_position())
$BulletFactory2D.give_status($Door, BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING))
```

- **Your movement:** a frozen enemy stops shooting by itself. Multiply its speed by `get_speed_scale()` and it stops walking too.
- **Signals:** `damaged`, `health_changed`, `died`, `status_started`, `status_ended` on the hurtbox; `exploded` and `explosion_hit` on the factory.
- **Used again:** `on_death` = Hide the Body, then `revive()`.
</details>

<details>
<summary><b>Shields, parries and black holes</b> (Zones)</summary>

A `BulletZone2D` is an area that does something to every bullet it touches. Place it, choose a **Response** (Clear, Reflect, Pickups, Let Through), done: no physics layers and no hit handlers. The whole way of a bullet and of the zone is tested, so neither a very fast bullet nor a wall that rushes past misses.

```gdscript
# A shield that sends enemy bullets back at whoever fired them and breaks after 20.
var shield := BulletZone2D.new()
shield.radius = 70.0
shield.response = BulletZone2D.RESPONSE_REFLECT
shield.reflect_mode = BulletZone2D.REFLECT_AT_SHOOTER
shield.can_hit_mask = 1   # only bullets that can hit layer 1, the player's
shield.capacity = 20
player.add_child(shield)
shield.used_up.connect(func(): print("broken"))   # shield.refill() repairs it

# A black hole: it bends and drags what flies past, and costs it speed.
var hole := BulletZone2D.new()
hole.radius = 160.0
hole.response = BulletZone2D.RESPONSE_LET_THROUGH
hole.pull = 600.0
hole.speed_scale = 0.6
add_child(hole)
```

- **Only one side:** `arc_degrees` cuts the circle or ring down to an arc around the way the node points: a knight's curved shield (`inner_radius` 60, `radius` 75, `arc_degrees` 120), a freezing breath, a fan that blows bullets away. Turn the node and the shield turns.
- **As your own:** give it `reflected_data` and reflected bullets are replaced by bullets of that data: another look, another collision mask, another damage.
- **Once:** `enabled = false` and `pulse()` make a parry or a bomb. A growing `radius` makes a shockwave that catches exactly what it passes.
- **Signals:** `bullets_entered`, `bullets_exited`, `bullets_reflected`, `used_up`.
</details>

<details>
<summary><b>Towers and turrets that aim</b> (Turret)</summary>

Put a `BulletTurret2D` on the tower, and the barrel's sprite and any number of spawners under it. It finds a target, turns to it, and its guns hold their fire until it points there; then they shoot at once.

```gdscript
var turret := BulletTurret2D.new()
turret.target_group = &"creeps"
turret.max_range = 220.0
turret.turn_speed_degrees = 270.0
turret.lead_target = true                              # aim where the shot will meet it
turret.pick = BulletTurret2D.PICK_HIGHEST_VALUE        # the creep that walked farthest first
turret.pick_property = "way_walked"                    # any number the creep's script has
add_child(turret)
spawner.reparent(turret)                               # a bullet or laser spawner, or several
turret.focus(boss)                                     # this one before all others
```

- **Limits:** `max_range`, `min_range`, an arc it cannot turn out of, and `wall_mask` for a clear line of sight. The editor draws them.
- **Missiles and locked beams** go for the same target: Homing Target Source or Laser Target Source = Turret.
- **Signals:** `target_changed`, `locked_on`.
</details>

<details>
<summary><b>Bullets against bullets and beams</b> (Clash)</summary>

Two separate systems decide what a bullet touches:

| | Collision layer / mask (Collision group of the spawn data) | Clash layer / mask ([`BulletClash2D`](#reference), Clash group of a spawner) |
|---|---|---|
| Touches | your nodes: `Area2D` hurtboxes, bodies, walls, TileMaps | other bullets and laser beams |
| Detected by | Godot physics (one area per volley) | the factory's own math pass (no physics layers, no areas) |
| Reports | `area_entered`, `body_entered`, bounces | `bullet_clashed` |
| Costs | always on | nothing until a spawner turns its Clash group on |

A `BulletClash2D` describes ONE side, like a physics body: `clash_layer` is what the bullet is, `clash_mask` what it reacts to, `response` what happens to it (Bounce, Destroy or Report).

```gdscript
# The player's shots cancel enemy bullets and fly on.
var shots := BulletClash2D.new()
shots.clash_layer = 1          # "I am a player shot"
shots.clash_mask = 0           # react to nothing: keep flying
player_gun.clash = shots      # player_gun: the BulletSpawner2D of the player's weapon
player_gun.clash_enabled = true

var enemy := BulletClash2D.new()
enemy.clash_layer = 2
enemy.clash_mask = 1 | 4       # react to player shots (1) and the laser below (4)
enemy.response = BulletClash2D.CLASH_DESTROY
enemy.durability = 1           # big bullets: take 3 shots
spawner.clash = enemy         # spawner: the boss's BulletSpawner2D
spawner.clash_enabled = true

# A laser beam that cuts bullets (beams never react themselves).
var cutter := BulletClash2D.new()
cutter.clash_layer = 4
lasers.clash = cutter         # lasers: a LaserSpawner2D
lasers.clash_enabled = true

# Bullets that bounce off each other: the defaults (Bounce, layer 1, mask 1).
var bouncy := BulletClash2D.new()
bouncy.with_same_volley = true          # the bullets of one shot too
sparks.clash = bouncy
sparks.clash_enabled = true

# Score per cancelled bullet.
spawner.bullet_clashed.connect(func(_volley, _bullet_index, _other, _other_index, _at):
	score += 10)
```

**Clash-aware bombs and shields:** `clash_bullets_in_circle` / `clash_bullets_in_rect` act as a clash body for one moment. Only the bullets whose `clash_mask` holds the bomb's layer react, each by its own response, so a bomb can cancel enemy bullets, bounce others away and leave your own shots alone.

```gdscript
var bomb := BulletClash2D.new()
bomb.clash_layer = 8                        # enemy rules: clash_mask includes 8
factory.clash_bullets_in_circle(player.global_position, 300.0, bomb)

# A shield: the same call every physics frame (from _physics_process) around the
# player. Bounce bullets slide off it; Destroy bullets lose one durability per frame.
factory.clash_bullets_in_circle(player.global_position, 60.0, bomb)
```
</details>

<details>
<summary><b>Game feel and boss attacks</b> (hit-stop, apply_settings)</summary>

```gdscript
# A hit-stop: the bullet world (and the spawners) slows for real seconds, then the
# time scale it had comes back. Overlapping calls keep the longest and strongest.
factory.hit_stop(0.08)          # a short freeze on a kill
factory.hit_stop(0.4, 0.3)      # a moment of slow motion on a boss phase change

# A boss attack in one call: unknown names are refused with a suggestion, wrong
# types with the expected type. restore_first undoes the previous attack first.
spawner.apply_settings({
	"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL,
	"helper_bullets_amount": 4,
	"helper_multispiral_arms": 2,
	"shoot_interval_sec": 0.09,
	"spin_enabled": true,
	"spin_speed_deg_per_sec": 140.0,
}, true)
spawner.restore_settings()       # back to the scene's own setup
```
</details>

<details>
<summary><b>Bullets that fire bullets, split or flock</b> (Emitter Bullets, Splitting, Flocking)</summary>

```gdscript
# Every bullet of `spawner` fires the whole pattern of `sparks` while it flies.
sparks.shooting_enabled = false                        # sparks only fires from the bullets
spawner.emitter = BulletEmitterData2D.new()            # interval, delay, shot limit, spin per shot
spawner.emitter_spawner_path = spawner.get_path_to(sparks)   # a LaserSpawner2D works too
spawner.emitter_enabled = true

spawner.split_enabled = true                           # bullets burst into children when they die
spawner.split_data = BulletSplitData2D.create_preset(BulletSplitData2D.PRESET_BURST_RING)

spawner.flock_enabled = true                           # boids: bullets swarm and keep their distance
```
</details>

<details>
<summary><b>Boss phases</b> (pattern lists)</summary>

```gdscript
spawner.pattern_list_finished.connect(_next_phase)
spawner.spawn_pattern_list([
	{"preset": BulletPatterns2D.PATTERN_PRESET_RADIAL_DENSE},
	{"preset": BulletPatterns2D.PATTERN_PRESET_SPIRAL_3ARM, "helper_bullets_amount": 30},
	{"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_FAN, "helper_bullets_amount": 12},
], false, 0.5)                                         # one entry every 0.5 s
spawner.shoot_once_with({"helper_bullets_amount": 64})  # one special shot; settings restored after
```
</details>

<details>
<summary><b>Bounce off walls and read the normal</b> (Bounce and Ricochet)</summary>

```gdscript
var data: BulletVolleyData2D = spawner.spawn_data    # the spawner's spawn data (duplicate it first if shared)
data.set_bounce_mask_from_array([1])                 # walls on layer 1; must also be in the collision mask
data.set_collision_mask_from_array([1, 2])
data.bounce_mode = BulletVolleyData2D.BOUNCE_PRECISE_SHAPE   # flat walls reflect flat
data.bounce_max_count = 3                            # 0 = unlimited

spawner.bounce_body_entered.connect(func(wall, volley: BulletVolley2D, i: int) -> void:
	var normal := volley.bullet_get_last_bounce_normal(i)   # points away from the wall
	spawn_spark(volley.get_bullet_transform(i).origin, normal))
```
</details>

<details>
<summary><b>Sound effects</b> (Sound)</summary>

A `BulletSoundData2D` says WHEN it plays (`trigger`) and HOW. Give a spawner a list of them (`sound_effects`), arm a volley you spawned yourself (`volley.sound_set_effects(...)`), or play one anywhere (`factory.play_sound(...)`). Every play goes through the factory's mixer: limits, stealing and ducking are shared by everyone using the same resource, and when too many events fire at once the nearest win.

```gdscript
# Hits: five variations, never the same one twice in a row, a little pitch and volume variety.
var hit := BulletSoundData2D.new()
hit.trigger = BulletSoundData2D.SOUND_ON_ANY_HIT # every hit, the killing one too (On Hit: only hits a bullet survives); also On Shot, Bounce, Graze, Flight, Split...
hit.streams = [preload("res://sfx/hit_1.wav"), preload("res://sfx/hit_2.wav"), preload("res://sfx/hit_3.wav")]
hit.stream_mode = BulletSoundData2D.STREAM_RANDOM   # or WEIGHTED (stream_weights), SEQUENCE, SHUFFLE
hit.random_pitch_min = 0.9                          # each play: pitch x a roll in 0.9..1.1
hit.random_pitch_max = 1.1
hit.random_volume_min_db = -3.0                     # each play: volume + a roll in -3..0 dB
hit.max_voices = 6                                  # at most 6 at once across the whole game...
hit.min_interval_sec = 0.04                         # ...and one new play per 40 ms (a 300-bullet hit storm stays one sound)
hit.when_limit_reached = BulletSoundData2D.SOUND_LIMIT_REPLACE_OLDEST   # or SOUND_LIMIT_SKIP_NEW
hit.bus = &"SFX"

# A hum that rides each bullet and fades out when the bullet ends.
var hum := BulletSoundData2D.new()
hum.trigger = BulletSoundData2D.SOUND_ON_FLIGHT
hum.streams = [preload("res://sfx/hum_loop.ogg")]
hum.follow_bullet = true
hum.fade_out_sec = 0.2
hum.max_distance = 600.0          # silent (no voice taken) past 600 px from the listener

# The boss's big shot ducks everything quieter while it plays.
var boom := BulletSoundData2D.new()
boom.trigger = BulletSoundData2D.SOUND_ON_SHOT
boom.streams = [preload("res://sfx/boom.wav")]
boom.priority = 10
boom.duck_amount_db = 8.0   # dip lower-priority voices by 8 dB

spawner.sound_enabled = true                      # off by default, like every spawner feature group
spawner.sound_effects = [hit, hum, boom]
volley.sound_set_effects([hit, hum])              # a volley from factory.spawn_volley (Shot/Telegraph are spawner-only)
factory.play_sound(hit, global_position)          # a one-off play, anywhere

hit.streams = [preload("res://sfx/ice_hit.wav")]  # switch sounds any time: edits reach bullets already flying
hum.enabled = false                               # mute one entry
```
**Audio buses:** each entry plays on its own `bus` (create it in Godot's Audio panel; an unknown name plays on Master with one warning), so a settings menu's SFX slider is just `AudioServer.set_bus_volume_db(AudioServer.get_bus_index("SFX"), db)`. `occlusion_bus` reroutes plays blocked by walls (`occlusion_mask`) to a muffled bus, and `area_mask` honors the bus override of `Area2D` reverb zones (a cave that echoes).

More: `trigger_chance`, graze filters (`ring_index`, `zone_index`), `positional` off for UI-style stings, `audibility_mode` (distance, camera view or both), `pitch_follows_time_scale` for slow motion, `amount_gain_db` to make big volleys louder. Lasers use `LaserSoundData2D` the same way (`LASER_SOUND_ON_CHARGE`, `_FIRE`, `_ACTIVE`, `_HIT`, ...) on a `LaserSpawner2D` or `laser.sound_set_effects(...)`. Every property has in-editor help.
</details>

<details>
<summary><b>Resize bullets and hitboxes at runtime</b></summary>

```gdscript
volley.set_bullet_scale(0, Vector2(2, 2))            # one bullet: sprite AND hitbox grow
volley.all_bullets_set_scale(Vector2(0.5, 0.5), 0, -1)   # every bullet (0, -1 = the whole volley)
var big := CircleShape2D.new()
big.radius = 24.0
volley.set_collision_shape_runtime(big)              # a new hitbox for the whole volley, sprites untouched
```
</details>

<details>
<summary><b>Multiplayer: show the bullets in flight to a late joiner</b></summary>

Visual sync only, restoring position, velocity and time left (read [Multiplayer status](#multiplayer-status) first). Bullets are simulated locally on every peer. A peer that joins mid-game gets one snapshot of what is flying (plain arrays, RPC friendly) and rebuilds it from its own copies of the spawn data. Tag each volley with a kind when it is fired (`volley.set_meta("kind", "spark")`, for a spawner in its `volley_fired` handler).

```gdscript
# Server: every live bullet as plain data.
func capture_bullets(factory: BulletFactory2D) -> Array:
	var out := []
	for volley: BulletVolley2D in factory.get_active_volleys():
		var transforms := []
		var velocities := PackedVector2Array()
		var life_left := PackedFloat64Array()
		for i in volley.get_active_bullet_indexes():
			transforms.append(volley.get_bullet_transform(i))
			velocities.append(volley.get_bullet_velocity(i))
			life_left.append(volley.get_bullet_life_time_left(i))
		out.append({"kind": volley.get_meta("kind", ""), "transforms": transforms, "velocities": velocities, "life_left": life_left})
	return out

# Joining peer: rebuild them (data_by_kind maps a kind to its BulletVolleyData2D).
func restore_bullets(factory: BulletFactory2D, snapshot: Array, data_by_kind: Dictionary) -> void:
	for entry: Dictionary in snapshot:
		if entry.transforms.is_empty():
			continue
		var data: BulletVolleyData2D = data_by_kind[entry.kind].duplicate()
		data.transforms = entry.transforms
		var volley := factory.spawn_volley(data)
		volley.set_meta("kind", entry.kind)
		for i in entry.transforms.size():
			volley.bullet_set_velocity(i, entry.velocities[i])
			if entry.life_left[i] > 0.0:   # 0 = an infinite volley
				volley.set_bullet_life_time_left(i, entry.life_left[i])
```
</details>

## Spawning from code

For one-off effects you can skip the spawner. Build the transforms (where and which way each bullet starts) and spawn:

```gdscript
var data: BulletVolleyData2D = preload("res://bullets/spark.tres")
data = data.duplicate()     # never edit a shared resource: every user of it would change
data.transforms = BulletPatterns2D.helper_generate_transforms_ring(24, Transform2D(0.0, global_position))
var volley := factory.spawn_volley(data)
volley.all_bullets_set_speed(300.0, 0, -1)   # steer it afterwards (0, -1 = every bullet): speed, homing, colors, teleport...
```
Lasers work the same way, without a `LaserSpawner2D`:

```gdscript
var beam := LaserData2D.create_preset(LaserData2D.PRESET_CHARGED_SWEEP)
var laser := factory.spawn_laser(beam, [Transform2D(0.0, global_position)], self)   # one beam per transform; follows this node
factory.laser_hit.connect(func(target, _laser, _beam_index, _position) -> void: print("burned ", target))
laser.end_laser()   # or let its phases run out
```
Shots timed by your own script stay evenly spaced when you hand the spawner what is left of your timer: `spawner.shoot_late(late_sec)` instead of `shoot_once()`.

To tag, track or debug every volley in one place, whoever fired it, connect the factory's `volley_spawned(volley, spawner)`: it fires once per volley (spawn_volley, spawner shots, splits, pickups) before the volley's first move, with `spawner` null for factory volleys:

```gdscript
factory.volley_spawned.connect(func(volley: BulletVolley2D, spawner: Node) -> void:
	volley.set_meta("team", 1 if spawner == null else 2))
```

Every pattern of the spawner is a static `BulletPatterns2D.helper_generate_transforms_*` function, and `BulletVolley2D` has runtime control for every feature (see its in-editor docs). Factory-spawned bullets report their hits on the factory's signals.

## Performance

The plugin is fast by default ([How it is so fast](#how-it-is-so-fast)); these habits keep it that way:

- **Fewer, bigger volleys beat many tiny ones.** One volley is one draw call and one physics area; a pattern of 200 bullets is one volley.
- **Keep volley sizes steady.** The pool reuses volleys with the exact same bullet count and shape. Pre-warm a size at load time: `factory.populate_bullets_pool(factory.debug_expected_pool_key(data), data, 5)`.
- **No stutter at the first shot.** Godot compiles a shader when something is first drawn with it, which can stop the game for a moment (35 to 65 ms per look on a desktop, more on a phone). Spawners get their looks, lasers and frames ready as soon as they enter the level, before they fire. For what only your code fires, call `factory.warm_up(data)` while the level loads.
- **Making a game for phones?** [On phones](docs/phones.md) has measurements from a real one, the `look_detail` setting that draws fewer particles, and what to prepare before the first shot.
- **Leave `collision_culling_enabled` on** (factory, *Collision Culling*). Godot's physics sorts every hitbox every tick, and that costs more than moving the bullets; culling leaves out the ones with nothing to hit within `collision_culling_margin` px. Hits stay the same, in the same tick. Volleys that are `monitorable` and on a collision layer are never culled (your own areas may look for them), so tick `monitorable` only where you need it. Your own space queries do not find sleeping bullets: ask the factory instead (`get_bullets_in_circle`). See the difference in `test_project/stress/stress_test.tscn` with the K key.
- **Hundreds of small volleys at once?** Turn off `newest_volleys_on_top` (factory). Volleys reused from the pool then stay where they are in the draw order instead of moving to the front, which costs Godot a pass over every volley. Up to a quarter of the frame; the price is that a newer volley may be drawn under an older one it overlaps.
- **Use `Area2D` hurtboxes** for players and enemies. Physics bodies cost more, and static ones (`StaticBody2D`, tile maps) are only hit with `monitorable` on.
- **Smooth motion on 120 Hz+ screens:** turn on *Project Settings → Physics → Common → Physics Interpolation*; the factory follows it (`physics_interpolation`).
- **Measure:** the factory registers live monitors (*Debugger → Monitors → BlastBullets2D*) and `factory.get_frame_stats()` returns the same numbers. The [debugger](#debugging-bullets) writes them on the screen.
- **The 20,000 limit:** one volley holds at most 20,000 bullets by default (project setting `blastbullets2d/patterns/max_bullets_per_pattern`). It exists because one volley is one physics area, and Godot's broadphase stalls on tens of thousands of tightly packed shapes. For bigger barrages fire several smaller volleys.

## Debugging bullets

*"Why did that hit me?" "Where did it go?" "What is it chasing?"* Tick `is_debugger_enabled` in the factory's **Debugger** group:

<p align="center">
  <img src="showcase/screenshots/debugger.jpg" alt="The bullet debugger in Godot 4: hitboxes, marks where bullets hit and bounced, and a card with everything about the bullet under the mouse" width="720"/>
</p>

- **Every hitbox, exactly where the physics has it.** Bullets that are out (also the ones waiting in the pool) have a pale color of their own; `debugger_draw_inactive` hides them. Lasers show every box they test.
- **A mark wherever something happened:** a hit, a bounce, a clash, a bullet that expired or left the bounds. Each in its own color, for `debugger_mark_sec`. `debugger_draw_labels` writes it beside them: *"hit Goblin"*, *"expired x12"*.
- **Point at a bullet** and a card tells everything about it: who fired it, speed, age, hits and bounces, layers, target, the features that are on, how it ended, and the way it flew. From code: `factory.debug_follow_bullet(volley, 0)`.
- **It works while the game is paused.** Or set `factory.time_scale = 0`: the bullets stop, you walk around and look at them.
- `debugger_motion_sec` draws where every bullet is going, `debugger_draw_targets` whom it chases, `debugger_draw_stats` the numbers in the corner.

It changes nothing in the game and costs nothing while it is off. With physics interpolation the sprites glide up to one tick behind the hitboxes: the debugger shows where the physics is. `volley.debug_describe_bullet(i)` gives your own tools the same facts.

## Limits

Know these before you build a game around the plugin:

- **Y-sorting works in rows** of `y_sort_step` pixels (8 by default, 1 is exact): bullets that share a look and a row are one draw call. It is off by default and costs nothing then; on, 10,000 bullets among 300 characters add about 0.3 ms per frame.
- **Collision shapes:** `CircleShape2D`, `RectangleShape2D` and `CapsuleShape2D` (one shape per volley; each bullet's scale applies). Other shapes fall back to a circle with an error.
- **Bullets behave like `Area2D`s:** they detect and bounce, but they are not rigid bodies (no impulses). Bullets touch other bullets and laser beams only through the Clash group ([`BulletClash2D`](#recipes)), which measures them as circles (each shape's bounding radius).
- **Very fast bullets** move in steps of one physics tick. A bullet that travels further than its own size in one tick can step over a thin target unless its spawn data turns on `continuous_collision` (Collision group): then it hits everything that stands on its path, at any speed, for a few physics queries per tick. A target a bullet is spawned on is always hit. Lasers never skip a target, however fast they fly or sweep. Neither do clashes between bullets.
- **Bullets per volley:** up to `max_bullets_per_pattern` (project setting, default 20,000). Many large volleys stacked on one spot can overload Godot's physics broadphase (past about 35,000 tightly packed shapes it can even abort the game); spread out, 100,000 bullets run fine. Collision culling (on by default) keeps the bullets with nothing to hit nearby out of that count.
- **No built-in save/load or network sync** of bullets in flight (see [Multiplayer status](#multiplayer-status)).
- **C#** works through `Call` / `Set` / `Connect` (see [C#](#c)): Godot generates no C# bindings for GDExtensions, so there is no IntelliSense.
- **2D only.**

## Multiplayer status

BlastBullets2D does not replicate anything over the network by itself. What works today:

- **Every peer runs its own bullets.** Fire the same spawners on every peer (for example from an RPC or a synced state) and each peer simulates and draws them locally. Peers drift apart over time (frame timing, physics contact order, unseeded randomness), so let **one peer (the host) decide hits and damage** and treat the other peers' bullets as visuals.
- **Late joiners** can be shown the bullets already in flight with the [late-join recipe](#recipes): position, velocity and time left of every live bullet, as plain RPC-friendly arrays.

Not covered yet: the recipe restores position, velocity and lifetime only, so homing targets, bounce and hit counts, curve and wobble clocks, split chains, emitter schedules and animation frames start fresh on the joining peer. Lasers in flight and a spawner's timers (cadence, spin, movement) cannot be restored mid-way. A full state capture and restore API is planned for a later release.

## Rules worth knowing

- **Inside the plugin's callbacks** (signal handlers, attachment and timer callbacks, a resource being released) and inside Godot's physics query flush, structural calls (`reset()`, `free_*()`, `populate_*()`, `set_collision_shape_runtime()`) are refused with one error: run them with `call_deferred(...)` or their `*_deferred` versions (for example `factory.reset_deferred()`). Everywhere else they run at once, a physics frame included. Editing bullets, spawning and clearing work anywhere.
- **`free()` inside a plugin callback acts like `queue_free()`**: the volley, laser, spawner or factory stays valid until the end of the frame, then it is gone (Godot's own advice for freeing during a signal). Better, let the pool handle volleys. A volley returned to the pool is a stale handle: do not keep using a reference after its bullets are gone (its writes are refused, and nodes you parented to it are freed with that life). For visuals that ride bullets, use attachments.
- **Duplicate shared resources before editing them from code** (`data.duplicate()`), or every spawner using them changes.
- **Your scripts may use `_ready()`, `_process()` and `_physics_process()`** on the factory and spawners: the plugin does its work through notifications, so both run.
- **Collision signals arrive during the physics step** and the bullet is alive in the handler. Whether it dies is decided afterwards: lower its hit count in the handler (`volley.set_bullet_collision_count(bullet_index, 0)`) and it survives.
- **When an enemy dies,** its spawner's `orphaned_volleys` setting decides what its bullets in flight do (keep flying and hand their hits to the factory, by default).
- **A volley's `multimesh` is the plugin's:** read it freely (shaders, instance data), but do not resize or reformat it (`instance_count`, `transform_format`): Godot then reports index and buffer-size errors until the volley's next life, when the pool rebuilds it. Change bullets through the volley's own API (`set_bullet_transform`, `disable_bullet`, colors, scale).

## FAQ

<details>
<summary><b>How do I make a bullet hell in Godot 4?</b></summary>

Add a `BulletFactory2D` to your level, a `BulletSpawner2D` to your boss, give the spawner a `BulletVolleyData2D` with a texture, a speed and a hitbox, and pick a pattern: [Your first boss in 5 minutes](#your-first-boss-in-5-minutes-no-code) walks through it without code. Then connect one hit handler on the factory ([Handle hits](#handle-hits)) and add graze, bombs, lasers and boss phases from the [Recipes](#recipes). `test_project/` has three complete small games to copy from.
</details>

<details>
<summary><b>Why does my Godot game lag with many bullets?</b></summary>

Each bullet made of nodes (an `Area2D` with a sprite and a shape) costs a few nodes, a physics body, a draw item and script time every frame: at 10,000 bullets that is 30,000 nodes and about 8 ms per frame before anything is drawn ([measured](#blastbullets2d-vs-one-node-per-bullet)). BlastBullets2D moves, draws and checks all bullets of a shot as one object in C++, about 60 times cheaper in open space ([How it is so fast](#how-it-is-so-fast)).
</details>

<details>
<summary><b>How many bullets can it handle?</b></summary>

10,000 flying bullets cost about 0.13 ms per frame on a laptop CPU, and the 16,000-bullet stress scene runs at a steady 60 FPS with a boss fight going. Phones have slower CPUs, so measure your own scenes with the factory's monitors (*Debugger → Monitors → BlastBullets2D*). One volley holds up to 20,000 bullets by default ([Limits](#limits)).
</details>

<details>
<summary><b>Do I need to know C++? Does it work with GDScript and C#?</b></summary>

No C++ at all: the plugin ships prebuilt and adds ordinary nodes and resources to Godot. You set them up in the inspector and script them in GDScript with full code completion and in-editor docs. [C#](#c) works too, through `Call`, `Set` and `Connect`.
</details>

<details>
<summary><b>Does it work on mobile, the web and consoles?</b></summary>

Windows, macOS, Linux, Android, iOS and Web builds are in every release ([Runs everywhere](#runs-everywhere)). See [On the web](docs/web.md) for export settings and hosting. Consoles need Godot's console ports, which are licensed separately; the plugin is plain portable C++ and can be compiled for them from source.
</details>

<details>
<summary><b>Is it free for commercial games?</b></summary>

Yes. BlastBullets2D is MIT licensed: use it in free and commercial games and modify it, with no fees or royalties. The one condition: keep its license notice (`LICENSE.md`, already in the addon folder) with the plugin's files. A credit in your game is appreciated, not required.
</details>

<details>
<summary><b>Which Godot versions are supported? What about Godot 3?</b></summary>

BlastBullets2D 5.0.0 requires Godot 4.8 or newer. For Godot 4.5 through 4.7, use BlastBullets2D 4.0.
</details>

<details>
<summary><b>Can bullets hit other bullets?</b></summary>

Yes, through the Clash group ([`BulletClash2D`](#recipes)): player shots that cancel enemy bullets, lasers that cut them, bullets that bounce off each other, shields and bombs.
</details>

<details>
<summary><b>Is motion smooth on 120 Hz and 144 Hz monitors?</b></summary>

Yes: turn on *Project Settings → Physics → Common → Physics Interpolation* and every bullet, attachment, trail and laser is drawn between physics ticks at your screen's refresh rate.

The physics rate itself (*Physics Ticks per Second*) is yours to choose: distances, turns, weaves, lifetimes and streams come out the same from 20 to 240 ticks per second, also when it changes in the middle of a flight. With interpolation on, 60 looks smooth on every screen, and it costs half as much as 120.
</details>

<details>
<summary><b>Does it fit Google Play's quality rules?</b></summary>

The plugin gives your game room for them; the rest of the game decides the result. What Google measures (December 2026):

| Google Play looks at | The rule for games | What the plugin does |
|---|---|---|
| [16 KB memory pages](https://developer.android.com/guide/practices/page-sizes) | needed to publish updates for Android 15+ | every 64-bit Android library is built for them; the release is refused otherwise |
| [Memory](https://developer.android.com/google/play/vitals) (from February 15, 2027) | at most 2.25 GB on a phone with 4 GB, more on bigger ones | a bullet in a big volley takes about 0.7 KB, Godot's physics included: 10,000 bullets are 7 MB. Pools are reused, so memory stays flat over long sessions |
| [Crashes and freezes](https://developer.android.com/google/play/vitals) | under 1.09% of daily users see a crash, under 0.47% a freeze ("not responding") | the suites also run with memory checkers, and random battles look for crashes, leaks and endless loops |
| [Slow sessions](https://developer.android.com/google/play/vitals/slow-session) | at most a quarter of the frames slower than 20 FPS | see [Performance](#performance); `factory.get_frame_stats()` shows what bullets cost on the phone itself |
</details>

## Reference

- **In-editor docs:** every class (<kbd>F1</kbd> → `BulletSpawner2D`, `BulletFactory2D`, `BulletVolley2D`, `LaserSpawner2D`...).
- **[QUICKSTART.md](QUICKSTART.md):** one page of common bullet-hell recipes.
- **Examples:** [`test_project/examples/`](test_project/examples), one small scene per feature and three games (see [Learn from the examples](#learn-from-the-examples)).
- **Arcane Barrage:** the full game project, for [Ko-fi](https://ko-fi.com/realnikich) and [Patreon](https://patreon.com/realnikich) supporters.

<details>
<summary><b>The data model: per-bullet, shared and default values</b></summary>

Most data properties come in two flavors, and every feature resolves them with one rule:

> **per-bullet (valid) > shared (valid) > default.** Entry `i` of a per-bullet array drives bullet `i` only.

- **Per-bullet** arrays (`all_bullet_speed_data`, `all_bullet_rotation_data`, `all_bullet_curves_data`, `all_bullets_custom_data`, ...): one entry per bullet. A short array covers only its own indices; an invalid entry (null, wrong type, not finite) falls back for that bullet only.
- **Shared** values (`shared_bullet_speed_data`, `shared_bullet_rotation_data`, `shared_bullets_custom_data`, ...): one value for every bullet the per-bullet array does not cover. **With a spawner, prefer the shared fields**: a pattern's bullet count can change.
- **Tiling** (`tile_*` checkboxes, off by default): a short per-bullet array repeats (`bullet i` reads entry `i % size`), for example two speed entries for fast/slow/fast/slow.
- **Negative speed** flies backwards; NaN and infinite values are always refused with an error.
- **Inspect it live:** `volley.debug_get_curves_info(i)`, `debug_get_pattern_info(i)`, `debug_get_orbiting_info(i)` and `debug_get_wobble_info(i)` say which value a bullet uses and where it came from.
</details>

<details>
<summary><b>Changes since 4.0-beta</b></summary>

The plugin now follows Godot's own rules for code that runs inside its callbacks:

| Before | Now |
|---|---|
| `free()` of a volley, laser, spawner or factory inside a signal handler (or an attachment or timer callback) deleted it at once | it acts like `queue_free()`: valid until the end of the frame, then gone (`is_queued_for_deletion()` is true meanwhile) |
| structural calls (`reset()`, `free_*()`, `populate_*()`) were refused inside physics frames and handlers, each with its own text | refused only inside the plugin's callbacks and Godot's physics query flush, with one error naming `call_deferred(...)` and the `*_deferred` twin; a plain `call_deferred` works from a physics callback |
| internal nodes `GrazePreviewLayer2D`, `DespawnBoundsPreviewLayer2D`, `LaserDebugLayer2D`, `PatternPreviewLayer2D`, the pattern preview holder `~BlastBulletsPatternPreview`, effect and trail shards (`MultiMeshInstance2D` children of volleys and of `SpriteEffectsContainer`), the debugger's shape nodes | RenderingServer canvas items: no node to find, free or connect to (no `visibility_changed`, no `node_added`), never saved. Read them with `debug_get_preview_layers()`, `debug_get_effect_layers_info()["trail_bakes"][i]["shard_draws"]`, `debug_get_effect_state()`, `debug_get_debugger_meshes()` |
</details>

<details>
<summary><b>Migrating from version 3.x</b></summary>

The bullet classes were unified into one volley class. Rename these in your scripts and saved scenes (`.tscn` / `.tres` files store class and signal names as text):

| Old | New |
|---|---|
| `DirectionalBullets2D`, `MultiMeshBullets2D` | `BulletVolley2D` |
| `DirectionalBulletsData2D`, `MultiMeshBulletsData2D` | `BulletVolleyData2D` (scene files: `[sub_resource type="BulletVolleyData2D" ...]`) |
| `BlockBullets2D`, `BlockBulletsData2D`, `spawn_block_bullets()` | removed: use `BulletVolley2D` with one shared speed (`shared_bullet_speed_data`) |
| `MultiMeshPoolKey2D` | `VolleyPoolKey2D` |
| `MultiMeshBulletsDebugger2D` | `BulletVolleyDebugger2D` |
| `spawn_directional_bullets()`, `spawn_controllable_directional_bullets()` | `spawn_volley()` (always returns the volley) |
| factory signals `directional_area_entered` / `directional_body_entered` / `directional_life_time_over` / `directional_bounce_area_entered` / `directional_bounce_body_entered` (and `block_*`) | `area_entered` / `body_entered` / `life_time_over` / `bounce_area_entered` / `bounce_body_entered` (same names as on `BulletSpawner2D`) |
| signal argument `directional_bullets_instance` | `volley` |
| `BulletFactory2D.BulletType`, the `bullet_type` argument of `free_bullets_pool()` / `free_bullets_pool_deferred()` / `debug_get_total_bullets_amount()` / `debug_get_active_volleys_amount()` / `debug_get_bullets_pool_amount()` / `debug_get_bullets_pool_info()` | removed (one volley type) |
| `directional_bullets_debugger_color`, `block_bullets_debugger_color` | `debugger_color` |
| `reactivate_multimesh_instance()` | `reactivate_volley()` |
| volley `enable_multimesh()` | `enable_volley()` |
| volley `multimesh_attach_time_based_function()` / `multimesh_detach_time_based_function()` / `multimesh_detach_all_time_based_functions()` | `attach_time_based_function()` / `detach_time_based_function()` / `detach_all_time_based_functions()` |
| volley `is_multimesh_auto_pooling_enabled` | `is_auto_pooling_enabled` |
| debug dictionary keys `directional_total` / `directional_pooled` / `directional_hits` / `directional_misses` | `volleys_total` / `volleys_pooled` / `hits` / `misses` |
| factory child nodes `DirectionalBulletsContainer` / `DirectionalBulletsDebugger` | `BulletVolleysContainer` / `BulletVolleysDebugger` |
| `bullet_homing_target_reached` argument `multimesh_instance` | `volley` |
| a spawner needed `bullet_factory_path` | optional: an empty path uses the factory in the spawner's scene |
</details>

## Upgrading from 4.x to 5.0

1. Back up the project, or commit it.
2. Close the editor and search your scripts for [names of your own that 5.0 now uses](#names-that-are-new). Fix those **before** you open the project.
3. Replace the `blastbullets2d` folder and open the project with Godot 4.8 or newer.

No class, property or method was taken away: scenes load as they are, and so do scripts that use none of the new names.

### Names that are new

A script that extends a plugin class cannot have a variable, function or signal with a name the class now has itself, and a `class_name` cannot be one of the new classes. Godot then reports `Member "damage" redefined` or `hides a native class`, and the script does not load. Do not save scenes or resources that use such a script before it is fixed: Godot would save them without the script and its values.

The likely one is a `damage` of your own in a script that extends `BulletVolleyData2D`:

| Your variable was | What to do |
|---|---|
| `int` or `float`, 0 or more | **Delete your line.** The values saved in your scenes and `.tres` files load into the built-in `damage`, and your code reads it as before. It is a `float` now: `str(damage)` says `3.0` |
| The same, with a default other than 1 | Delete your line, then set the damage again on the resources that had your default: Godot never saved it there, and the built-in default is 1 |
| Negative numbers (healing) | Rename yours: the built-in one refuses them |
| A `String`, a `Resource`, an `Array`... | Rename yours, in the script and, with a text editor, in the `.tres` and `.tscn` files that use it. Else the value is lost and the built-in damage is 0 |

The built-in `damage` only hurts a `BulletHurtbox2D`, a new node: without one in your game it is just a number for your scripts. For any other name on the list, rename yours.

<details>
<summary><b>All new names</b> on the classes that games extend</summary>

<!-- new-names:start (generated: python3 tools/new_names.py 4.0 --readme) -->
New classes: `ActorState2D`, `BulletActor2D`, `BulletCharacter2D`, `BulletEscort2D`, `BulletExplosion2D`, `BulletFormation2D`, `BulletHealthBar`, `BulletHurtbox2D`, `BulletLook2D`, `BulletModifiers2D`, `BulletPlayer2D`, `BulletStatus2D`, `BulletTurret2D`, `BulletWave2D`, `BulletZone2D`, `LaserBodyLook2D`, `LaserLightning2D`, `LaserModifiers2D`, `LookBody2D`, `LookBurst2D`, `LookLayer2D`, `LookParticles2D`, `LookSatellites2D`, `LookTail2D`.

| You extend | Properties (each with its `set_` and `get_`) | Methods | Signals and constants |
|---|---|---|---|
| `BulletVolleyData2D` | `damage`, `explosion`, `explosion_triggers`, `hit_statuses`, `look`, `y_sort_offset` | none | none |
| `LaserData2D` | `body_look`, `chain_jumps`, `chain_range`, `custom_data`, `damage`, `explosion`, `explosion_triggers`, `hit_statuses`, `lightning`, `y_sort_offset` | none | `PRESET_CHAIN_LIGHTNING` |
| `BulletPickupData2D` | `drift_velocity`, `keep_upright`, `look`, `magnet_radius`, `merge_group`, `y_sort_offset` | none | none |
| `BulletSpawner2D` | `escorts`, `escorts_enabled`, `escorts_spawner_path`, `formation_fill_only`, `formation_path`, `helper_aimed_target_group`, `modifiers`, `shape_burst_angle_degrees`, `shape_burst_mode`, `shape_burst_start_scale`, `weapon_preset` | `apply_weapon_preset`, `get_escorts_spawner`, `get_formation`, `get_weapon_preset_names`, `get_weapon_preset_settings`, `resolve_aimed_target`, `shoot_escorts`, `shoot_late`, `turn_live_volleys` | `bullet_status_ended`, `bullet_status_started`, `escort_broke_away`, `escort_leader_lost`, `escort_returned`, `HOMING_SOURCE_TURRET`, `SHAPE_BURST_GROW`, `SHAPE_BURST_OFF`, `SHAPE_BURST_SHRINK`, `WEAPON_BOW`, `WEAPON_FIREBALL`, `WEAPON_FLAK_CANNON`, `WEAPON_FLAMETHROWER`, `WEAPON_FROST_THROWER`, `WEAPON_HOMING_MISSILES`, `WEAPON_ICE_SHARDS`, `WEAPON_LIGHTNING_BALL`, `WEAPON_MACHINE_GUN`, `WEAPON_MAGIC_MISSILES`, `WEAPON_NONE`, `WEAPON_NOVA`, `WEAPON_PLASMA_RIFLE`, `WEAPON_POISON_SPRAYER`, `WEAPON_ROCKET_LAUNCHER`, `WEAPON_SANDBLASTER`, `WEAPON_SHOTGUN`, `WEAPON_SHURIKENS`, `WEAPON_SNIPER_RIFLE`, `WEAPON_SOUND_CANNON`, `WEAPON_WATER_CANNON` |
| `LaserSpawner2D` | `helper_aimed_target_group`, `keep_burning`, `modifiers`, `weapon_preset` | `apply_weapon_preset`, `get_weapon_preset_names`, `get_weapon_preset_settings`, `resolve_aimed_target`, `shoot_late` | `LASER_TARGET_TURRET`, `WEAPON_ACID_STREAM`, `WEAPON_DEATH_RAY`, `WEAPON_FLAME_JET`, `WEAPON_FREEZE_RAY`, `WEAPON_LASER_BEAM`, `WEAPON_LASER_RIFLE`, `WEAPON_NONE`, `WEAPON_PLASMA_SNAKE`, `WEAPON_PRISM`, `WEAPON_RAIL_GUN`, `WEAPON_TESLA_COIL`, `WEAPON_WATER_JET` |
| `BulletFactory2D` | `camera_shake_scale`, `clash_max_contacts`, `collision_culling_enabled`, `collision_culling_margin`, `collision_culling_min_bullets`, `debugger_bounce_color`, `debugger_draw_labels`, `debugger_draw_stats`, `debugger_draw_targets`, `debugger_gone_color`, `debugger_hit_color`, `debugger_inactive_color`, `debugger_inspect_at_mouse`, `debugger_mark_sec`, `debugger_motion_sec`, `debugger_target_color`, `debugger_text_size`, `look_detail`, `newest_volleys_on_top`, `y_sort_bullets`, `y_sort_root`, `y_sort_step` | `clear_status`, `clear_time_scales_for_masks`, `explode`, `get_default_strike`, `get_explosion_custom_data`, `get_explosion_source`, `get_hurtboxes_in_circle`, `get_lying_pickup_count`, `get_lying_pickups_in_circle`, `get_nearest_hurtbox`, `get_statuses`, `get_time_scale_for_mask`, `give_status`, `give_status_in_circle`, `merge_lying_pickups`, `play_burst`, `set_time_scale_for_mask`, `shake_camera`, `spawn_pickups`, `spawn_pickups_deferred`, `strike_lightning`, `warm_up` | `bullet_status_ended`, `bullet_status_started`, `escort_broke_away`, `escort_leader_lost`, `escort_returned`, `exploded`, `explosion_hit`, `status_damage`, `status_ended` |
| `BulletAttachment2D` | `y_sort_offset` | none | none |

Methods that begin with `debug_` are left out.
<!-- new-names:end -->
</details>

### What looks or plays differently

**Pictures are no longer upside down.** *Before*, bullets, animated bullets, pickups, trail and one-shot effects and textured laser bodies were drawn upside down compared with a `Sprite2D`. *Now*, the same picture, rotation and scale give the same pixels as a `Sprite2D`. What to do:

- Round bullets and pictures that are the same above and below: nothing.
- You turned a picture over in its file to make up for it: turn it back.
- You made up for it with a negative scale or half a turn: take that out.
- Your own `ShaderMaterial` on a bullet, trail or laser body: `UV.y` is now 0 at the top of the picture, like on a `Sprite2D`. A shader with `1.0 - UV.y` against the old way no longer needs it. In a laser beam, 0 is the upper side when it flies right.
- Your own `mesh` is drawn as you made it, as before. (A Godot `QuadMesh` is made for 3D and shows its picture upside down in 2D: give it a negative height.)
- Hitboxes, muzzles, offsets and flight are the same. A script that reads the size of the built-in quad (`volley.multimesh.mesh.size`) finds its height negative.

| Also changed | Before | Now |
|---|---|---|
| Godot version | 4.5 or newer | 4.8 or newer |
| Bullet, effect and trail colors with HDR 2D (Forward+, Mobile) | too pale | like the `modulate` of a sprite: take out colors you made stronger for it |
| Fast bullets and lasers | could miss what they started on or passed between two ticks | hit it (bullets: with `continuous_collision`; a bullet that starts on a target always) |
| Speed factors on bullets with a speed curve | did nothing | multiply the curve |
| `homing_smoothing` on bullets that spin or follow a movement pattern | ignored, they snapped to the target | works |
| Additive direction curves | added once per tick, so the tick rate changed the path | add 60 times a second at any rate: the same at 60 ticks, retune at another rate |
| Order in which bullets of a reused volley act and are heard | the order their nodes were made in | the order they were fired in |
| Effect layers of a volley in flight | shared with its spawn data | its own copy: assign `effect_layers` to change them |
| From 1,000 bullets on | every hitbox in the physics | hitboxes with nothing near them sleep (`collision_culling_enabled`), hits are the same |
| Bullet debugger | dark blue boxes | bright cyan (`debugger_color`), with marks and a card per bullet |
| Wobble of bullets fired between two ticks, or after slow motion | leaned a few degrees to one side | weaves around the line it was shot along |
| Bolts and curvy lasers at a reflection | lost a piece of their way | keep their speed |
| A beam ended by `pierce_limit` | shot on while it faded | stays at its last target |
| Fast bullets that clash | could pass each other | clash where they meet |
| Your connections to Godot's own signals of a volley or laser (`visibility_changed`...) | stayed for its next life in the pool | end with this life, like those to the plugin's signals |
| First retarget of homing spawners | at another moment in every run | at the same moment in every run |

### 4.0 against 5.0

| | 4.0 | 5.0 |
|---|---|---|
| 10,000 flying bullets | 0.59 ms | **0.12 ms** |
| The same with trails | 1.25 ms | **0.25 ms** |
| 8 spawners, about 10,000 bullets with homing, splits and graze | 1.01 ms | **0.34 ms** |
| A spawner that fires 5,000 bullets a shot | 13.6 ms | **2.4 ms** |
| First volley of 10,000 bullets (the spawn alone) | 5.9 ms | **4.1 ms** |
| 1,400 bullets hitting walls | 0.64 ms | 0.62 ms |
| 256 laser beams | **0.41 ms** | 0.44 ms |
| 2,000 very fast bullets with `continuous_collision` | **1.46 ms** | 1.80 ms (they now hit what they missed) |
| Firing a reused volley of 10,000 from code (the spawn alone) | **1.6 ms** | 1.9 ms (won back in the first frame of flight) |
| Library, Linux release build | **6.1 MB** | 9.0 MB |

<sub>Whole frame, median of 5 runs in turns, Godot 4.8, Ryzen 7 8840HS, release builds, headless.</sub>

## C#

The plugin is a GDExtension: Godot generates no C# bindings for it, so C# calls it dynamically. Every class, method, property and signal works:

```csharp
var factory = GetNode("BulletFactory2D");
var spawner = GetNode("BulletSpawner2D");
spawner.Set("helper_bullets_amount", 24);
spawner.Call("shoot_once");
spawner.Connect("body_entered", Callable.From<GodotObject, GodotObject, int>((body, volley, index) => GD.Print(body)));
```
Wrapping the calls you use in small typed C# classes gives you IntelliSense.

## Building from source and running the tests

You only need this to change the C++ code.

- **On GitHub** open the Actions tab of your fork, run **Tests** and choose **all** to build both zip archives.
- **Locally:** Python 3.10+, SCons, a C++ compiler and a Godot 4.8 or newer editor (`godot` on PATH, `$GODOT_BIN`, or picked in the menu). Then:
  ```sh
  git clone --recursive https://github.com/nikoladevelops/godot-blast-bullets-2d.git && cd godot-blast-bullets-2d
  python3 setup.py build-debug    # about a minute on 16 cores; the library lands in test_project/addons/
  python3 setup.py test           # every suite, leak-checked
  python3 setup.py load-check     # Godot loads the build in a fresh project
  ```
  `python3 setup.py --help` lists every command (none of them waits for input); `python3 setup.py` alone opens a menu for the Godot path, build settings, icons and docs.
- **Editor buttons:** VS Code (Ctrl+Shift+B, F5), Zed (Alt+Shift+T, F4) and Rider (run configurations) build in debug, debug with debug symbols or release, run the tests, and start Godot under the debugger (`python3 tools/link_godot.py` once). Not sure a Godot method exists? `python3 tools/api_lookup.py <Class>` shows the API the plugin builds against.
- **Tests** run with `python3 tools/run_tests.py`. The [Tests workflow](.github/workflows/tests.yml) runs the full debug suite on Linux, Windows and macOS and the release suite on Linux. Weekly jobs add sanitizers, longer soaks and a nonblocking check of the next Godot preview. See [AGENTS.md](AGENTS.md) for the developer guide.
- **Tool versions:** the plugin is built with the tools Godot's own official builds use for each Godot version (Emscripten of the web templates, the Android NDK, SDK and JDK of the Android templates, the macOS and iOS minimums). They live in ONE table, `tools/godot_versions.py`; every build tool and both workflows read it. `python3 setup.py versions` prints it with the targeted Godot marked; a new Godot version is one row there (then `python3 setup.py versions --readme` rewrites this table, CI checks it is current):

<!-- godot-versions:start (generated: python setup.py versions --readme) -->
| Godot | Emscripten (web) | Android NDK | Android SDK (target / min) | Build-tools | JDK | macOS min | iOS min | GUT (tests) |
|---|---|---|---|---|---|---|---|---|
| 4.8 | 6.0.12 | r29 (29.0.14206865) | 36 / 24 | 36.1.0 | 17 | 11.0 | 15.0 | 9.7.1 |
<!-- godot-versions:end -->

- **Runtime checks** run with `python3 setup.py load-check`. Add `--export Linux --windowed` to test the release export and its pixels. Add `--debug` for the debug export. Install matching templates with `python3 setup.py install-templates linux`.

## Support

BlastBullets2D is free forever. If it helps your game:

- Leave a **star** on the repository.
- Support development on [Ko-fi](https://ko-fi.com/realnikich) or [Patreon](https://patreon.com/realnikich).
- Tutorials on [YouTube](https://www.youtube.com/@realnikich) · [X (Twitter)](https://x.com/realNikich) · [Bluesky](https://bsky.app/profile/realnikich.bsky.social)
