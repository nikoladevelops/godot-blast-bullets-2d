// Observability: frame stats, Performance monitors, the collision-shape debugger
// knobs and the debug_* introspection used by the test suites.

#include "bullet_spawner/pattern_spawner2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "factory/bullet_factory2d_internal.hpp"

#include <unordered_set>

using namespace godot;

namespace BlastBullets2D {

uint64_t BulletFactory2D::performance_monitors_owner_id = 0;

Dictionary BulletFactory2D::debug_get_factory_state() {
	Dictionary d;
	d["is_ready"] = is_ready;
	d["is_busy"] = is_factory_busy;
	d["is_iterating"] = is_iterating_bullets;
	d["is_tearing_down"] = is_tearing_down;
	d["processing"] = is_factory_processing_bullets;
	d["volleys_total"] = (int)all_volleys.size();
	d["volleys_pooled"] = volley_pool.get_total_amount_pooled();
	d["attachments_pooled"] = bullet_attachments_pool.get_total_amount_pooled();
	return d;
}

int BulletFactory2D::get_active_bullet_count() const {
	int total = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		if (volley != nullptr && volley->is_active && !volley->is_queued_for_deletion()) {
			total += volley->active_bullets_counter;
		}
	}
	return total;
}

Dictionary BulletFactory2D::get_frame_stats() const {
	Dictionary d;
	d["physics_ticks"] = (int64_t)stats_physics_ticks;
	d["physics_tick_usec"] = (int64_t)stats_last_physics_tick_usec;
	d["peak_physics_tick_usec"] = (int64_t)stats_peak_physics_tick_usec;
	d["render_usec"] = (int64_t)stats_last_render_usec;
	d["flock_usec"] = (int64_t)stats_last_flock_usec;
	d["volleys_ticked"] = stats_last_tick_volleys;
	d["bullets_ticked"] = stats_last_tick_bullets;
	d["collision_records_total"] = (int64_t)stats_collision_records_total;
	d["expired_bullets_total"] = (int64_t)stats_expired_bullets_total;
	d["spawned_bullets_total"] = (int64_t)stats_spawned_bullets_total;
	d["pool_hits"] = (int64_t)pool_hits;
	d["pool_misses"] = (int64_t)pool_misses;
	d["active_bullets"] = get_active_bullet_count();
	int active_volleys = 0;
	int pooled_volleys = 0;
	int parked_volleys = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		if (volley == nullptr || volley->is_queued_for_deletion()) {
			continue;
		}
		// The real buckets (same source as debug_get_life_state and
		// debug_get_active_volleys_amount): a PARKED volley (auto pooling off)
		// is neither active nor pooled, and a queued one is already gone.
		if (volley->is_pooled_in_pool) {
			pooled_volleys++;
		} else if (volley->is_active) {
			active_volleys++;
		} else {
			parked_volleys++; // auto pooling off: frozen, still owned, wakeable
		}
	}
	d["active_volleys"] = active_volleys;
	d["pooled_volleys"] = pooled_volleys;
	d["parked_volleys"] = parked_volleys;
	d["active_effects"] = get_active_effect_count();
	d["active_attachments"] = const_cast<BulletFactory2D *>(this)->debug_get_active_attachments_amount();
	return d;
}

void BulletFactory2D::reset_frame_stats() {
	stats_peak_physics_tick_usec = 0;
	stats_collision_records_total = 0;
	stats_expired_bullets_total = 0;
	stats_spawned_bullets_total = 0;
	stats_physics_ticks = 0;
}

void BulletFactory2D::set_register_performance_monitors(bool value) {
	register_performance_monitors = value;
	if (!is_ready) {
		return;
	}
	if (value) {
		register_monitors();
	} else {
		unregister_monitors();
	}
}

bool BulletFactory2D::get_register_performance_monitors() const {
	return register_performance_monitors;
}

