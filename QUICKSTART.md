# BlastBullets2D Quickstart

Two ways in: [a whole small game in 16 steps](#your-first-game-16-steps-no-script) made of finished characters, or [your own bullets from the ground up](#the-one-idea-use-bulletspawner2d).

## Your first game: 16 steps, no script

A ship, two waves, a boss with two phases and health bars, in about five minutes. Add nodes with <kbd>Ctrl</kbd>+<kbd>A</kbd> (it searches by name); everything named in **bold** is in the inspector. The finished game is `test_project/examples/00_first_game/`.

**The player**

1. **Scene > New Scene**, choose **2D Scene** and rename its root to `FirstGame`.
2. Below it add a `BulletFactory2D`. It moves and draws every bullet of the level.
3. Below the root add a `BulletPlayer2D`, name it `Player`: **Transform > Position** `576, 540`. In the **Node** dock, **Groups**, add it to a new group `player` (the enemies look for it).
4. Below `Player` add a `BulletSpawner2D`, name it `Gun` and choose **Weapon Preset** Machine Gun.
5. Below `Player` add a `BulletHealthBar`. It places itself above the ship. Press <kbd>F6</kbd>: <kbd>WASD</kbd> or the arrow keys move, the mouse aims, the left mouse button or <kbd>Space</kbd> fires.

**Wave 1: three guns that watch you**

6. Below the root add a `BulletWave2D`, name it `Wave1`. It sends whatever is below it.
7. Below `Wave1` add a `BulletActor2D`, name it `Grunt`: **Position** `300, 150`, **Target Group** `player`, **Facing** Target.
8. Below `Grunt` add a `BulletSpawner2D` named `Gun` with the **Weapon Preset** Fireball, and a `BulletHealthBar`.
9. Select `Grunt` and press <kbd>Ctrl</kbd>+<kbd>D</kbd> twice. **Position** of the copies: `576, 100` and `850, 150`.

**Wave 2: five hunters**

10. Select `Wave1`, press <kbd>Ctrl</kbd>+<kbd>D</kbd> (the copy is `Wave2`) and delete two of its three grunts. A wave begins when the one before it is cleared, so there is nothing to connect.
11. On `Wave2` set **Spawn Place** Outside The Screen, **Repeat** `5`, **Next Repeat** By Time, **Repeat Delay Sec** `1`.
12. Below its `Grunt` add an `ActorState2D` named `Chase` and set **Move** Chase.

**Wave 3: a boss with two phases**

13. Below the root add a `BulletWave2D` named `Wave3` and below it a `BulletActor2D` named `Boss`: **Position** `576, 240`, **Target Group** `player`, **Facing** Target, **Max Health** `150`, **Body Radius** `40`.
14. Below `Boss` add a `BulletHealthBar`. It will mark where the second phase begins.
15. Below `Boss` add an `ActorState2D` named `Calm` with **Move** Wander, and below that a `BulletSpawner2D` named `Gun` with the **Weapon Preset** Nova. A gun below a state fires only in that state.
16. Below `Boss` add an `ActorState2D` named `Rage` with **Move** Keep Distance and **Begins At Once Below Health** `0.5`, and below that a `BulletSpawner2D` named `Gun` with the **Weapon Preset** Shurikens.

Press <kbd>F6</kbd>. You have three lives. Nobody told a bullet whom to hit: the player's shots hit enemies and theirs hit the player (**Guns Hit Layers** of a character).

Make it yours: **Sprite Frames** gives every character a picture. Each wave tells your own script when something happens (`wave_started`, `enemy_spawned`, `wave_cleared`, `finished`), the player too (`life_lost`, `game_over`).

---

Goal of the rest of this page: a boss that fires a spiral at your player, with hits, graze and a bullet budget, in about ten minutes. Everything here is also documented in the editor (F1 → search `BulletSpawner2D`).

## The one idea: use `BulletSpawner2D`

You can call `BulletFactory2D.spawn_volley()` yourself, but for a bullet hell **start with `BulletSpawner2D`**. It already does the things you would otherwise rebuild: 33 ready-made patterns (ring, fan, spiral, flower, rose, rain, walls with gaps...), a live preview in the editor, fire rate, bursts, telegraphs, spin, homing, graze, sound, moving along a `Path2D`, and the bake cache that makes repeated shots cheap. Reach for the factory directly only for one-off effects and scripted shots.

| Node / resource | Job |
|---|---|
| `BulletFactory2D` | One per game/level. Owns the pools, physics and rendering of every bullet. |
| `BulletSpawner2D` | One per gun/boss/turret. Decides **when and where** bullets spawn. |
| `BulletVolleyData2D` | **What** a bullet is: art, speed, lifetime, collision, hit counts. |

## 1. Set up the scene

1. Add a `BulletFactory2D` to your level.
2. Add a `BulletSpawner2D` under your boss. It fires into the factory of its scene by itself (set **Bullet Factory Path** only when a level has several factories).
3. Create a `BulletVolleyData2D` in **Spawn Data** and fill in:
   - `texture` (your bullet image, drawn facing right) or `sprite_frames` for an animated bullet; `texture_size` only when the drawn size should differ from the image
   - `collision_shape` (circle, rectangle or capsule), `collision_layer`, `collision_mask`
   - `shared_bullet_speed_data` → a `BulletSpeedData2D` (`speed`, `max_speed`, optional `acceleration`)
   - `max_life_time`
   Leave `transforms` alone: the spawner's pattern provides the positions.
4. In **Patterns** pick a `pattern_source` (for example Spiral) and set `helper_bullets_amount`. The preview shows exactly where bullets will start.
5. In **Shooting** turn on `shooting_enabled` and set `shoot_interval_sec`. Press play.

> Per-bullet speed arrays need exactly one entry per bullet. Because a spawner's count can change with the pattern, use the **shared** fields (`shared_bullet_speed_data`, `shared_bullets_custom_data`) unless you really want bullet 3 to differ from bullet 4.

## 2. Things a bullet hell almost always needs

| I want to... | Do this |
|---|---|
| Try patterns fast | `apply_pattern_preset(BulletPatterns2D.PATTERN_PRESET_SPIRAL_3ARM)`, then tune the `helper_*` group |
| Make the boss spin its fire | `spin_enabled`, `spin_mode`, `spin_speed_deg_per_sec` |
| Fire in waves | `burst_enabled`, `burst_count`, `burst_interval_sec` (optional `burst_alternate_mirror`) |
| Warn the player first | `telegraph_enabled` and `telegraph_sec`; react to `volley_telegraphed` |
| Chain attacks | `spawn_pattern_list(...)`; the `pattern_list_finished` signal tells you when to pick the next one |
| Aim at the player | `pattern_source` = Aimed, or enable `homing_enabled` with `homing_target_source` = Node Group and `homing_node_group` = your player group |
| React when a homing bullet arrives | Connect `volley_bullet_homing_target_reached`; it repeats after every retarget pass (`homing_retarget_mode`) while a bullet sits on its target: turn on `homing_retarget_keeps_same_targets` to hear it once per target |
| Hurt the player | Connect the spawner's `area_entered` / `body_entered` signals (see below) |
| Swarm the player (boids) | `flock_enabled` (Flocking group) plus `homing_enabled`: an empty `flock` flies the default rules, keeping bullets apart while they chase, for any sprite size. To tune, assign a `BulletFlock2D` and pick a preset (Swarm, Fly Together, Keep Distance, Tight Group) |
| Find out why a feature does nothing | `print("\n".join($BulletSpawner2D.debug_explain_features()))`: one sentence per steering group (targets found now, turn rates, how homing, orbit and the flock mix) plus the setup warnings |
| Reward near misses | `graze_enabled`, `graze_node_group`, and one or more `GrazeZone2D` in `graze_zones` |
| Cap the screen | `max_live_bullets` on the spawner (0 = unlimited): shots are skipped with `volley_skipped("over_budget")` |
| Move the boss | `movement_enabled` with a `Path2D` in `movement_path`; shots inherit its speed (`inherit_movement_velocity`) |
| Wipe the screen (bomb, player death, phase change) | `factory.clear_active_bullets()` (works inside handlers too) |
| Stop and resume | `pause_shooting()`, `resume_shooting()`, `reset_shooting()`; `shoot_once()` for scripted shots |
| Boss dies mid-attack | `orphaned_volleys` decides if its bullets keep flying or vanish |

### Hits and graze, in code

```gdscript
extends Node

@onready var boss_gun: BulletSpawner2D = $Boss/BulletSpawner2D

func _ready() -> void:
	boss_gun.area_entered.connect(_on_bullet_hit_area)
	boss_gun.bullet_grazed.connect(_on_graze)

# The bullet is still alive in the handler: read its data, then let it die.
func _on_bullet_hit_area(target: Object, volley: BulletVolley2D, bullet_index: int) -> void:
	var data := volley.bullet_get_custom_data(bullet_index) # this bullet's own Resource (All Bullets Custom Data), else null
	if data == null:
		data = volley.shared_bullets_custom_data # the volley's shared one
	if target.has_method("take_hit"):
		target.take_hit(data.damage if data else 1)

func _on_graze(_target: Node2D, _volley: BulletVolley2D, _index: int, _zone: GrazeZone2D, ring_index: int) -> void:
	score += 10 * (ring_index + 1) # ring_index 0 = ring_1_radius, 1 = ring_2_radius, ...
```

Spawner volleys signal on the **spawner**, factory-spawned volleys on the **factory**, never both. Graze is the exception: it reaches the spawner first and always the factory too.

### Spawning a one-off volley from code

```gdscript
var data := preload("res://bullets/sparkle.tres").duplicate() as BulletVolleyData2D # never edit the shared resource
data.transforms = BulletPatterns2D.helper_generate_transforms_ring(24, Transform2D(0.0, boss.global_position))
var volley := factory.spawn_volley(data)
```

## Coins, slow motion and variety

```gdscript
var coin := BulletPickupData2D.new()
coin.sprite_frames = preload("res://coin_frames.tres")
coin.animation = &"spin"
factory.pickup_collected.connect(func(target, pos, volley, idx, value): score += 1)
factory.convert_all_bullets_to_pickups(coin, player)   # bullets become coins that fly to the player
factory.time_scale = 0.3                               # slow motion for everything
spawner.bullet_scale_mode = BulletSpawner2D.BULLET_SCALE_UNIFORM
spawner.bullet_scale_min = 0.7
spawner.bullet_scale_max = 1.6
spawner.bullet_color_mode = BulletSpawner2D.COLOR_MODE_GRADIENT_ACROSS_PATTERN  # a rainbow ring
```

## Lasers and bullets that shoot

A `LaserSpawner2D` takes the same pattern, cadence and movement settings as a
`BulletSpawner2D` and fires a beam per pattern slot:

```gdscript
$BossLasers.laser_data = LaserData2D.create_preset(LaserData2D.PRESET_CHARGED_SWEEP)
$BossLasers.laser_data.collision_mask = 2        # the player's layer
$BossLasers.laser_hit.connect(func(target, laser, beam, pos): target.hurt())

# Bullets that fire while flying: every bullet of $Boss fires $Sparks's pattern.
$Sparks.shooting_enabled = false
$Boss.emitter_spawner_path = $Boss.get_path_to($Sparks)  # a LaserSpawner2D works too
$Boss.emitter_enabled = true                             # timing: $Boss.emitter (BulletEmitterData2D)
```


## 3. Performance habits

- **Keep bullet counts steady per volley.** Pooling is by exact `(bullet count, shape)`; a repeat of the same size is a cheap reuse, a new size is a fresh allocation. Constant-size patterns are ideal. Pre-warm the sizes you use with `factory.populate_bullets_pool(key, data, n)` at load time (`factory.debug_expected_pool_key(data)` gives you the key).
- **Fewer, bigger volleys beat many tiny ones**: one volley is one MultiMesh draw and one physics area. All bullets in a volley share one texture, so put different looks in different spawners/data.
- Use areas for enemies and the player; static bodies need `monitorable` on and cost more.
- Turn on the project setting *Physics → Common → Physics Interpolation* for smooth bullets on 120 Hz+ screens: the factory's `physics_interpolation` follows it by default.
- Watch the numbers with `factory.get_frame_stats()` or `register_performance_monitors`, and see the shapes with the factory's debugger (`is_debugger_enabled`).
- For a phone game read [On phones](docs/phones.md): preparing the first shot, drawing fewer particles with `look_detail`, and measurements from a real phone.
- For a browser game read [On the web](docs/web.md) for export settings, hosting and when to try threads.
- The per-call bullet limit defaults to 20,000 and mainly catches typos. Raise it with the project setting `blastbullets2d/patterns/max_bullets_per_pattern` or `BulletPatterns2D.set_max_bullets_per_pattern(n)`, but know the cost: one volley is one physics area with a shape per bullet, and tens of thousands of tightly packed shapes make Godot's broadphase hitch for seconds and can abort the game. For bigger barrages fire several volleys of a few thousand bullets (several spawners, or `burst_count`).

## 4. Gotchas that bite first-timers

- **Structural calls** (`reset`, `free_*`, `populate_*`) are refused inside the plugin's callbacks (signal handlers, attachment and timer callbacks) and Godot's physics query flush: use `call_deferred(...)` or the `*_deferred` versions there. Anywhere else they run at once.
- `free()` inside a plugin callback acts like `queue_free()` (gone at the end of the frame). A pooled volley can be handed out again later, so do not keep a stale reference to an expired one.
- A spawner that is not ready, has no factory or no spawn data skips its shot and says why in `volley_skipped`. Check the editor warnings on the node (`get_setup_warnings()`).
- Not supported: polygon collision shapes, save/load of live bullets. Bullets never collide with bullets through physics: bullets that cancel or bounce off each other (and off laser beams) use the **Clash** group (`clash_enabled` + a `BulletClash2D`), inside one factory.

## Where next

[README.md](README.md) for the full feature list and installation, the in-editor class docs for every property, and `test_project/` (press F5): a launcher with three small games, the examples (one feature each, every input listed on screen), a stress test and the test lab. F2 in any of them opens the live inspector.
