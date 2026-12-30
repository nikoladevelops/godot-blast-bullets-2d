// Statuses on bullets in flight (BulletStatus2D, src/combat/volley_statuses2d.hpp):
// joining, ending, the tick's status pass (plain data before move_bullets),
// live event dispatch after the move, death explosions on hit/clash kills, and
// the script API on BulletVolley2D.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "combat/bullet_explosion2d.hpp"
#include "combat/combat_queue2d.hpp"
#include "core/cached_string_names2d.hpp"
#include "core/cosmetic_rng2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/live_object2d.hpp"
#include "core/signal_route2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

using namespace godot;

namespace BlastBullets2D {

namespace {

uint64_t find_status_source_id(const StatusStack2D &stack, const Ref<BulletStatus2D> &status) {
	for (const ActiveStatus2D &one : stack.all()) {
		if (one.status == status) {
			return one.source_id;
		}
	}
	return 0;
}

} // namespace

void BulletVolley2D::status_drop_all() {
	if (statuses == nullptr) {
		return;
	}
	// The last Ref of a status resource may run user code: every write comes
	// first, and callers guard the drop.
	const std::unique_ptr<VolleyStatuses2D> dropped = std::move(statuses);
	if (bullet_factory != nullptr && factory_alive()) {
		bullet_factory->status_note_armed(-1);
	}
}

void BulletVolley2D::status_drop_if_empty() {
	if (statuses != nullptr && statuses->is_empty()) {
		status_drop_all();
	}
}

void BulletVolley2D::status_remove_bullet(int bullet_index, std::vector<ActiveStatus2D> *r_deferred_drop) {
	if (statuses == nullptr) {
		return;
	}
	if (bullet_index >= 0 && bullet_index < (int)statuses->pace.size()) {
		statuses->pace[(size_t)bullet_index] = 1.0f;
	}
	std::vector<ActiveStatus2D> taken;
	if (bullet_index >= 0 && bullet_index < (int)statuses->slot.size()) {
		const int k = statuses->slot[(size_t)bullet_index];
		if (k >= 0) {
			statuses->slot[(size_t)bullet_index] = -1;
			taken = statuses->entries[(size_t)k].stack.take_all();
			statuses->entries[(size_t)k].bullet = -1;
			--statuses->live_entries;
		}
	}
	if (statuses->is_empty()) {
		status_drop_all();
	} else if (statuses->entries.size() > 64 && (size_t)statuses->live_entries * 2 < statuses->entries.size()) {
		statuses->compact();
	}
	if (taken.empty()) {
		return;
	}
	if (r_deferred_drop != nullptr) {
		r_deferred_drop->insert(r_deferred_drop->end(), std::make_move_iterator(taken.begin()), std::make_move_iterator(taken.end()));
	} else {
		guarded_user_call2d(this, emit_guard, [&]() { taken.clear(); });
	}
}

void BulletVolley2D::status_collect_death_explosions(int bullet_index, const Transform2D &pose, std::vector<ExplosionCall2D> &r_out) const {
	if (statuses == nullptr || !pose.get_origin().is_finite()) {
		return;
	}
	const BulletStatusEntry2D *entry = statuses->find(bullet_index);
	if (entry == nullptr) {
		return;
	}
	const uint32_t mask = (uint32_t)get_collision_mask();
	for (const ActiveStatus2D &one : entry->stack.all()) {
		const Ref<BulletExplosion2D> explosion = one.status->read().death_explosion;
		if (one.is_over || explosion.is_null()) {
			continue;
		}
		const bool seen = std::any_of(r_out.begin(), r_out.end(), [&](const ExplosionCall2D &c) { return c.explosion == explosion; });
		if (seen) {
			continue;
		}
		ExplosionCall2D call;
		call.explosion = explosion;
		call.position = pose.get_origin();
		call.rotation = pose.get_rotation();
		call.gun_mask = gun_mask >= 0;
		call.collision_mask = mask;
		call.source_id = one.source_id != 0 ? one.source_id : owner_spawner_id;
		call.custom_data = explosion->custom_data_or(custom_data_of(bullet_index));
		r_out.push_back(call);
	}
}

void BulletVolley2D::status_fire_explosions(BulletFactory2D *factory, const std::shared_ptr<bool> &life, std::vector<ExplosionCall2D> &calls) {
	if (calls.empty()) {
		return;
	}
	if (factory == nullptr || life == nullptr || !*life) {
		calls.clear();
		return;
	}
	for (const ExplosionCall2D &call : calls) {
		if (!*life || factory->is_queued_for_deletion()) {
			break;
		}
		factory->set_off(call);
	}
	if (*life) {
		guarded_user_call2d(factory, factory->emit_guard, [&]() { calls.clear(); });
	} else {
		calls.clear();
	}
}

Vector2 BulletVolley2D::status_bullet_size(int bullet_index) const {
	if (bullet_index < 0 || bullet_index >= (int)all_cached_instance_transforms.size()) {
		return Vector2(16.0f, 16.0f);
	}
	const Transform2D &pose = all_cached_instance_transforms[(size_t)bullet_index];
	const real_t sx = pose.columns[0].length();
	const real_t sy = pose.columns[1].length();
	if (texture_size.x > (real_t)0.0 && texture_size.y > (real_t)0.0) {
		const Vector2 size(texture_size.x * sx, texture_size.y * sy);
		if (size.is_finite() && size.x > (real_t)0.0 && size.y > (real_t)0.0) {
			return size;
		}
	}
	const real_t diameter = clash_bullet_radius(bullet_index) * (real_t)2.0;
	if (Math::is_finite(diameter) && diameter > (real_t)0.0) {
		return Vector2(diameter, diameter);
	}
	return Vector2(16.0f, 16.0f);
}

void BulletVolley2D::status_emit_signal(const StringName &signal, int bullet_index, const Ref<BulletStatus2D> &status) {
	Object *emitter = resolve_signal_emitter();
	if (emitter == nullptr) {
		return; // a silent orphan
	}
	emitter = route_owned_signal2d(emitter, routing_factory(), signal);
	note_user_code();
	emit_on2d(emitter, signal, this, bullet_index, status);
}

double BulletVolley2D::status_fire_rate_for(int bullet_index) const {
	if (statuses == nullptr) {
		return 1.0;
	}
	const BulletStatusEntry2D *entry = statuses->find(bullet_index);
	return entry == nullptr ? 1.0 : entry->stack.fire_rate_scale();
}

bool BulletVolley2D::status_give_bullet(int bullet_index, const Ref<BulletStatus2D> &status, double duration_sec, double strength, uint64_t source_id) {
	if (is_pooled_in_pool || bullet_index < 0 || bullet_index >= amount_bullets || !all_bullets_enabled_set.contains(bullet_index) || status.is_null()) {
		return false;
	}
	if (statuses == nullptr) {
		statuses.reset(new VolleyStatuses2D());
		statuses->slot.assign((size_t)amount_bullets, -1);
		statuses->pace.assign((size_t)amount_bullets, 1.0f);
		if (bullet_factory != nullptr && factory_alive()) {
			bullet_factory->status_note_armed(1);
		}
	}
	BulletStatusEntry2D *entry = statuses->find(bullet_index);
	if (entry == nullptr) {
		BulletStatusEntry2D made;
		made.bullet = bullet_index;
		made.epoch = collision_epoch_for_bullet(bullet_index);
		statuses->slot[(size_t)bullet_index] = (int)statuses->entries.size();
		statuses->entries.push_back(std::move(made));
		++statuses->live_entries;
		entry = &statuses->entries.back();
	}
	std::vector<Ref<BulletStatus2D>> ended;
	Ref<BulletStatus2D> replaced;
	const float seed = (float)CosmeticRng2D::randf();
	const bool started = entry->stack.add(status, duration_sec, strength, source_id, seed, ended, replaced, false) == StatusStack2D::Added::STARTED;
	const uint64_t started_token = started ? entry->stack.all().back().token : 0;
	statuses->pace[(size_t)bullet_index] = (float)entry->stack.speed_scale();
	entry->pace_serial = entry->serial_sum();

	const uint64_t self_id = get_instance_id();
	const uint64_t epoch = entry->epoch;
	const CachedStringNames2D &names = CachedStringNames2D::get();
	GuardedScope2D drop_guard(this, emit_guard);
	for (const Ref<BulletStatus2D> &gone : ended) {
		if (!all_bullets_enabled_set.contains(bullet_index) || collision_epoch_for_bullet(bullet_index) != epoch) {
			break;
		}
		status_emit_signal(names.bullet_status_ended, bullet_index, gone);
		if (!survived_user_code(self_id) || is_queued_for_deletion()) {
			ended.clear();
			replaced.unref();
			return true;
		}
	}
	if (started && all_bullets_enabled_set.contains(bullet_index) && collision_epoch_for_bullet(bullet_index) == epoch && statuses != nullptr) {
		BulletStatusEntry2D *cur = statuses->find(bullet_index);
		if (cur != nullptr && cur->stack.mark_announced(started_token)) {
			status_emit_signal(names.bullet_status_started, bullet_index, status);
		}
	}
	ended.clear();
	replaced.unref();
	return true;
}

// Plain data, runs right before move_bullets: no user code, no last Ref drop.
// Pace is refreshed BEFORE advancing so this tick moves at the pace active
// during [t - delta, t] (sync_status_paces updates pace after move_bullets).
void BulletVolley2D::advance_statuses(double delta) {
	if (statuses == nullptr) {
		return;
	}
	size_t write = 0;
	for (size_t read = 0; read < statuses->entries.size(); ++read) {
		BulletStatusEntry2D &entry = statuses->entries[read];
		if (entry.bullet < 0) {
			continue; // removed tombstone
		}
		if (!all_bullets_enabled_set.contains(entry.bullet)) {
			if (write != read) {
				statuses->entries[write] = std::move(entry);
			}
			statuses->slot[(size_t)statuses->entries[write].bullet] = (int)write;
			++write;
			continue;
		}
		statuses->pace[(size_t)entry.bullet] = (float)entry.stack.speed_scale();
		entry.pace_serial = entry.serial_sum();
		if (delta > 0.0) {
			StatusStack2D::Tick tick;
			entry.stack.advance(delta, tick);
			for (Ref<LookBurst2D> &burst : tick.thrown) {
				statuses->bursts.push_back({ entry.bullet, entry.epoch, std::move(burst) });
			}
			for (Ref<BulletStatus2D> &done : tick.ended) {
				const uint64_t source_id = find_status_source_id(entry.stack, done);
				statuses->ended.push_back({ entry.bullet, entry.epoch, std::move(done), source_id });
			}
			for (Ref<BulletStatus2D> &gone : tick.gone) {
				statuses->dropped.push_back(std::move(gone));
			}
			if (entry.stack.is_empty()) {
				statuses->slot[(size_t)entry.bullet] = -1;
				statuses->pace[(size_t)entry.bullet] = 1.0f;
				--statuses->live_entries;
				continue;
			}
		}
		if (write != read) {
			statuses->entries[write] = std::move(entry);
		}
		statuses->slot[(size_t)statuses->entries[write].bullet] = (int)write;
		++write;
	}
	statuses->entries.resize(write);
	statuses->live_entries = (int)write;
}

// Plain data, runs right after move_bullets: every signal handler and invariant
// check sees the pace that matches the current stacks.
void BulletVolley2D::sync_status_paces() {
	if (statuses == nullptr) {
		return;
	}
	for (BulletStatusEntry2D &entry : statuses->entries) {
		if (entry.bullet >= 0 && entry.bullet < (int)statuses->pace.size()) {
			statuses->pace[(size_t)entry.bullet] = (float)entry.stack.speed_scale();
			entry.pace_serial = entry.serial_sum();
		}
	}
}

bool BulletVolley2D::dispatch_status_events() {
	if (statuses == nullptr) {
		return true;
	}
	const uint64_t self_id = get_instance_id();
	std::vector<BulletStatusBurst2D> bursts;
	std::vector<BulletStatusEndEvent2D> ended;
	std::vector<Ref<BulletStatus2D>> dropped;
	bursts.swap(statuses->bursts);
	ended.swap(statuses->ended);
	dropped.swap(statuses->dropped);

	const CachedStringNames2D &names = CachedStringNames2D::get();
	auto still_same = [this](int bullet, uint64_t epoch) {
		return bullet >= 0 && bullet < amount_bullets && all_bullets_enabled_set.contains(bullet) && collision_epoch_for_bullet(bullet) == epoch;
	};
	auto finish_drops = [&]() {
		if (!user_code_freed2d(this, self_id)) {
			guarded_user_call2d(this, emit_guard, [&]() {
				bursts.clear();
				ended.clear();
				dropped.clear();
				status_drop_if_empty();
			});
		} else {
			bursts.clear();
			ended.clear();
			dropped.clear();
		}
	};

	// 1. Bursts of running statuses, at the bullet, in its size.
	for (const BulletStatusBurst2D &b : bursts) {
		if (!still_same(b.bullet, b.epoch) || b.burst.is_null() || bullet_factory == nullptr || !factory_alive()) {
			continue;
		}
		const Vector2 at = all_cached_instance_transforms[(size_t)b.bullet].columns[2];
		if (!at.is_finite()) {
			continue;
		}
		note_user_code();
		bullet_factory->throw_burst(b.burst, Transform2D(0.0, at), status_bullet_size(b.bullet), Vector2(), Color(1, 1, 1), get_z_index(), y_sort_offset);
		if (!survived_user_code(self_id)) {
			finish_drops();
			return false;
		}
		if (is_queued_for_deletion()) {
			finish_drops();
			return true;
		}
	}

	// 2. Timed-out statuses: signal, then end_explosion, then bullet_end
	// (decided from the state after the signal handler).
	for (const BulletStatusEndEvent2D &ev : ended) {
		if (!still_same(ev.bullet, ev.epoch) || ev.status.is_null()) {
			continue;
		}
		status_emit_signal(names.bullet_status_ended, ev.bullet, ev.status);
		if (!survived_user_code(self_id)) {
			finish_drops();
			return false;
		}
		if (is_queued_for_deletion()) {
			finish_drops();
			return true;
		}
		if (!still_same(ev.bullet, ev.epoch)) {
			continue; // handler took the bullet out, or gave it a new life
		}
		if (statuses != nullptr) {
			const BulletStatusEntry2D *cur = statuses->find(ev.bullet);
			if (cur != nullptr && cur->stack.find(**ev.status) != nullptr) {
				continue; // handler gave the same status again: vetoes end_explosion and bullet_end
			}
		}
		const BulletStatus2D::Settings &s = ev.status->read();
		if (s.end_explosion.is_valid() && bullet_factory != nullptr && factory_alive() && ev.bullet < (int)all_cached_instance_transforms.size()) {
			const Transform2D pose = all_cached_instance_transforms[(size_t)ev.bullet];
			if (pose.get_origin().is_finite()) {
				ExplosionCall2D call;
				call.explosion = s.end_explosion;
				call.position = pose.get_origin();
				call.rotation = pose.get_rotation();
				call.gun_mask = gun_mask >= 0;
				call.collision_mask = (uint32_t)get_collision_mask();
				call.source_id = ev.source_id != 0 ? ev.source_id : owner_spawner_id;
				call.custom_data = s.end_explosion->custom_data_or(custom_data_of(ev.bullet));
				note_user_code();
				bullet_factory->set_off(call);
				if (!survived_user_code(self_id)) {
					finish_drops();
					return false;
				}
				if (is_queued_for_deletion()) {
					finish_drops();
					return true;
				}
				if (!still_same(ev.bullet, ev.epoch)) {
					continue;
				}
			}
		}
		if (s.bullet_end == BulletStatus2D::BULLET_END_DESTROY) {
			const std::vector<int> one = { ev.bullet };
			const std::vector<uint64_t> epochs = { ev.epoch };
			disable_bullets_bulk(one, EFFECT_ON_CLEAR, &epochs, SPLIT_CAUSE_CLEAR, false, "status");
			if (!survived_user_code(self_id)) {
				finish_drops();
				return false;
			}
			if (is_queued_for_deletion()) {
				finish_drops();
				return true;
			}
		} else if (s.bullet_end == BulletStatus2D::BULLET_END_SPLIT && s.bullet_split.is_valid()) {
			status_split_bullet(ev.bullet, s.bullet_split);
			if (!survived_user_code(self_id)) {
				finish_drops();
				return false;
			}
			if (is_queued_for_deletion()) {
				finish_drops();
				return true;
			}
		}
	}

	finish_drops();
	return !user_code_freed2d(this, self_id) && factory_alive();
}

// ---- Script API --------------------------------------------------------------------

bool BulletVolley2D::bullet_add_status(int bullet_index, const Ref<BulletStatus2D> &status, double duration_sec, double strength, const Variant &source) {
	if (reject_pooled_handle("bullet_add_status") || !validate_bullet_index(bullet_index, "bullet_add_status")) {
		return false;
	}
	if (status.is_null()) {
		UtilityFunctions::push_error("BulletVolley2D.bullet_add_status: status is null, nothing changed.");
		return false;
	}
	if (!is_finite_real2d(duration_sec) || !is_finite_real2d(strength) || strength < 0.0) {
		UtilityFunctions::push_error("BulletVolley2D.bullet_add_status: duration_sec and strength must be finite, strength >= 0, nothing changed.");
		return false;
	}
	Object *by = nullptr;
	if (!live_argument2d<Object>(source, "BulletVolley2D.bullet_add_status", "source", "Object", by)) {
		return false;
	}
	return status_give_bullet(bullet_index, status, duration_sec, strength, by != nullptr ? (uint64_t)by->get_instance_id() : 0);
}

int BulletVolley2D::all_bullets_add_status(const Ref<BulletStatus2D> &status, double duration_sec, double strength, const Variant &source, int bullet_index_start, int bullet_index_end_inclusive) {
	if (reject_pooled_handle("all_bullets_add_status") || !ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_add_status")) {
		return 0;
	}
	if (status.is_null()) {
		UtilityFunctions::push_error("BulletVolley2D.all_bullets_add_status: status is null, nothing changed.");
		return 0;
	}
	if (!is_finite_real2d(duration_sec) || !is_finite_real2d(strength) || strength < 0.0) {
		UtilityFunctions::push_error("BulletVolley2D.all_bullets_add_status: duration_sec and strength must be finite, strength >= 0, nothing changed.");
		return 0;
	}
	Object *by = nullptr;
	if (!live_argument2d<Object>(source, "BulletVolley2D.all_bullets_add_status", "source", "Object", by)) {
		return 0;
	}
	const uint64_t source_id = by != nullptr ? (uint64_t)by->get_instance_id() : 0;
	const uint64_t self_id = get_instance_id();
	int given = 0;
	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		if (!all_bullets_enabled_set.contains(i)) {
			continue;
		}
		if (status_give_bullet(i, status, duration_sec, strength, source_id)) {
			++given;
		}
		if (!survived_user_code(self_id) || is_queued_for_deletion() || is_pooled_in_pool) {
			break;
		}
	}
	return given;
}

