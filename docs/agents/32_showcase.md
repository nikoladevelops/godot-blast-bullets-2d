# 32. The showcase (asset kit, examples, games, launcher)

The showcase uses 120 physics ticks per second for finer aiming and shorter bullet steps, which cost about twice as much main-thread CPU for 10,000 bullets in flight and 1.6 times as much in the default stress scene on the test machine.

`test_project/main.tscn` is the launcher: every entry is a
`launcher/launcher_card.tscn` instance (title, line, scene) in a section grid;
a card whose scene is missing hides. Esc in an example, a game or the test lab
returns to it. `stress/stress_test.tscn` is the stress scene (instances of
`stress/ring_spawner.tscn` sharing `stress_bullets.tres`, load ramp, overdrive
gun, live `get_frame_stats()`, collision shapes, interpolation and VSync
toggles). The showcase is written like a regular Godot project: an enemy,
boss, creep, tower, level or UI piece is a scene set up in the inspector, and
scripts only hold behavior (composition over code-built nodes). Before committing showcase scripts run
`tools/showcase/gdscript_warnings.sh` (Godot shows GDScript warnings only in
the editor: the script turns them into errors through a temporary
`override.cfg`); it must print `0 GDScript warning(s)`.

| Piece | Where | Notes |
|---|---|---|
| Assets | `shared/kit/{frames,effects,sounds,ui,fonts}`, `shared/{art,background,sound,live_inspector}/` | finished art, sounds, music and the shared resources (SpriteFrames, effect layers, sound entries, the UI theme); edit them in the editor. `shared/sound/<family>/`: every file of a family is equally loud, so `volume_db` of `kit/sounds/*.tres` is the mix; `sound/keys/sound_keys.tscn` (in the HUD, the launcher and the lab) is M / comma / period. Read a windowed screenshot before keeping a look change |
| Examples | `examples/NN_*.tscn` + `examples/common/` + `examples/actors/` | every example extends `common/example.gd` (HUD, R / Esc, `damage_of`); `common/components/` holds `HealthComponent`, `HurtboxComponent` (a hit handler calls `target.hit(damage)` on any `HurtboxComponent`) and the health bar; `common/ui/` the HUD pieces and cards; `actors/` the example-only actors (the shmup boss); `player.tscn` (a tank) and `player_plane.tscn` are `BulletPlayer2D`s on `player_base.tscn`: moving, aiming, health and blinking are properties, `player.gd` adds the number keys (which child of `Weapons` may shoot) and what a hit looks like; `ui/fire_rate.gd` (HUD, mouse wheel or + / -) makes the guns an example returns from `guns()` faster and slower; `fx.gd` / `juice.gd` play effects, shake and hit-stop through the factory (`FX.factory_of(node)` finds a node's factory wherever both sit; `Juice.hit_stop` is `BulletFactory2D.hit_stop`). 24 examples (`06`, `07`, `08`: bosses on `BulletActor2D`, phases as nodes, no hit handler; `16_bullet_clash`: shots and a beam cancel orbs; `17_formation`: blades that fly out and come back; `18_zones`: three stations, a shield that sends shots back, a parry that turns them into fuel, a field that slows and bends them; `19_lightning`: chain lightning, strikes, every look live; `20_fireworks`: rockets that burst into shapes; `21_escorts`: ice shards with splinters that shoot and hunt; `23_arsenal`: `actors/any_gun.tscn` goes through every ready-made weapon). The CI runs `gdscript_warnings.sh` and `check.sh` (both fail on a finding). `integration/test_examples_run.gd` runs every top-level scene (it needs a `BulletFactory2D` child and bullets or lasers within 4 s) and plays the lessons |
| First game | `examples/00_first_game/` | no script anywhere, so it lies in a folder of its own and not beside the examples that extend `example.gd`; `launcher/way_back.tscn` gives a scene without a script its Esc and R. The scene is written from the steps in `integration/test_first_game.gd` plus pictures |
| Games | `examples/games/{neon_bastion,starfall,void_runner}` + `games/common/` | `game.gd` (title card, pause, score, win / lose); `games/common/shooter/`: `shooter_game.gd` (one hit handler, lives, bombs, graze, fuel), `enemy.gd` (fly / follow / die, aimed guns find the player), `boss.gd` + `boss_phase.gd` (each child of `Phases` is a phase, each child of a phase one attack: a spawner or a node of spawners), `level.gd` / `stage.gd` / `wave.gd` / `enemy_spawn.gd` / `formation.gd` (a level is a node tree; a stage starts when the previous one is clear), enemy scenes under `enemies/`, bosses under `<game>/bosses/`. Neon Bastion: `creeps/`, `towers/`, `board/` (pads, road, range ring), `waves/` (wave and creep-group nodes), `ui/build_menu.tscn`. Suites: `integration/test_game_neon_bastion.gd`, `test_game_shooters.gd` |
| Test lab | `test_lab/` | `test_lab.tscn` (sidebar UI `benchmark_ui.tscn`: one scene with its script per panel in `ui/panels/`, a question is a `ui/section.tscn` whose `Options` (`choices.gd`) hold `ChoiceButton`s with an exported `value`; what the player's switches choose from are lists on its `PlayerDataNode`, the bullets `data/player_bullets.tres`), player, enemy spawners, attachments, effects, data): nodes get the factory, player and spawners as exported references, enemies are handed them by their spawner, attachments follow the Z Index control through the `lab_attachments` group. No global registry. The enemy ship and turret show the code path (`spawn_volley`) with inspector-set data (`ship_bullets.tres`, `turret_bullets.tres`, duplicated per enemy: the lab edits the mask). `test_examples_run` presses every sidebar control |

Facts learned building it:
- HDR 2D is on (`rendering/viewport/hdr_2d`): a modulate above 1 blooms in
  `examples/common/world_environment.tscn`. A large bright Control (a wall, a
  filled preview) blooms over the whole screen: keep big surfaces under 1.
- A hit spark for bullets that die on their first hit is `EFFECT_ON_ANY_HIT`
  (and `SOUND_ON_ANY_HIT`); On Hit never fires for them.
- A weapon or tower takes its hits from its OWN spawner's signals
  (`weapon.area_entered`, split children included; `laser_hit` on a
  LaserSpawner2D): no custom data needed for per-tower damage. A tower that can
  be sold sets `orphaned_volleys` to Clear.
- A homing target path may name a node whose spawner is its child (the Halo
  tower orbits the tower itself: Homing Node Path + Orbiting).
- GDScript: a typed read of a freed object (`var o: Object = arr.back()`) is a script error,
  every frame: read it untyped and test `is_instance_valid` (the live inspector spammed it when
  the spawner it showed died). The inspector's window is `live_inspector.tscn`; every kind
  of row is a scene in `live_inspector/rows/` that inherits `property_row.tscn` (which type gets which row:
  `row_scenes.gd`), instanced per entry of `get_property_list()`. A gameplay marathon (every launcher scene,
  random input, deaths through `die()`, scene swaps inside hit handlers) found it; freeing nodes a
  game script holds (a boss's phase node) is a harness mistake, not a bug.
- GDScript: `const S := BulletSpawner2D` is not a constant expression, a
  script function named `_set` clashes with `Object._set`, a Control has no
  `global_rotation` (a top-level Node2D holds a level health bar).
- Godot leaks the old playback when a PLAYING `AudioStreamPlayer(2D)` is
  restarted one frame before the process quits (probed with plain nodes: 3
  leaked instances; `stop()` or `queue_free()` leak nothing): an exit-time leak
  line that names an `AudioStreamPlayback` after a look check is that, not the
  plugin.
- The scratch folder of a session does not survive a reboot: helpers that
  matter live in `tools/showcase/`.
- Smoothness: `example.gd` and the launcher switch
  `SceneTree.physics_interpolation` on (restored on exit; the factory follows
  it through Follow Project). Everything that moves does it in
  `_physics_process` or a `TWEEN_PROCESS_PHYSICS` tween, a node placed by a
  script calls `reset_physics_interpolation()`, and a Camera2D runs with
  `process_callback` Physics (Godot warns otherwise).
- A `SceneTree.create_timer` callback that captures a node outlives a scene
  change ("Lambda capture at index 0 was freed"): delayed effects use a tween
  owned by the factory, which dies with it.
- Bullets never collide with bullets (a volley's area is not reported to
  another volley; probed with two volleys on each other's layer, monitorable
  on: 0 hits, 0 bounces).