static const char *const kBlastMonitorIds[] = {
	"BlastBullets2D/Active Bullets",
	"BlastBullets2D/Active Volleys",
	"BlastBullets2D/Pooled Volleys",
	"BlastBullets2D/Parked Volleys",
	"BlastBullets2D/Physics Tick (ms)",
	"BlastBullets2D/Peak Physics Tick (ms)",
	"BlastBullets2D/Interpolation (ms)",
	"BlastBullets2D/Active Effects",
	"BlastBullets2D/Active Attachments",
};

void BulletFactory2D::register_monitors() {
	if (!register_performance_monitors || owns_performance_monitors || Engine::get_singleton()->is_editor_hint()) {
		return;
	}
	// Another live factory already owns the global ids: skip silently (the
	// monitors would collide). Stale owner ids (freed factory) are reclaimed.
	if (performance_monitors_owner_id != 0 && ObjectDB::get_instance(ObjectID(performance_monitors_owner_id)) != nullptr) {
		return;
	}
	Performance *perf = Performance::get_singleton();
	if (perf == nullptr) {
		return;
	}
	const Callable callables[] = {
		callable_mp_safe(this, &BulletFactory2D::_monitor_active_bullets),
		callable_mp_safe(this, &BulletFactory2D::_monitor_active_volleys),
		callable_mp_safe(this, &BulletFactory2D::_monitor_pooled_volleys),
		callable_mp_safe(this, &BulletFactory2D::_monitor_parked_volleys),
		callable_mp_safe(this, &BulletFactory2D::_monitor_physics_tick_ms),
		callable_mp_safe(this, &BulletFactory2D::_monitor_peak_physics_tick_ms),
		callable_mp_safe(this, &BulletFactory2D::_monitor_render_ms),
		callable_mp_safe(this, &BulletFactory2D::_monitor_active_effects),
		callable_mp_safe(this, &BulletFactory2D::_monitor_active_attachments),
	};
	static_assert(sizeof(callables) / sizeof(callables[0]) == sizeof(kBlastMonitorIds) / sizeof(kBlastMonitorIds[0]), "one callable per monitor id");
	for (int i = 0; i < (int)(sizeof(kBlastMonitorIds) / sizeof(kBlastMonitorIds[0])); ++i) {
		const StringName id(kBlastMonitorIds[i]);
		if (perf->has_custom_monitor(id)) {
			perf->remove_custom_monitor(id); // stale registration from a freed owner
		}
		perf->add_custom_monitor(id, callables[i]);
	}
	owns_performance_monitors = true;
	performance_monitors_owner_id = get_instance_id();
}

void BulletFactory2D::unregister_monitors() {
	if (!owns_performance_monitors) {
		return;
	}
	owns_performance_monitors = false;
	if (performance_monitors_owner_id == get_instance_id()) {
		performance_monitors_owner_id = 0;
	}
	Performance *perf = Performance::get_singleton();
	if (perf == nullptr) {
		return;
	}
	for (const char *raw_id : kBlastMonitorIds) {
		const StringName id(raw_id);
		if (perf->has_custom_monitor(id)) {
			perf->remove_custom_monitor(id);
		}
	}
}

void BulletFactory2D::hand_monitors_to_another_factory() {
	// The owner left the tree or is being freed: another ready factory in
	// the tree (that wants them) keeps the monitors alive.
	for (BulletFactory2D *other : factories_in_tree) {
		if (other != this && other->is_ready && !other->is_tearing_down && other->register_performance_monitors) {
			other->register_monitors();
			return;
		}
	}
}

Variant BulletFactory2D::_monitor_active_bullets() { return get_active_bullet_count(); }

Variant BulletFactory2D::_monitor_active_volleys() { return get_frame_stats()["active_volleys"]; }

Variant BulletFactory2D::_monitor_pooled_volleys() { return get_frame_stats()["pooled_volleys"]; }
Variant BulletFactory2D::_monitor_parked_volleys() { return get_frame_stats()["parked_volleys"]; }

Variant BulletFactory2D::_monitor_physics_tick_ms() { return (double)stats_last_physics_tick_usec / 1000.0; }

Variant BulletFactory2D::_monitor_peak_physics_tick_ms() { return (double)stats_peak_physics_tick_usec / 1000.0; }

