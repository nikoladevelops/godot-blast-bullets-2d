# 13. Pattern bake cache (spawner)

- `resolve_raw_pattern` generates raw transforms (pre spin/scale/skip) once
  per `pattern_version` and re-poses them per shot (one 2x3 multiply per
  bullet). The motion class is MEASURED with probe markers: RIGID,
  TRANSLATION (same basis only, e.g. world-direction rain), NONE. Sources
  with `reads_external_state` (CHILDREN/AIMED/CORRIDOR/CUSTOM/PATH2D) and
  unseeded random always regenerate.
- Every geometry setter calls `on_pattern_changed()` (version bump +
  preview rebuild). Presets write members raw, then call it once.
- Proof: tests run with `debug_set_pattern_cache_verify(true)` (every cached
  result regenerated and compared; mismatch = error = red test);
  `test_spawner_pattern_bake` perturbs EVERY pattern property, and every
  shape knob under its OWN shape. `pattern_cache_mode = Off` exists for
  debugging.
- A bake is reused only where float32 can re-pose it inside the verifier's
  tolerance (`repose_is_exact_enough`: about four epsilons of the largest
  coordinate involved vs `1e-3 + 1e-5 * |marker|`): a bake taken at a huge,
  finite position (the chaos fuzz's hostile moves, 8e35 px) re-posed near the
  origin cancelled the offset to 0. Such a shot regenerates and re-anchors;
  ordinary coordinates keep hitting (`test_a_bake_far_away_is_never_reposed_near_the_origin`).