bool BulletVolley2D::bullet_clear_status(int bullet_index, const StringName &status_name) {
	if (reject_pooled_handle("bullet_clear_status") || !validate_bullet_index(bullet_index, "bullet_clear_status")) {
		return false;
	}
	if (statuses == nullptr) {
		return false;
	}
	BulletStatusEntry2D *entry = statuses->find(bullet_index);
	if (entry == nullptr) {
		return false;
	}
	std::vector<Ref<BulletStatus2D>> ended;
	const bool cleared = entry->stack.end([&](const BulletStatus2D &s) { return status_name.is_empty() || s.read().status_name == status_name; }, ended);
	if (!cleared) {
		return false;
	}
	statuses->pace[(size_t)bullet_index] = (float)entry->stack.speed_scale();
	entry->pace_serial = entry->serial_sum();

	const uint64_t self_id = get_instance_id();
	const uint64_t epoch = entry->epoch;
	const CachedStringNames2D &names = CachedStringNames2D::get();
	GuardedScope2D drop_guard(this, emit_guard);
	for (const Ref<BulletStatus2D> &gone : ended) {
		if (!all_bullets_enabled_set.contains(bullet_index) || collision_epoch_for_bullet(bullet_index) != epoch) {
			break;
		}
		status_emit_signal(names.bullet_status_ended, bullet_index, gone);
		if (!survived_user_code(self_id) || is_queued_for_deletion()) {
			break;
		}
	}
	ended.clear();
	return true;
}