Variant BulletFactory2D::_monitor_render_ms() { return (double)stats_last_render_usec / 1000.0; }

Variant BulletFactory2D::_monitor_active_effects() { return get_active_effect_count(); }

Variant BulletFactory2D::_monitor_active_attachments() { return debug_get_active_attachments_amount(); }

Dictionary BulletFactory2D::debug_get_pool_hit_stats() const {
	Dictionary d;
	d["hits"] = (int64_t)pool_hits;
	d["misses"] = (int64_t)pool_misses;
	return d;
}

void BulletFactory2D::debug_reset_pool_stats() {
	pool_hits = 0;
	pool_misses = 0;
}

void BulletFactory2D::debug_free_like_release(Object *object) {
	Node *node = Object::cast_to<Node>(object);
	if (node == nullptr) {
		UtilityFunctions::push_error("BulletFactory2D.debug_free_like_release: expects a live Node, nothing freed.");
		return;
	}
	memdelete(node);
}

Array BulletFactory2D::debug_get_debugger_meshes() const {
	const BulletVolleyDebugger2D *debugger = is_ready && !is_tearing_down ? volley_debugger.get() : nullptr;
	return debugger != nullptr ? debugger->debug_get_meshes() : Array();
}

Array BulletFactory2D::debug_get_structural_methods() {
	Array out;
#define BLAST_STRUCTURAL_ROW(c, m, t) out.push_back(Array::make(String(c), String(m), t));
	BLAST_STRUCTURAL_METHODS(BLAST_STRUCTURAL_ROW)
#undef BLAST_STRUCTURAL_ROW
	return out;
}

bool BulletFactory2D::debug_in_user_code_scope() {
	return user_code_depth2d() > 0;
}

Dictionary BulletFactory2D::debug_validate_spawn_data(const Ref<BulletVolleyData2D> &spawn_data) {
	Dictionary d;
	d["warning"] = ""; // every result carries {ok, error, warning}
	if (spawn_data.is_null()) {
		d["ok"] = false;
		d["error"] = "spawn_data is null.";
		return d;
	}
	if (spawn_data->transforms.size() == 0) {
		d["ok"] = false;
		d["error"] = "spawn_data has no transforms.";
		return d;
	}
	// Reuse the real gate without spawning: temporarily route through the
	// shared validator with a debug caller name. Errors are pushed by the
	// validator itself; here we only report ok/error for tests.
	const bool ok = validate_spawn_data(spawn_data, "debug_validate_spawn_data");
	d["ok"] = ok;
	if (!ok) {
		d["error"] = "validate_spawn_data rejected the data (see error log).";
	} else {
		d["error"] = "";
		// Invisible-bullet lint. Null frames + zero override + no mesh
		// means nothing renders; warn loudly in tests before shipping invisible volleys.
		// Note: texture facing (RIGHT) cannot be detected automatically; the
		// docs + spawn warning below are the lint for that.
		if (!spawn_data->draws_something()) {
			d["warning"] = "No sprite_frames and zero texture_size: bullets will be invisible. Assign SpriteFrames (art facing Vector2.RIGHT) or a texture_size/mesh.";
		}
	}
	return d;
}

Dictionary BulletFactory2D::debug_check_interpolation_status() {
	Dictionary d;
	const bool project_enabled = godot_interpolation_enabled(); // the live switch, not the stored setting
	d["mode"] = (int)physics_interpolation;
	d["factory_enabled"] = use_physics_interpolation;
	d["project_enabled_2d"] = project_enabled;
	const bool on_alone = physics_interpolation == INTERPOLATION_ON && !project_enabled;
	const bool off_alone = physics_interpolation == INTERPOLATION_OFF && project_enabled;
	d["mismatch"] = on_alone || off_alone;
	if (on_alone) {
		d["hint"] = "physics_interpolation is On but Godot's physics interpolation is OFF (SceneTree.physics_interpolation): bullets are smooth, the rest of the scene steps. Enable it (Project Settings or at runtime) or use Follow Project.";
	} else if (off_alone) {
		d["hint"] = "Project interpolation is ON but physics_interpolation is Off: bullets are drawn at their physics poses. Use Follow Project (the default) or On.";
	} else {
		d["hint"] = "Interpolation flags agree.";
	}
	return d;
}

