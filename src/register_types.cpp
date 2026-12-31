#include "core/warn_once2d.hpp"
#include <gdextension_interface.h>
#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/os.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/godot.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

// Shared
#include "actor/bullet_actor2d.hpp"
#include "actor/bullet_health_bar.hpp"
#include "actor/bullet_player2d.hpp"
#include "actor/bullet_wave2d.hpp"
#include "attachments/bullet_attachment2d.hpp"
#include "bullet_spawner/laser_spawner2d.hpp"
#include "combat/bullet_explosion2d.hpp"
#include "combat/bullet_hurtbox2d.hpp"
#include "combat/bullet_status2d.hpp"
#include "core/cached_string_names2d.hpp"
#include "core/main_thread2d.hpp"
#include "data/bullet_curves_data2d.hpp"
#include "data/bullet_emitter_data2d.hpp"
#include "data/bullet_flock2d.hpp"
#include "data/bullet_modifiers2d.hpp"
#include "data/bullet_pickup_data2d.hpp"
#include "data/bullet_rotation_data2d.hpp"
#include "data/bullet_sound_data2d.hpp"
#include "data/bullet_speed_data2d.hpp"
#include "data/bullet_split_data2d.hpp"
#include "data/bullet_split_stage2d.hpp"
#include "data/bullet_wobble_data2d.hpp"
#include "data/effect_layer_data2d.hpp"
#include "data/graze_zone2d.hpp"
#include "data/laser_data2d.hpp"
#include "data/laser_effect_data2d.hpp"
#include "data/laser_lightning2d.hpp"
#include "data/laser_modifiers2d.hpp"
#include "data/laser_sound_data2d.hpp"
#include "data/laser_sprite_look2d.hpp"
#include "escort/bullet_escort2d.hpp"
#include "formation/bullet_formation2d.hpp"
#include "laser/laser_volley2d.hpp"
#include "look/bullet_look2d.hpp"
#include "look/laser_body_look2d.hpp"
#include "look/look_library2d.hpp"
#include "pooling/volley_pool_key2d.hpp"
#include "targets/bullet_targets2d.hpp"
#include "turret/bullet_turret2d.hpp"
#include "zone/bullet_zone2d.hpp"

// Factory
#include "factory/bullet_factory2d.hpp"

// Debugger
#include "debugger/bullet_volley_debugger2d.hpp"
#include "debugger/laser_debug_layer2d.hpp"

// Spawn data classes
#include "data/bullet_volley_data2d.hpp"

// Bullets classes
#include "bullet_volley/bullet_volley2d.hpp"

// Bullet Spawner
#include "bullet_spawner/bullet_spawner2d.hpp"
#include "patterns/bullet_patterns2d.hpp"

using namespace godot;
using namespace BlastBullets2D;

// ---------------------------------------------------------------------------
// LOAD CHECK: do not delete. CI and `python3 tools/load_check.py` use it to prove
// that Godot loads this plugin and can call into it on every platform (desktop,
// web, Android, iOS) and in exported games (the Godot++ template's load check).
//
// - In CI (GITHUB_ACTIONS=true) or with the `-- --godotpp-load-check` command
//   line argument, loading the plugin prints "Plugin successfully loaded on ...".
// - Any script can call it at runtime:
//       Engine.get_singleton("PluginLoadCheck_blastbullets2d").report()
//   which prints the same line and returns it (tools/runtime_check/main.gd).
//
// It is an internal class: never shown in the editor or the class reference, and
// it costs nothing unless called.
// ---------------------------------------------------------------------------
class PluginLoadCheck_blastbullets2d : public Object {
	GDCLASS(PluginLoadCheck_blastbullets2d, Object)

protected:
	static void _bind_methods() {
		ClassDB::bind_method(D_METHOD("report"), &PluginLoadCheck_blastbullets2d::report);
	}

public:
	// "Plugin successfully loaded on Linux (Ubuntu 24.04 LTS), x86_64, Godot 4.7.2-stable (official): blastbullets2d"
	String report() const {
		OS *os = OS::get_singleton();
		Engine *engine = Engine::get_singleton();
		const Dictionary godot_version = engine->get_version_info();
		String os_version = os->get_version_alias();
		if (os_version.is_empty()) {
			os_version = os->get_version();
		}
		const String details = (os->get_distribution_name() + " " + os_version).strip_edges();
		const String system = details.is_empty() ? os->get_name() : vformat("%s (%s)", os->get_name(), details);
		const String plugin = String(get_class_static()).trim_prefix("PluginLoadCheck_");
		const String line = vformat("Plugin successfully loaded on %s, %s, Godot %s: %s", system,
				engine->get_architecture_name(), godot_version.get("string", "?"), plugin);
		UtilityFunctions::print(line);
		return line;
	}
};

static PluginLoadCheck_blastbullets2d *load_check = nullptr;

static bool load_check_requested() {
	OS *os = OS::get_singleton();
	return os->get_environment("GITHUB_ACTIONS") == "true" ||
			os->get_cmdline_user_args().has("--godotpp-load-check");
}

