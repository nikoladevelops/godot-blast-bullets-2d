#pragma once

#include "combat/bullet_hurtbox2d.hpp"

#include <godot_cpp/classes/control.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/rid.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// Shows the health of a BulletHurtbox2D: in a HUD an ordinary Control, below a
// character upright over it however it turns. The hurtbox tells it when
// something changed; it runs every frame only while the lost part shrinks or
// while the node its path names is not there yet.
class BulletHealthBar : public Control, public HurtboxWatcher2D {
	GDCLASS(BulletHealthBar, Control)

public:
	struct HealthBarSettings2D {
		NodePath hurtbox_path;
		bool hide_when_full = false;
		bool phase_marks = true;
		bool stays_upright = true;
		double trail_sec = 0.6;
		Color color = Color(0.45f, 0.9f, 0.4f);
		Color trail_color = Color(1.0f, 0.95f, 0.75f);
		Color back_color = Color(0.0f, 0.0f, 0.0f, 0.55f);
		Color border_color = Color(0.0f, 0.0f, 0.0f, 0.85f);
		Color mark_color = Color(0.0f, 0.0f, 0.0f, 0.7f);
		double border_width = 1.0;
	};

	BulletHealthBar();
	~BulletHealthBar() override;

#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "actor/health_bar_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	NodePath get_hurtbox_path() const { return settings.hurtbox_path; }
	void set_hurtbox_path(const NodePath &value);

	// `node`: a hurtbox, a node with one right below it, or null for nobody.
	void watch(const Variant &node);
	BulletHurtbox2D *get_hurtbox() const { return hurtbox; }

	PackedStringArray _get_configuration_warnings() const override;
	PackedStringArray get_setup_warnings() const { return _get_configuration_warnings(); }
	// {drawn, health, trail, marks, draws, running, place}.
	Dictionary debug_get_state() const;

	void hurtbox_changed() override;
	void hurtbox_left_tree() override;
	void hurtbox_gone() override;

protected:
	static void _bind_methods();
	void _notification(int p_what);

private:
	HealthBarSettings2D settings;
	BulletHurtbox2D *hurtbox = nullptr; // it tells when it goes
	bool by_code = false; // watch() chose it
	bool searching = false; // for the node its path names
	bool had_one = false;
	double shown = 0.0; // health now, 0 to 1
	double trail = 0.0; // the lost part ends here
	double trail_from = 0.0;
	double trail_time = 0.0; // since the last loss
	RID item;
	int draws = 0;
	bool drawn = false;
	PackedFloat32Array marks;
	Transform2D place; // of the drawing in this Control

	static BulletHurtbox2D *hurtbox_of(Node *node);
	BulletHurtbox2D *find() const;
	void attach(BulletHurtbox2D *next);
	void detach();
	void look();
	double read_health() const;
	void settle_running();
	void run(double delta);
	void on_setting_changed(bool gates);
	Transform2D upright_place() const;
	void put_in_place(bool at_once);
	void repaint();
	void drop_item();
	void teardown();
};

} // namespace BlastBullets2D