PackedInt64Array BulletFactory2D::debug_get_live_volley_ids(uint64_t owner_spawner_id) {
	PackedInt64Array ids;
	for (const BulletVolley2D *volley : all_volleys) {
		if (volley != nullptr && volley->is_active && !volley->is_queued_for_deletion() && volley->owner_spawner_id == owner_spawner_id) {
			ids.push_back((int64_t)volley->get_instance_id());
		}
	}
	return ids;
}

Ref<VolleyPoolKey2D> BulletFactory2D::debug_expected_pool_key(const Ref<BulletVolleyData2D> &spawn_data) {
	Ref<VolleyPoolKey2D> out;
	if (spawn_data.is_null() || spawn_data->transforms.size() == 0) {
		UtilityFunctions::push_error("debug_expected_pool_key: spawn_data is null or has no transforms.");
		return out;
	}
	const PhysicsServer2D::ShapeType effective = CollisionShapeHelper2D::get_effective_type(spawn_data->collision_shape, false);
	out.instantiate();
	out->set_amount_bullets((int)spawn_data->transforms.size());
	out->set_shape_type(effective);
	out->set_use_bullet_colors(spawn_data->wants_bullet_colors());
	out->set_use_look(spawn_data->look.is_valid());
	return out;
}

Ref<VolleyPoolKey2D> BulletFactory2D::debug_get_pool_bucket(BulletVolley2D *volley) {
	Ref<VolleyPoolKey2D> out;
	if (volley == nullptr) {
		UtilityFunctions::push_error("debug_get_pool_bucket: volley is null.");
		return out;
	}
	const PoolKey k = volley->get_pool_key();
	out.instantiate();
	out->set_amount_bullets(k.amount_bullets);
	out->set_shape_type(k.shape_type);
	out->set_use_bullet_colors(k.colors);
	out->set_use_look(k.look);
	return out;
}

