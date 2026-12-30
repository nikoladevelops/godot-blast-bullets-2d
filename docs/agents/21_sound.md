# 21. Sound (`SoundMix2D`, `BulletSoundData2D`, `LaserSoundData2D`, mixer, spawner Sound group)

### 21.1 Pieces

| Piece | Where | Notes |
|---|---|---|
| Mix part | `data/sound_mix2d.*`, `sound_mix_{declarations,accessors,binds}2d.inc` | `SoundMix2D`: HOW a sound plays (streams + stream mode, mix, spatial, audibility, limits, fades, ducking, priority, `follow`), a plain C++ base every sound resource inherits next to `Resource`; the `.inc` files generate its declarations, validated accessors (texts name `SOUND_DATA_NAME`) and binds in each class (hooks `SOUND_MIX_TRIGGER_BINDS()` / `SOUND_MIX_LIMIT_BINDS()` keep the inspector order). The mixer reads only `SoundMix2D` (`sound_resource()`, `sound_trigger()`, `sound_mix_of2d(obj)`) |
| Entry resources | `data/bullet_sound_data2d.*`, `data/laser_sound_data2d.*` | WHEN it plays: `BulletSoundData2D` (14 SOUND_ON_* ids; On Hit = a survived hit, On Destroy = the killing one, On Any Hit (13) = both, fired before the disable like On Destroy, ring/zone filters, volley-amount gate, `follow_bullet`); `LaserSoundData2D` (14 LASER_SOUND_ON_* ids: Shot 0, Telegraph 1, Charge 2, Fire 3, Active 4, Hit 5, Pierce Start 6, Pierce End 7, Wall Hit 8, Graze 9, Graze Exit 10, Finish 11, Ended Early 12, Despawn 13; ring/zone filters, `follow_beam`, `follow_point` Tip/Muzzle; the mix enums bound on it too). Both serialized: never renumber |
| Laser arming | `laser/laser_volley2d.cpp`, `_tick.cpp` | `sound_set_effects` / `sound_arm` take `LaserSoundData2D` only; `sound_fire(trigger, pos, beam, ring, zone)` at every event site (before the event's signal); On Active once per live beam per hitting tick at `sound_beam_point`; `charge_sounded` / `ended_early` reset in `begin_life`; a followed voice rides `beam_point` while `beam_sounds` (SoundFollowKind2D LASER_TIP / LASER_MUZZLE) |
| Volley arming | `bullet_volley/bullet_volley2d_sound.cpp` | `sound_set_effects` (factory volleys), `sound_arm_from_spawner` (spawner volleys); trigger sites call `sound_fire`, On Flight calls `sound_fire_flight` from the tick |
| Factory hatch | `factory/bullet_factory2d_sound.cpp` | `sound_offer` (volleys and spawner), `play_sound` (manual), debug readouts |
| Mixer | `factory/sound_mixer2d.*` | Channels per resource (shared by every spawner using it), bounded per-sweep candidates (nearest wins), voice pool (one AudioStreamPlayer2D per voice, polyphony 1), `flush` at the end of the factory sweep |
| Spawner | `bullet_spawner/pattern_spawner2d_sound.cpp` (entries, listeners), `bullet_spawner2d.cpp` / `laser_spawner2d.cpp` (arming) | Sound group: `sound_effects`, `sound_volume_db`, listener source (`TargetSource2D`, THE target filter), On Shot / On Telegraph. Each spawner type names its entry class through hooks (`sound_entry_class`, `sound_entry_of`, `spawner_sound_trigger(SpawnerSoundEvent2D)`, `shot_noun` for the warnings) and `bind_spawner_group(..., sound_entry_class)` types the array hint: a spawner refuses the other class |
| Cosmetic RNG | `core/cosmetic_rng2d.hpp` | PCG32 for mix and effect-layer rolls only; gameplay keeps Godot's global RNG |

### 21.2 Contract

- Zero cost until armed: a trigger site tests one mask bit; an unarmed volley makes no offers.
- Audibility (distance, camera view) is judged at offer AND again at `flush` against the listener as it stands then, so a listener moved by a handler mid-sweep silences that sweep. The per-sweep offer cache is only an optimization of the offer-time check.
- Offers never play inside the sweep: `flush` plays the winners after every volley, effect and timer of the sweep (at most one tick of latency).
- The entries of one sweep start in the order they were first heard, never in the channel map's order (it follows object ids: the last free voice went to another sound in another run).
- A channel's `min_interval_sec` and `max_voices` are shared by every spawner and volley using the resource. Nearest wins each sweep.
- Fading voices hold their pool slot but never count toward `max_voices` and are never restarted. A full pool steals the oldest fading voice first, then starts the oldest live voice's fade (that one play waits one sweep).
- `pitch_scale` / `pitch_min` / `pitch_max` stop at 1000: Godot's audio mixer never finishes a looping stream at ~1e8x speed (plain AudioStreamPlayer2D nodes too), a typo like 1e9 froze the game for tens of seconds (pinned in `test_sound_data_contract`).
- `follow_bullet`: one live voice per bullet and entry; the voice rides the bullet and fades when the bullet ends. `follow_beam` (lasers): one voice per beam and entry, riding its tip or muzzle; it fades when the beam is spent or the laser ends.
- Every laser event offers its trigger once (`sound/test_sound_laser.gd` compares offers with the signals); On Finish and On Ended Early exclude each other; the offer log names the class (`sound_class`) and the event `position`, and the MixLedger counts laser offers as `laser_offer:<id>`.
- Cosmetic rolls (volume, pitch, pan, chance, stream picks, effect starts) draw from `CosmeticRng2D`. Tests reseed it with `BulletFactory2D.debug_seed_cosmetic_rng`.

### 21.3 Cost and open work

- Per tick, On Flight offers once per live bullet. A followed bullet also scans the voices of its entry (O(voices)) per offer. Measured with `sound_flight_10k` (10k bullets, followed hum): tick p50 2.03 ms before the per-sweep offer cache, 1.26 ms after (plain 10k flight is about 0.28 ms). `sound_hit_storm` (On Hit on every wall hit) is unchanged at about 0.15 ms tick.
- Ducking ranks the busy voices once per sweep (one sort, O(V log V)); equal priorities never dip each other. Duck timing: a duck applies on the sweep after its voices start.
- Offers still do per-bullet work (channel lookup, candidate copy, follow dedup over the entry's voices). The per-sweep cache removed the engine calls; the rest is the next target if the flight cost matters.

### 21.4 Tests

`test_project/tests/sound/` (17 suites, `test_sound_laser` for the laser triggers, `test_sound_rng_isolation` among them; `test_sound_reentrancy` pins user code inside the sweep). Mixer rules live in `test_sound_mixer_unit`, flight and hum rules in `test_sound_flight`, spatial and camera in `test_sound_spatial_limits` and `test_sound_camera`.
