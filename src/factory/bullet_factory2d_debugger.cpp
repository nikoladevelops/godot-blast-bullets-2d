// The factory's side of the debugger (debugger/bullet_volley_debugger2d.hpp):
// its inspector group, making it anew when a script freed it, and telling it
// what happens to bullets.
#include "factory/bullet_factory2d_internal.hpp"

#include "core/property_table2d.hpp"
#include "debugger/bullet_volley_debugger2d.hpp"
#include "laser/laser_volley2d.hpp"

#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include <cstring>

using namespace godot;

namespace BlastBullets2D {

// ---- Settings ----------------------------------------------------------------------

#define PROPERTY_CLASS BulletFactory2D
#define PROPERTY_FIELD(name) debugger_settings.name
#define PROPERTY_TABLE "debugger/debugger_properties2d.inc"
#include "core/property_table_accessors2d.inc"

void BulletFactory2D::bind_debugger() {
#include "core/property_table_binds2d.inc"
	ClassDB::bind_method(D_METHOD("debug_get_debugger_meshes"), &BulletFactory2D::debug_get_debugger_meshes);
	ClassDB::bind_method(D_METHOD("debug_get_debugger_layers"), &BulletFactory2D::debug_get_debugger_layers);
	ClassDB::bind_method(D_METHOD("debug_get_warm_up_hints"), &BulletFactory2D::debug_get_warm_up_hints);
	ClassDB::bind_method(D_METHOD("debug_follow_bullet", "volley", "bullet_index"), &BulletFactory2D::debug_follow_bullet, DEFVAL(0));
}

#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
#undef PROPERTY_CLASS

BulletVolleyDebugger2D *BulletFactory2D::living_debugger() const {
	return is_ready && !is_tearing_down ? volley_debugger.get() : nullptr;
}

bool BulletFactory2D::get_is_debugger_enabled() const {
	const BulletVolleyDebugger2D *debugger = living_debugger();
	return debugger != nullptr ? debugger->get_is_debugger_enabled() : debugger_wanted;
}

void BulletFactory2D::set_is_debugger_enabled(bool value) {
	debugger_wanted = value;
	if (!is_ready || is_tearing_down) {
		return;
	}
	heal_owned_children();
	if (BulletVolleyDebugger2D *debugger = living_debugger()) {
		debugger->set_is_debugger_enabled(value);
	}
#ifdef DEBUG_ENABLED
	if (value && !debugger_hears_bullets) {
		debugger_note_old_draws();
	}
#endif
	debugger_hears_bullets = value;
	refresh_laser_debug_layer(); // shown, or hidden and emptied, at once
}

void BulletFactory2D::set_debugger_max_providers(int64_t value) {
	const int volleys = (int)CLAMP(value, (int64_t)0, (int64_t)INT32_MAX);
	if (assign_if_changed2d(debugger_settings.debugger_max_providers, volleys)) {
		on_setting_changed(false);
	}
}

void BulletFactory2D::on_setting_changed(bool) {
	if (!is_ready || is_tearing_down) {
		return; // the debugger gets them all when it is made
	}
	heal_owned_children();
	if (BulletVolleyDebugger2D *debugger = living_debugger()) {
		debugger->apply(debugger_settings);
	}
	refresh_laser_debug_layer();
}

// ---- The node ----------------------------------------------------------------------

Node *BulletFactory2D::make_debugger() {
	BulletVolleyDebugger2D *debugger = memnew(BulletVolleyDebugger2D);
	volley_debugger.set(debugger);
	debugger->apply(debugger_settings);
	watch_volley_container(*debugger);
	return debugger;
}

void BulletFactory2D::watch_volley_container(BulletVolleyDebugger2D &debugger) {
	debugger.configure(volley_container.get(), "BulletVolleysDebugger");
	debugger.set_is_debugger_enabled(debugger_wanted);
	debugger_hears_bullets = debugger_wanted;
}

void BulletFactory2D::add_debugger() {
	Node *debugger = make_debugger();
	run_user_code2d([&]() { add_child(debugger); });
}

// ---- What happens to bullets -------------------------------------------------------

void BulletFactory2D::debugger_mark(uint64_t volley_id, int bullet_index, const Hitbox2D &where, BulletMarkKind2D kind, const String &what) {
	if (BulletVolleyDebugger2D *debugger = debugger_hears_bullets ? living_debugger() : nullptr) {
		debugger->mark(volley_id, bullet_index, where, kind, what);
	}
}

void BulletFactory2D::debug_bullet_leaves(const BulletVolley2D &volley, int bullet_index, uint64_t epoch, const char *cause) {
	debug_log_bullet_event("disable", cause, volley.get_instance_id(), volley.get_life_id(), bullet_index, epoch);
	if (!debugger_hears_bullets) {
		return;
	}
	// A hit and a clash left their mark where the two touched.
	static const struct {
		const char *cause;
		const char *what;
	} WORDS[] = {
		{ "lifetime", "expired" },
		{ "despawn", "left the bounds" },
		{ "clear", "cleared" },
		{ "split", "split" },
		{ "split_manual", "split" },
		{ "manual", "disabled" },
		{ "collect", "collected" },
		{ "pickup", "became a pickup" },
		{ "reflect", "reflected" },
		{ "status", "ended by a status" },
	};
	for (const auto &word : WORDS) {
		if (std::strcmp(word.cause, cause) == 0) {
			debugger_mark(volley.get_instance_id(), bullet_index, volley.get_hitbox(bullet_index), BulletMarkKind2D::GONE, word.what);
			return;
		}
	}
}

void BulletFactory2D::debug_follow_bullet(const Variant &volley, int bullet_index) {
	BulletVolley2D *followed = nullptr;
	if (!live_argument2d<BulletVolley2D>(volley, "debug_follow_bullet", "volley", "BulletVolley2D", followed)) {
		return;
	}
	heal_owned_children(); // a script may have freed the debugger
	BulletVolleyDebugger2D *debugger = living_debugger();
	if (followed == nullptr) {
		if (debugger != nullptr) {
			debugger->stop_following();
		}
		return;
	}
	if (bullet_index < 0 || bullet_index >= followed->get_amount_bullets()) {
		UtilityFunctions::push_error(vformat("debug_follow_bullet: bullet_index %d is out of range (0 to %d).", bullet_index, followed->get_amount_bullets() - 1));
		return;
	}
	if (debugger == nullptr || !debugger->get_is_debugger_enabled()) {
		UtilityFunctions::push_error("debug_follow_bullet: the debugger is off, switch is_debugger_enabled on first.");
		return;
	}
	debugger->follow(*followed, bullet_index);
}

// ---- What nobody warmed up ---------------------------------------------------------

#ifdef DEBUG_ENABLED
namespace {

// A shader of its own. Godot's are left out: everything in the game uses them.
uint64_t own_shader_of(const Ref<Material> &material) {
	const ShaderMaterial *painted = Object::cast_to<ShaderMaterial>(material.ptr());
	const Ref<Shader> shader = painted != nullptr ? painted->get_shader() : Ref<Shader>();
	return shader.is_valid() ? (uint64_t)shader->get_instance_id() : 0;
}

// As its user knows it: its name, its preset, its file.
String hint_name_of(const Resource &resource) {
	String name = resource.get_name();
	if (const BulletLook2D *look = Object::cast_to<BulletLook2D>(&resource); look != nullptr && name.is_empty() && look->get_matching_preset() != BulletLook2D::PRESET_CUSTOM) {
		name = BulletLook2D::get_preset_names()[look->get_matching_preset()];
	}
	if (const LaserBodyLook2D *look = Object::cast_to<LaserBodyLook2D>(&resource); look != nullptr && name.is_empty() && look->get_matching_preset() != LaserBodyLook2D::PRESET_CUSTOM) {
		name = LaserBodyLook2D::get_preset_names()[look->get_matching_preset()];
	}
	if (name.is_empty()) {
		name = resource.get_path().get_slice("::", 0).get_file();
	}
	return name.is_empty() ? resource.get_class() : name;
}

} // namespace

void BulletFactory2D::debugger_note_draw(const Ref<Material> &material, DrawnAs2D as, const Resource *named) {
	BulletVolleyDebugger2D *debugger = living_debugger();
	const uint64_t shader = debugger != nullptr && is_inside_tree() && !Engine::get_singleton()->is_editor_hint() ? own_shader_of(material) : 0;
	if (shader != 0 && debugger->is_first_draw(shader, (int)as) && named != nullptr && !draw_warm_up.has_prepared(shader, as)) {
		debugger->warm_up_missing(hint_name_of(*named));
	}
}

void BulletFactory2D::debugger_note_old_draws() {
	BulletVolleyDebugger2D *debugger = living_debugger();
	if (debugger == nullptr) {
		return;
	}
	const auto note = [&](const Ref<Material> &material) {
		if (const uint64_t shader = own_shader_of(material)) {
			for (int way = 0; way < (int)DrawnAs2D::KINDS; ++way) {
				debugger->is_first_draw(shader, way);
			}
		}
	};
	if (looks != nullptr) {
		looks->each_paint([&](const LookPaint2D &paint) { note(paint.material); });
	}
	for (const BulletVolley2D *volley : all_volleys) {
		note(volley->get_material());
		for (const auto &bake : volley->fx_trail_bakes) {
			if (bake.layer.is_valid()) {
				note(bake.layer->material);
			}
		}
	}
	for (const LaserVolley2D *laser : all_lasers) {
		laser->each_material([&](const Ref<Material> &material, DrawnAs2D, const Resource *) { note(material); });
	}
	for (const std::vector<FXOneShotBake> *bakes : { &fx_bakes, &fx_manual_bakes }) {
		for (const FXOneShotBake &bake : *bakes) {
			if (bake.layer.is_valid()) {
				note(bake.layer->material);
			}
		}
	}
}
#endif

PackedStringArray BulletFactory2D::debug_get_warm_up_hints() const {
	const BulletVolleyDebugger2D *debugger = living_debugger();
	return debugger != nullptr ? debugger->get_warm_up_hints() : PackedStringArray();
}

// ---- Tests -------------------------------------------------------------------------

Array BulletFactory2D::debug_get_debugger_meshes() const {
	const BulletVolleyDebugger2D *debugger = living_debugger();
	return debugger != nullptr ? debugger->debug_get_meshes() : Array();
}

Dictionary BulletFactory2D::debug_get_debugger_layers() const {
	const BulletVolleyDebugger2D *debugger = living_debugger();
	return debugger != nullptr ? debugger->debug_get_layers() : Dictionary();
}

} // namespace BlastBullets2D