Dictionary BulletFactory2D::debug_assert_no_dangling() {
	Dictionary d;
	d["ok"] = true;
	d["error"] = "";
	d["volleys_total"] = (int)all_volleys.size(); // on the failure paths too
	auto fail = [&d](const String &why) {
		d["ok"] = false;
		d["error"] = "volleys: " + why;
		return d;
	};
	for (int i = 0; i < (int)all_volleys.size(); ++i) {
		const BulletVolley2D *volley = all_volleys[i];
		if (volley == nullptr) {
			return fail("null entry at index " + String::num_int64(i));
		}
		if (volley->sparse_set_id != i) {
			return fail("sparse_set_id mismatch at index " + String::num_int64(i));
		}
		if (volley->is_queued_for_deletion()) {
			return fail("queued-for-deletion entry still tracked at index " + String::num_int64(i));
		}
	}
	for (int id : volley_set.get_active_indexes()) {
		if (id < 0 || id >= (int)all_volleys.size() || all_volleys[id] == nullptr || !all_volleys[id]->is_active) {
			return fail("active set holds stale id " + String::num_int64(id));
		}
	}
	if (!volley_set.debug_validate()) {
		return fail("tick set sparse/dense invariants broke");
	}
	// Life-state invariants (ACTIVE / PARKED / POOLED, see BulletVolley2D):
	// the counter mirrors the live set, an active volley is ticked, and a
	// pooled volley is fully released (no live bullet, attachment, timer,
	// owner, queued record or parked overlap).
	for (int i = 0; i < (int)all_volleys.size(); ++i) {
		const BulletVolley2D *volley = all_volleys[i];
		const String at = " at index " + String::num_int64(i);
		if (volley->active_bullets_counter != volley->all_bullets_enabled_set.size()) {
			return fail("live counter (" + String::num_int64(volley->active_bullets_counter) + ") != live set (" + String::num_int64(volley->all_bullets_enabled_set.size()) + ")" + at);
		}
		if (volley->is_active != (volley->active_bullets_counter > 0)) {
			return fail("is_active disagrees with the live counter" + at);
		}
		if (volley->is_active && !volley_set.contains(i)) {
			return fail("active volley missing from the tick set" + at);
		}
		if (volley->is_pooled_in_pool) {
			if (volley->is_active) {
				return fail("pooled volley is active" + at);
			}
			if (volley->get_amount_active_attachments() != 0) {
				return fail("pooled volley still holds attachments" + at);
			}
			if (!volley->custom_timers.empty()) {
				return fail("pooled volley still holds timers" + at);
			}
			if (volley->owner_spawner_id != 0) {
				return fail("pooled volley still has an owner" + at);
			}
			if (!volley->all_collided_bullets.empty() || !volley->paused_overlaps.empty()) {
				return fail("pooled volley still holds collision records" + at);
			}
			if (!volley->life_released) {
				return fail("pooled volley was never released" + at);
			}
			if (volley->flock_config != nullptr) {
				return fail("pooled volley still flocks" + at);
			}
			if (volley->clash_config != nullptr || !volley->clash_hits.empty()) {
				return fail("pooled volley still clashes" + at);
			}
			if (volley->formation != nullptr || !volley->formation_seats.empty()) {
				return fail("pooled volley still belongs to a formation" + at);
			}
			if (volley->escort_ride != nullptr || !volley->escort_events.empty() || !volley->led_jumps.empty()) {
				return fail("pooled volley still escorts, or is escorted" + at);
			}
			if (volley->split_config != nullptr || volley->split_spawn_data.is_valid() || volley->split_arming_cache != nullptr || !volley->split_counts.empty()) {
				return fail("pooled volley still splits" + at);
			}
		}
		const String problem = volley->debug_check_invariants();
		if (!problem.is_empty()) {
			return fail(problem + at);
		}
	}
	// The armed count gates the flock pass: it must match the volleys that
	// hold a flock config (a lower count would silently stop flocking).
	int flock_held = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		flock_held += volley->flock_config != nullptr ? 1 : 0;
	}
	if (flock_held != flock_armed_volleys) {
		return fail("flock armed count (" + String::num_int64(flock_armed_volleys) + ") != volleys holding a flock config (" + String::num_int64(flock_held) + ")");
	}
	// The clash pass is gated the same way.
	int clash_held = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		clash_held += volley->clash_config != nullptr ? 1 : 0;
	}
	if (clash_held != clash_armed_volleys) {
		return fail("clash armed count (" + String::num_int64(clash_armed_volleys) + ") != volleys holding a clash config (" + String::num_int64(clash_held) + ")");
	}
	// Escorts tick after their leaders only while this count says so.
	int escorting = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		escorting += volley->escort_ride != nullptr ? 1 : 0;
	}
	if (escorting != escort_armed_volleys) {
		return fail("escort armed count (" + String::num_int64(escort_armed_volleys) + ") != volleys that escort (" + String::num_int64(escorting) + ")");
	}
	int pooled_flags = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		pooled_flags += volley->is_pooled_in_pool ? 1 : 0;
	}
	const std::vector<std::pair<PoolKey, BulletVolley2D *>> entries = volley_pool.debug_entries();
	if ((int)entries.size() != pooled_flags) {
		return fail("pool holds " + String::num_int64((int64_t)entries.size()) + " entries but " + String::num_int64(pooled_flags) + " volleys are flagged pooled");
	}
	std::unordered_set<const BulletVolley2D *> pooled_seen;
	for (const auto &entry : entries) {
		const BulletVolley2D *volley = entry.second;
		if (volley == nullptr) {
			return fail("pool holds a null entry");
		}
		if (!pooled_seen.insert(volley).second) {
			return fail("pool holds a volley twice");
		}
		if (volley->sparse_set_id < 0 || volley->sparse_set_id >= (int)all_volleys.size() || all_volleys[volley->sparse_set_id] != volley) {
			return fail("pool holds an untracked volley");
		}
		if (!(entry.first == volley->get_pool_key())) {
			return fail("pooled volley sits in the wrong bucket");
		}
	}
	// Splits wait only between a sweep and its flush (or until the next
	// sweep when recorded outside one): never while tearing down.
	if (is_tearing_down && !pending_splits.empty()) {
		return fail("pending splits survive the teardown");
	}
	if (split_flush_running) {
		return fail("a split flush never finished");
	}
	if (is_tearing_down && !pending_emits.empty()) {
		return fail("pending emitter shots survive the teardown");
	}
	if (emit_flush_running) {
		return fail("an emitter flush never finished");
	}
	const String laser_error = debug_check_lasers();
	if (!laser_error.is_empty()) {
		return fail("lasers: " + laser_error);
	}
	for (const SplitRequest2D &r : pending_splits) {
		if (r.stage.is_null() || r.data.is_null() || r.config == nullptr || r.child_depth < 1) {
			return fail("a queued split is incomplete");
		}
	}
	d["volleys_total"] = (int)all_volleys.size();
	return d;
}