void initialize_blast_bullets_2d_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	main_thread_id2d = std::this_thread::get_id();

	// REGISTRATION POLICY - read before changing anything here.
	//
	// Every class below stays GDREGISTER_CLASS on purpose, even the purely
	// runtime-created ones. Per the official docs, GDREGISTER_RUNTIME_CLASS means
	// "only available at runtime (but not in the editor)": the editor then
	// creates mere placeholders instead of real instances (no properties, failed
	// casts, broken scene restore for any .tscn containing such nodes).
	//
	// Editor behavior is therefore NEVER controlled through registration. Code
	// that must not run in the editor (shoot timers, physics setup, processing)
	// is guarded with Engine::is_editor_hint() at the call site - see
	// BulletFactory2D::native_ready() and PatternSpawner2D::native_ready()/native_process().
	// Do not "fix" editor log spam by switching macros; fix (or add) the guard.

	// Shared
	GDREGISTER_CLASS(BulletRotationData2D)
	GDREGISTER_CLASS(EffectLayerData2D)
	GDREGISTER_CLASS(BulletSpeedData2D)
	GDREGISTER_CLASS(BulletCurvesData2D)
	GDREGISTER_CLASS(BulletWobbleData2D)
	GDREGISTER_CLASS(GrazeZone2D)
	GDREGISTER_CLASS(BulletFlock2D)
	GDREGISTER_CLASS(BulletClash2D)
	GDREGISTER_CLASS(BulletSplitStage2D)
	GDREGISTER_CLASS(BulletSplitData2D)
	GDREGISTER_CLASS(BulletEmitterData2D)
	GDREGISTER_CLASS(BulletEscort2D)
	GDREGISTER_CLASS(BulletModifiers2D)
	GDREGISTER_CLASS(BulletTargets2D)
	GDREGISTER_CLASS(LaserLightning2D)
	GDREGISTER_CLASS(LaserBodyLook2D)
	GDREGISTER_CLASS(LaserSpriteLook2D)
	GDREGISTER_CLASS(LaserEffectData2D)
	GDREGISTER_CLASS(LaserData2D)
	GDREGISTER_CLASS(LaserModifiers2D)
	GDREGISTER_CLASS(LaserVolley2D)
	GDREGISTER_CLASS(BulletSoundData2D)
	GDREGISTER_CLASS(LaserSoundData2D)
	GDREGISTER_ABSTRACT_CLASS(LookLayer2D)
	GDREGISTER_CLASS(LookBody2D)
	GDREGISTER_CLASS(LookTail2D)
	GDREGISTER_CLASS(LookParticles2D)
	GDREGISTER_CLASS(LookSatellites2D)
	GDREGISTER_CLASS(LookBurst2D)
	GDREGISTER_CLASS(BulletLook2D)
	GDREGISTER_CLASS(BulletStatus2D)
	GDREGISTER_CLASS(BulletExplosion2D)
	GDREGISTER_CLASS(BulletPickupData2D)
	GDREGISTER_CLASS(VolleyPoolKey2D)
	GDREGISTER_CLASS(BulletAttachment2D)

	// Factory
	// Static-only pattern library: abstract (BulletPatterns2D.new() is refused),
	// its static methods and enums are what GDScript uses.
	GDREGISTER_ABSTRACT_CLASS(BulletPatterns2D)
	GDREGISTER_CLASS(BulletFactory2D)
	GDREGISTER_CLASS(BulletHurtbox2D)
	GDREGISTER_ABSTRACT_CLASS(BulletCharacter2D)
	GDREGISTER_CLASS(ActorState2D)
	GDREGISTER_CLASS(BulletActor2D)
	GDREGISTER_CLASS(BulletPlayer2D)
	GDREGISTER_CLASS(BulletWave2D)
	GDREGISTER_CLASS(BulletHealthBar)
	GDREGISTER_CLASS(BulletFormation2D)
	GDREGISTER_CLASS(BulletZone2D)
	GDREGISTER_CLASS(BulletTurret2D)

	// Debugger
	GDREGISTER_CLASS(BulletVolleyDebugger2D)

	// Spawn data classes
	GDREGISTER_CLASS(BulletVolleyData2D)

	// Bullets classes
	// GDREGISTER_CLASS (not RUNTIME): runtime classes are not creatable in the editor,
	// which would break restoring any scene that contains these nodes.
	GDREGISTER_CLASS(BulletVolley2D)

	// Bullet Spawner
	GDREGISTER_ABSTRACT_CLASS(PatternSpawner2D)
	GDREGISTER_CLASS(BulletSpawner2D)
	GDREGISTER_CLASS(LaserSpawner2D)

	CachedStringNames2D::create();
	WarnOnce2D::create();
	BulletPatterns2D::register_project_settings();

	// The load check (see above): keep it.
	GDREGISTER_INTERNAL_CLASS(PluginLoadCheck_blastbullets2d)
	load_check = memnew(PluginLoadCheck_blastbullets2d);
	Engine::get_singleton()->register_singleton(PluginLoadCheck_blastbullets2d::get_class_static(), load_check);
	if (load_check_requested()) {
		load_check->report();
	}
}

void uninitialize_blast_bullets_2d_module(ModuleInitializationLevel p_level) {
	if (p_level != MODULE_INITIALIZATION_LEVEL_SCENE) {
		return;
	}
	if (load_check != nullptr) {
		Engine::get_singleton()->unregister_singleton(PluginLoadCheck_blastbullets2d::get_class_static());
		memdelete(load_check);
		load_check = nullptr;
	}
	LookLibrary2D::forget();
	CachedStringNames2D::destroy();
	WarnOnce2D::destroy();
}

extern "C" {
// Initialization.
GDExtensionBool GDE_EXPORT blastbullets2d_init(GDExtensionInterfaceGetProcAddress p_get_proc_address, GDExtensionClassLibraryPtr p_library, GDExtensionInitialization *r_initialization) {
	GDExtensionBinding::InitObject init_obj(p_get_proc_address, p_library, r_initialization);

	init_obj.register_initializer(initialize_blast_bullets_2d_module);
	init_obj.register_terminator(uninitialize_blast_bullets_2d_module);
	init_obj.set_minimum_library_initialization_level(MODULE_INITIALIZATION_LEVEL_SCENE);

	return init_obj.init();
}
}