bool BulletVolley2D::bullet_has_status(int bullet_index, const StringName &status_name) const {
	if (!validate_bullet_index(bullet_index, "bullet_has_status") || is_pooled_in_pool || statuses == nullptr) {
		return false;
	}
	const BulletStatusEntry2D *entry = statuses->find(bullet_index);
	return entry != nullptr && entry->stack.find(status_name) != nullptr;
}

TypedArray<BulletStatus2D> BulletVolley2D::bullet_get_statuses(int bullet_index) const {
	TypedArray<BulletStatus2D> all;
	if (!validate_bullet_index(bullet_index, "bullet_get_statuses") || is_pooled_in_pool || statuses == nullptr) {
		return all;
	}
	const BulletStatusEntry2D *entry = statuses->find(bullet_index);
	if (entry != nullptr) {
		for (const ActiveStatus2D &one : entry->stack.all()) {
			if (!one.is_over) {
				all.push_back(one.status);
			}
		}
	}
	return all;
}

double BulletVolley2D::bullet_get_status_time_left(int bullet_index, const StringName &status_name) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_status_time_left") || is_pooled_in_pool || statuses == nullptr) {
		return 0.0;
	}
	const BulletStatusEntry2D *entry = statuses->find(bullet_index);
	const ActiveStatus2D *one = entry != nullptr ? entry->stack.find(status_name) : nullptr;
	return one == nullptr ? 0.0 : (one->ends() ? one->lasts_sec - one->age_sec : -1.0);
}

int BulletVolley2D::bullet_get_status_stacks(int bullet_index, const StringName &status_name) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_status_stacks") || is_pooled_in_pool || statuses == nullptr) {
		return 0;
	}
	const BulletStatusEntry2D *entry = statuses->find(bullet_index);
	const ActiveStatus2D *one = entry != nullptr ? entry->stack.find(status_name) : nullptr;
	return one == nullptr ? 0 : one->stacks;
}

double BulletVolley2D::bullet_get_status_speed_scale(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_status_speed_scale") || is_pooled_in_pool || statuses == nullptr) {
		return 1.0;
	}
	const BulletStatusEntry2D *entry = statuses->find(bullet_index);
	return entry == nullptr ? 1.0 : entry->stack.speed_scale();
}

} // namespace BlastBullets2D