// The cached values are always current (written before the debugger), so a
// debugger recreated after a script freed it gets the latest settings. A live
// debugger is read through its id: never during teardown, never freed.
Color BulletFactory2D::get_debugger_color() const {
	const BulletVolleyDebugger2D *debugger = is_ready && !is_tearing_down ? volley_debugger.get() : nullptr;
	return debugger != nullptr ? debugger->get_debugger_color() : debugger_color_cached_before_ready;
}

void BulletFactory2D::set_debugger_color(const Color &new_color) {
	// Written into every debug MultiMesh buffer and the laser overlay's draws.
	if (!Math::is_finite(new_color.r) || !Math::is_finite(new_color.g) || !Math::is_finite(new_color.b) || !Math::is_finite(new_color.a)) {
		UtilityFunctions::push_error("BulletFactory2D: debugger_color must be finite, keeping the old value.");
		return;
	}
	debugger_color_cached_before_ready = new_color;
	if (!is_ready || is_tearing_down) {
		return;
	}
	heal_owned_children();
	if (BulletVolleyDebugger2D *debugger = volley_debugger.get()) {
		debugger->set_debugger_color(new_color);
	}
}

void BulletFactory2D::set_debugger_z_index(int value) {
	if (value < -4096 || value > 4096) {
		UtilityFunctions::push_error("BulletFactory2D: debugger_z_index must be between -4096 and 4096, keeping the old value.");
		return;
	}
	debugger_z_index = value;
	if (!is_ready || is_tearing_down) {
		return;
	}
	laser_debug_item.set_z(value, true);
	if (BulletVolleyDebugger2D *debugger = volley_debugger.get()) {
		debugger->set_debugger_z_index(value);
	}
}

bool BulletFactory2D::get_is_debugger_enabled() const {
	if (!is_ready || is_tearing_down) {
		return is_debugger_enabled_cached_before_ready;
	}
	const BulletVolleyDebugger2D *debugger = volley_debugger.get();
	return debugger != nullptr ? debugger->get_is_debugger_enabled() : is_debugger_enabled_cached_before_ready;
}

void BulletFactory2D::set_is_debugger_enabled(bool new_is_enabled) {
	is_debugger_enabled_cached_before_ready = new_is_enabled;
	if (!is_ready || is_tearing_down) {
		return;
	}
	heal_owned_children();
	if (BulletVolleyDebugger2D *debugger = volley_debugger.get()) {
		debugger->set_is_debugger_enabled(new_is_enabled);
	}
	if (!new_is_enabled) {
		refresh_laser_debug_layer(); // hidden and emptied at once
	}
}

int BulletFactory2D::get_debugger_max_providers() const {
	const BulletVolleyDebugger2D *debugger = is_ready && !is_tearing_down ? volley_debugger.get() : nullptr;
	return debugger != nullptr ? debugger->get_max_debug_providers() : debugger_max_providers_cached_before_ready;
}

