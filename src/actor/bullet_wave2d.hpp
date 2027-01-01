#pragma once

#include "core/emit_guard2d.hpp"
#include "core/native_callbacks2d.hpp"
#include "core/node_preview2d.hpp"
#include "core/variant_enum_cast2d.hpp"

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/packed_scene.hpp>
#include <godot_cpp/classes/random_number_generator.hpp>
#include <godot_cpp/variant/callable.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_dictionary.hpp>

#include <cstdint>
#include <deque>
#include <memory>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletFactory2D;
class BulletCharacter2D;
struct WaveLife2D;

// Sends its children: enemies wait out of the tree until their wave begins,
// then they come one after the other, at a place of the wave's choice, again
// and again if it repeats. In the editor they are ordinary children.
class BulletWave2D : public Node2D {
	GDCLASS(BulletWave2D, Node2D)

public:
	// All serialized: never renumber.
	enum Starts : int {
		STARTS_AT_ONCE = 0,
		STARTS_AFTER_PREVIOUS_CLEARED = 1,
		STARTS_AFTER_PREVIOUS_STARTED = 2,
		STARTS_BY_START = 3,
	};
	enum Sends : int {
		SENDS_EVERY_CHILD = 0,
		SENDS_AT_RANDOM = 1,
	};
	enum SpawnPlace : int {
		PLACE_WHERE_THEY_ARE = 0,
		PLACE_RANDOM_IN_RECT = 1,
		PLACE_RING_AROUND_TARGET = 2,
		PLACE_OUTSIDE_THE_SCREEN = 3,
	};
	enum NextRepeat : int {
		NEXT_WHEN_CLEARED = 0,
		NEXT_BY_TIME = 1,
	};

	struct WaveSettings2D {
		int starts = STARTS_AFTER_PREVIOUS_CLEARED;
		double delay_sec = 0.0;
		int sends = SENDS_EVERY_CHILD;
		TypedDictionary<StringName, double> weights; // read at each roll; a name that is missing: 1
		double stagger_sec = 0.0;
		int max_alive = 0;
		int max_per_frame = 20;
		bool reuse_characters = false;
		int max_pooled_characters = 0;
		int spawn_place = PLACE_WHERE_THEY_ARE;
		Rect2 spawn_rect = Rect2(-200, -100, 400, 200);
		StringName target_group;
		NodePath target_path;
		double ring_radius = 300.0;
		double screen_margin = 40.0;
		double spawn_warning_sec = 0.0;
		int64_t seed = 0;
		int repeat = 1;
		int next_repeat = NEXT_WHEN_CLEARED;
		double repeat_delay_sec = 2.0;
		double health_scale_per_repeat = 1.0;
	};

	BulletWave2D();
	~BulletWave2D() override;

#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "actor/wave_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	Rect2 get_spawn_rect() const { return settings.spawn_rect; }
	void set_spawn_rect(const Rect2 &value);
	// The wave's own one, so that `weights["Bat"] = 2` works: choose_by_weight()
	// checks what a script writes into it.
	TypedDictionary<StringName, double> get_weights() const { return settings.weights; }
	void set_weights(const Dictionary &value);
	StringName get_target_group() const { return settings.target_group; }
	void set_target_group(const StringName &value);
	NodePath get_target_path() const { return settings.target_path; }
	void set_target_path(const NodePath &value);
	int64_t get_seed() const { return settings.seed; }
	void set_seed(int64_t value);
	NODE_PREVIEW_DECLARATIONS2D()

	// Its condition counts as met; delay_sec still passes. Nothing while it runs.
	void start();
	// Sends nothing more. Who is out stays.
	void stop();
	// Takes away whom it sent and stands where it stood when the scene began.
	void restart();
	int get_alive_count() const;

	PackedStringArray _get_configuration_warnings() const override;
	PackedStringArray get_setup_warnings() const { return _get_configuration_warnings(); }
	// {alive, visible, draws}.
	Dictionary debug_get_preview() const;

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &property) const;

private:
	enum class Stage {
		WAITING, // for its start condition
		DELAYED,
		SENDING,
		RESTING, // everybody of this round is out or announced, the next one is due later
		LAST, // nobody comes any more
		FINISHED,
	};
	// What a PackedScene forgets of a node: what ties it to nodes outside of it.
	struct OuterTie {
		NodePath at;
		StringName name; // of a signal or a group
		Variant value; // the Callable, or nil for a group
		uint32_t flags = 0;
	};
	// Snapshot of a script variable (or container) holding outer or inner Node refs.
	struct RefValue {
		enum class Kind : uint8_t {
			PLAIN,
			OUTER,
			INNER,
			ARRAY,
			DICT,
		};
		Kind kind = Kind::PLAIN;
		Variant plain;
		NodePath inner;
		std::vector<RefValue> items;
	};
	struct PropRef {
		NodePath at;
		StringName name;
		RefValue value;
	};
	// Code-connected signal between two nodes inside the same template.
	struct InnerWire {
		NodePath at;
		StringName signal;
		NodePath target;
		StringName method;
		RefValue bound;
		int64_t unbound = 0;
		uint32_t flags = 0;
	};
	// One child. It goes out first itself, then its copies do: made from a
	// scene, which costs a hundredth of what duplicate() takes.
	struct Template {
		uint64_t original = 0; // 0 once it is out
		StringName name;
		uint64_t owner = 0;
		Ref<PackedScene> scene;
		String file;
		bool has_place = false;
		Vector2 stands;
		std::vector<OuterTie> wires, groups;
		std::vector<InnerWire> inner_wires;
		std::vector<PropRef> refs;
		std::shared_ptr<WaveLife2D> pool;
	};
	struct Sent {
		uint64_t id = 0;
		uint64_t life = 0; // the hurtbox that is its life
		int64_t round = 0;
		bool dead = false; // still in the tree: a corpse that restart() clears
		bool recalled = false;
		size_t what = SIZE_MAX; // index of a reusable character's template
	};
	struct Round {
		int out = 0; // alive or announced
		bool all_sent = false;
		bool cleared = false;
	};
	struct Coming {
		size_t what = 0;
		int64_t round = 0;
		Vector2 place;
		double left = 0.0;
	};

	WaveSettings2D settings;
	EmitGuardState2D emit_guard;
	NativeCallbacks2D callbacks;
	NodePreview2D preview{ Color(1.0f, 0.6f, 0.25f, 0.8f) };
	Ref<RandomNumberGenerator> rng;
	bool destroying = false;
	mutable uint64_t factory_id = 0;

	std::vector<Template> templates;
	std::vector<Sent> sent;
	// Rounds not cleared yet; the first one is `first_round`.
	std::deque<Round> rounds;
	std::deque<Coming> coming;
	int64_t first_round = 1;
	int64_t number = 0; // of the current round
	Stage stage = Stage::WAITING;
	bool started = false; // ever: its children are taken
	bool held = false; // by max_alive
	uint64_t revision = 0; // start(), stop(), restart(): what ran before ends
	uint64_t rounds_gen = 0; // forget_rounds(): bumped only when rounds is cleared
	size_t next = 0;
	int alive = 0;
	double left = 0.0, gap = 0.0, since_start = 0.0, since_cleared = 0.0;
	double ring_angle = 0.0;

	bool goes_on(uint64_t token) const { return is_inside_tree() && !is_queued_for_deletion() && revision == token; }
	void on_setting_changed(bool gates);
	void take_children();
	void warm_up_templates(int64_t first, int64_t end);
	void take_child(Node *child);
	void free_unsent();
	Node *make(size_t what, bool &r_is_original, bool &r_reused, uint64_t token);
	size_t pooled = 0;
	void trim_pool();
	void free_pool(Template &one);
	bool prepare(size_t what, Node *node);
	void remember_connections(size_t what, Node *node);
	void collect(const Sent &one, Node *node);
	BulletCharacter2D *reuse(size_t what, uint64_t token);
	const BulletWave2D *previous() const;
	bool may_start() const;
	static bool lives(const Sent &one);
	void reap();
	bool announce_cleared(uint64_t token);
	bool begin_round(double late, uint64_t token);
	Round &round_of(int64_t round) { return rounds[(size_t)(round - first_round)]; }
	int64_t get_out() const { return alive + (int64_t)coming.size(); }
	bool arrive(size_t what, int64_t round, const Vector2 *place, uint64_t token);
	bool drain_coming(int &budget, uint64_t token);
	bool send_round(int &budget, uint64_t token);
	Vector2 ring_center() const;
	Vector2 choose_place(size_t what);
	bool choose_by_weight(size_t &r_what);
	void run(double delta);
	void forget_rounds();
	void refresh_preview();
	void teardown();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletWave2D::Starts);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletWave2D::Sends);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletWave2D::SpawnPlace);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletWave2D::NextRepeat);