void BulletFactory2D::set_debugger_max_providers(int v) {
	const int clamped = (v < 0) ? 0 : v;
	debugger_max_providers_cached_before_ready = clamped;
	if (!is_ready || is_tearing_down) {
		return;
	}
	heal_owned_children();
	if (BulletVolleyDebugger2D *debugger = volley_debugger.get()) {
		debugger->set_max_debug_providers(clamped);
	}
}

bool BulletFactory2D::get_debugger_draw_inactive() const {
	const BulletVolleyDebugger2D *debugger = is_ready && !is_tearing_down ? volley_debugger.get() : nullptr;
	return debugger != nullptr ? debugger->get_draw_inactive_shapes() : debugger_draw_inactive_cached_before_ready;
}

void BulletFactory2D::set_debugger_draw_inactive(bool v) {
	debugger_draw_inactive_cached_before_ready = v;
	if (!is_ready || is_tearing_down) {
		return;
	}
	heal_owned_children();
	if (BulletVolleyDebugger2D *debugger = volley_debugger.get()) {
		debugger->set_draw_inactive_shapes(v);
	}
}

// Additional debug methods
int BulletFactory2D::debug_get_total_bullets_amount() {
	return static_cast<int>(all_volleys.size());
}

int BulletFactory2D::debug_get_active_volleys_amount() {
	return (int)std::count_if(all_volleys.begin(), all_volleys.end(), [](BulletVolley2D *b) { return b != nullptr && b->is_active && !b->is_queued_for_deletion(); });
}

int BulletFactory2D::debug_get_bullets_pool_amount() {
	return volley_pool.get_total_amount_pooled();
}

Dictionary BulletFactory2D::debug_get_bullets_pool_info() {
	Dictionary dict;
	const std::map<PoolKey, int> pool_info = volley_pool.get_pool_info();

	// Expose internal PoolKey as Godot Resource keys: Dictionary[VolleyPoolKey2D] = count.
	// One Resource per exact bucket (amount + shape), mirroring the real object pool.
	for (const auto &[key, value] : pool_info) {
		Ref<VolleyPoolKey2D> res = VolleyPoolKey2D::from_internal(key);
		dict[Variant(res)] = Variant(value);
	}

	return dict;
}

int BulletFactory2D::debug_get_total_attachments_amount() {
	const Node *container = bullet_attachments_container.get();
	if (container == nullptr) {
		return 0;
	}
	return container->get_child_count();
}

int BulletFactory2D::debug_get_active_attachments_amount() {
	int count_active_attachments = 0;

	int volley_amount = static_cast<int>(all_volleys.size());
	for (int i = 0; i < volley_amount; ++i) {
		BulletVolley2D *bullets = all_volleys[i];

		if (bullets != nullptr && bullets->is_active && !bullets->is_queued_for_deletion()) {
			count_active_attachments += bullets->get_amount_active_attachments();
		}
	}

	return count_active_attachments;
}

int BulletFactory2D::debug_get_attachments_pool_amount() {
	return bullet_attachments_pool.get_total_amount_pooled();
}

int BulletFactory2D::count_active_bullets_owned_by(uint64_t owner_spawner_id) const {
	int total = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		// Queued-for-deletion volleys are still is_active until the flush:
		// counting them would hold the budget fuse shut for one frame on a
		// corpse (fail-safe direction, but a corpse all the same).
		if (volley != nullptr && volley->is_active && !volley->is_queued_for_deletion() && volley->owner_spawner_id == owner_spawner_id) {
			total += volley->active_bullets_counter;
		}
	}
	return total;
}

Array BulletFactory2D::get_active_volleys_owned_by(uint64_t owner_spawner_id) const {
	Array out;
	for (BulletVolley2D *volley : all_volleys) {
		if (volley != nullptr && volley->is_active && !volley->is_queued_for_deletion() && volley->owner_spawner_id == owner_spawner_id) {
			out.push_back(volley);
		}
	}
	return out;
}

bool BulletFactory2D::volley_listed(const BulletVolley2D *volley, bool include_parked) {
	if (volley == nullptr || volley->is_pooled_in_pool || volley->is_queued_for_deletion()) {
		return false;
	}
	return volley->is_active || (include_parked && !volley->life_released);
}

bool BulletFactory2D::listing_owner_id(const Variant &spawner, const char *fn, uint64_t &r_id) {
	r_id = 0;
	if (spawner.get_type() == Variant::NIL) {
		return true;
	}
	const PatternSpawner2D *owner = live_object2d<PatternSpawner2D>(spawner);
	if (owner == nullptr) {
		UtilityFunctions::push_error(String(fn) + ": spawner must be a PatternSpawner2D or null (a freed object is neither), listing nothing.");
		return false;
	}
	r_id = owner->get_instance_id();
	return true;
}

TypedArray<BulletVolley2D> BulletFactory2D::get_active_volleys(bool include_parked) const {
	TypedArray<BulletVolley2D> out;
	for (BulletVolley2D *volley : all_volleys) {
		if (volley_listed(volley, include_parked)) {
			out.push_back(volley);
		}
	}
	return out;
}

TypedArray<BulletVolley2D> BulletFactory2D::get_volleys_owned_by(const Variant &spawner, bool include_parked) const {
	TypedArray<BulletVolley2D> out;
	uint64_t owner_id = 0;
	if (!listing_owner_id(spawner, "get_volleys_owned_by", owner_id)) {
		return out;
	}
	for (BulletVolley2D *volley : all_volleys) {
		if (volley_listed(volley, include_parked) && volley->owner_spawner_id == owner_id) {
			out.push_back(volley);
		}
	}
	return out;
}

void BulletFactory2D::collect_volleys_owned_by(uint64_t owner_spawner_id, std::vector<BulletVolley2D *> &r_volleys) const {
	r_volleys.clear();
	if (owner_spawner_id == 0) {
		return;
	}
	for (BulletVolley2D *volley : all_volleys) {
		if (volley != nullptr && volley->owner_spawner_id == owner_spawner_id && !volley->is_pooled_in_pool) {
			r_volleys.push_back(volley);
		}
	}
}

int BulletFactory2D::count_active_volleys_owned_by(uint64_t owner_spawner_id) const {
	int total = 0;
	for (const BulletVolley2D *volley : all_volleys) {
		if (volley != nullptr && volley->is_active && !volley->is_queued_for_deletion() && volley->owner_spawner_id == owner_spawner_id) {
			++total;
		}
	}
	return total;
}

Dictionary BulletFactory2D::debug_get_attachments_pool_info() {
	std::map<uint32_t, int> pool_info = bullet_attachments_pool.get_pool_info();

	Dictionary dict;
	for (const auto &[key, value] : pool_info) {
		String label = bullet_attachments_pool.get_key_label(key);
		dict[label.is_empty() ? Variant(key) : Variant(label)] = Variant(value);
	}

	return dict;
}

bool BulletFactory2D::debug_advance_time(double delta) {
	if (!Math::is_finite(delta) || delta < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D::debug_advance_time: delta must be finite and >= 0, nothing advanced.");
		return false;
	}
	if (!is_ready || is_tearing_down || !is_inside_tree()) {
		// Not set up yet, out of the tree (a spawn there is refused too), or
		// inside its own teardown (an attachment callback
		// of a dying volley): a sweep would tick volleys being destroyed.
		UtilityFunctions::push_error("BulletFactory2D::debug_advance_time: the factory is not in the scene tree or is being freed, nothing advanced.");
		return false;
	}
	if (is_queued_for_deletion()) {
		UtilityFunctions::push_error("BulletFactory2D::debug_advance_time: the factory is queued for deletion, nothing advanced.");
		return false;
	}
	if (is_iterating_bullets || sweep_running) {
		UtilityFunctions::push_error("BulletFactory2D::debug_advance_time: called from inside a factory tick, nothing advanced.");
		return false;
	}
	if (!is_factory_processing_bullets) {
		return false; // paused: the engine loop would not step either
	}
	native_physics_process(delta);
	return true;
}

} // namespace BlastBullets2D
