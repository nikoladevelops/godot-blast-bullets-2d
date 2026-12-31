#include "actor/bullet_health_bar.hpp"

#include "actor/bullet_actor2d.hpp"
#include "core/live_object2d.hpp"
#include "core/main_thread2d.hpp"
#include "core/property_table2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/rendering_server.hpp>

#include <algorithm>
#include <cmath>

namespace BlastBullets2D {

BulletHealthBar::BulletHealthBar() {
	set_custom_minimum_size(Vector2(48, 6));
	set_mouse_filter(MOUSE_FILTER_IGNORE); // a click goes through to the game
}

BulletHealthBar::~BulletHealthBar() {
	teardown();
}

void BulletHealthBar::teardown() {
	detach();
	drop_item();
}

void BulletHealthBar::drop_item() {
	if (item.is_valid()) {
		RenderingServer::get_singleton()->free_rid(item);
		item = RID();
	}
	drawn = false;
}

void BulletHealthBar::_notification(int p_what) {
	if (!stay_on_main_thread2d(*this, p_what)) {
		return;
	}
	switch (p_what) {
		case NOTIFICATION_ENTER_TREE:
			set_notify_transform(Object::cast_to<Node2D>(get_parent()) != nullptr);
			if (!by_code) {
				look();
			}
			put_in_place(true);
			queue_redraw();
			break;
		case NOTIFICATION_EXIT_TREE:
			if (!by_code) {
				attach(nullptr);
				searching = false;
				settle_running();
			}
			break;
		case NOTIFICATION_INTERNAL_PROCESS:
			run(get_process_delta_time());
			break;
		case NOTIFICATION_TRANSFORM_CHANGED:
			(void)get_global_transform(); // unread, Godot would not tell of the next change
			[[fallthrough]];
		case NOTIFICATION_RESIZED:
			put_in_place(false);
			break;
		case NOTIFICATION_DRAW:
			repaint();
			break;
		case NOTIFICATION_EXIT_CANVAS:
			drop_item(); // the next canvas gets its own
			break;
		case NOTIFICATION_PREDELETE:
			teardown();
			break;
	}
}

// ---- Settings ----------------------------------------------------------------------

#define PROPERTY_CLASS BulletHealthBar
#define PROPERTY_TABLE "actor/health_bar_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void BulletHealthBar::on_setting_changed(bool gates) {
	put_in_place(true);
	settle_running();
	queue_redraw();
}

void BulletHealthBar::set_hurtbox_path(const NodePath &value) {
	const bool changed = assign_if_changed2d(settings.hurtbox_path, value);
	if (!changed && !by_code) {
		return;
	}
	by_code = false;
	if (is_inside_tree()) {
		look();
	}
	update_configuration_warnings();
	on_setting_changed(false);
}

PackedStringArray BulletHealthBar::_get_configuration_warnings() const {
	PackedStringArray warnings;
	warn_of_sub_thread2d(*this, warnings);
	if (is_inside_tree() && hurtbox == nullptr && settings.hurtbox_path.is_empty()) {
		warnings.push_back("Set hurtbox_path to a BulletHurtbox2D (an actor and a player are one), put the bar below one, or call watch().");
	}
	return warnings;
}

// ---- Whose health ------------------------------------------------------------------

BulletHurtbox2D *BulletHealthBar::hurtbox_of(Node *node) {
	if (BulletHurtbox2D *found = Object::cast_to<BulletHurtbox2D>(node)) {
		return !found->is_queued_for_deletion() ? found : nullptr;
	}
	for (int i = 0; node != nullptr && i < node->get_child_count(); ++i) {
		BulletHurtbox2D *found = Object::cast_to<BulletHurtbox2D>(node->get_child(i));
		if (found != nullptr && !found->is_queued_for_deletion()) {
			return found;
		}
	}
	return nullptr;
}

BulletHurtbox2D *BulletHealthBar::find() const {
	if (!settings.hurtbox_path.is_empty()) {
		return hurtbox_of(get_node_or_null(settings.hurtbox_path));
	}
	for (Node *above = get_parent(); above != nullptr; above = above->get_parent()) {
		BulletHurtbox2D *found = Object::cast_to<BulletHurtbox2D>(above);
		if (found != nullptr && !found->is_queued_for_deletion()) {
			return found;
		}
	}
	return hurtbox_of(get_parent()); // side by side below one body
}

void BulletHealthBar::detach() {
	if (hurtbox != nullptr) {
		hurtbox->remove_watcher(this);
		hurtbox = nullptr;
	}
}

void BulletHealthBar::attach(BulletHurtbox2D *next) {
	if (next == hurtbox) {
		return;
	}
	detach();
	hurtbox = next;
	if (hurtbox != nullptr) {
		hurtbox->add_watcher(this);
		had_one = true;
	}
	shown = trail = read_health(); // somebody else: nothing was lost
	put_in_place(true);
	queue_redraw();
}

void BulletHealthBar::look() {
	attach(find());
	searching = hurtbox == nullptr && !settings.hurtbox_path.is_empty();
	settle_running();
}

void BulletHealthBar::watch(const Variant &node) {
	Node *who = nullptr;
	if (!live_argument2d<Node>(node, "BulletHealthBar.watch", "node", "Node", who)) {
		return;
	}
	BulletHurtbox2D *found = hurtbox_of(who);
	if (who != nullptr && found == nullptr) {
		UtilityFunctions::push_error(String("BulletHealthBar.watch: \"") + who->get_name() + "\" is no BulletHurtbox2D and has none right below it, nothing changed.");
		return;
	}
	by_code = true;
	searching = false;
	if (found == nullptr) {
		had_one = false;
		if (hurtbox == nullptr) {
			shown = trail = 0.0;
			put_in_place(true);
			queue_redraw();
		}
	}
	attach(found);
	settle_running();
}

double BulletHealthBar::read_health() const {
	return hurtbox != nullptr ? std::clamp(hurtbox->get_health() / hurtbox->get_max_health(), 0.0, 1.0) : 0.0;
}

// In the middle of a hit: it takes note, it draws later.
void BulletHealthBar::hurtbox_changed() {
	const double now = read_health();
	if (now < shown) {
		trail_from = trail;
		trail_time = 0.0;
	} else if (now > shown && trail > now) {
		const double half = settings.trail_sec * 0.5;
		if (half > 0.0 && trail_time > half) {
			const double way = std::clamp((trail_time - half) / half, 0.0, 1.0);
			trail_from = way < 1.0 ? (trail - now * way) / (1.0 - way) : now;
		}
	}
	shown = now;
	trail = std::max(trail, shown);
	settle_running();
	put_in_place(false); // its hit_radius
	queue_redraw();
}

void BulletHealthBar::hurtbox_left_tree() {
	if (by_code) {
		return; // it may come back
	}
	detach();
	hurtbox_changed();
	searching = !settings.hurtbox_path.is_empty();
	settle_running();
}

void BulletHealthBar::hurtbox_gone() {
	hurtbox = nullptr;
	hurtbox_changed();
	searching = !by_code && !settings.hurtbox_path.is_empty();
	settle_running();
}

// ---- Every frame, while there is something to do -----------------------------------

void BulletHealthBar::settle_running() {
	const bool wanted = !Engine::get_singleton()->is_editor_hint() && (searching || trail > shown);
	if (is_processing_internal() != wanted) {
		set_process_internal(wanted);
	}
}

void BulletHealthBar::run(double delta) {
	if (searching) {
		if (BulletHurtbox2D *found = find()) {
			attach(found);
			searching = false;
		}
	}
	if (trail > shown) {
		// Half of the time it stands, then it shrinks.
		trail_time += delta;
		const double half = settings.trail_sec * 0.5;
		const double way = half > 0.0 ? std::clamp((trail_time - half) / half, 0.0, 1.0) : 1.0;
		const double now = trail_time >= settings.trail_sec ? shown : std::clamp(trail_from + (shown - trail_from) * way, shown, trail);
		if (now != trail) {
			trail = now;
			queue_redraw();
		}
	}
	settle_running();
}

// ---- Drawing -----------------------------------------------------------------------

// Below a Node2D: where it would be if that node did not turn. Left at (0, 0)
// below the one it shows, it stands centered above it.
Transform2D BulletHealthBar::upright_place() const {
	const Node2D *over = Object::cast_to<Node2D>(get_parent());
	if (over == nullptr || !is_inside_tree()) {
		return Transform2D();
	}
	const Transform2D own = get_transform();
	Vector2 shift;
	if (get_position() == Vector2() && hurtbox != nullptr && (hurtbox == over || hurtbox->get_body() == over)) {
		const BulletCharacter2D *character = Object::cast_to<BulletCharacter2D>(hurtbox);
		const double reach = character != nullptr ? character->get_reach() : hurtbox->get_hit_radius();
		shift = Vector2(get_size().x * (real_t)-0.5, (real_t)-reach - get_size().y - (real_t)8.0);
	}
	Transform2D stands = over->get_global_transform();
	stands.set_origin(Vector2());
	if (stands.determinant() == (real_t)0.0 || own.determinant() == (real_t)0.0 || !stands.is_finite()) {
		return Transform2D();
	}
	const Vector2 size(stands.columns[0].length(), stands.columns[1].length());
	const Transform2D upright = settings.stays_upright ? stands.affine_inverse() * Transform2D(0.0, size, 0.0, Vector2()) : Transform2D();
	return own.affine_inverse() * upright * Transform2D(0.0, shift) * own;
}

void BulletHealthBar::put_in_place(bool at_once) {
	const Transform2D now = upright_place();
	if (now == place && !at_once) {
		return;
	}
	place = now;
	if (item.is_valid()) {
		RenderingServer *server = RenderingServer::get_singleton();
		server->canvas_item_set_transform(item, place);
		if (at_once) {
			server->canvas_item_reset_physics_interpolation(item);
		}
	}
}

void BulletHealthBar::repaint() {
	RenderingServer *server = RenderingServer::get_singleton();
	if (!item.is_valid()) {
		item = server->canvas_item_create();
		server->canvas_item_set_parent(item, get_canvas_item());
		put_in_place(true);
	}
	server->canvas_item_clear(item);
	++draws;
	marks.clear();
	const bool in_editor = Engine::get_singleton()->is_editor_hint();
	const double health = in_editor ? 1.0 : shown;
	drawn = in_editor || (had_one && !(settings.hide_when_full && hurtbox != nullptr && health >= 1.0 && trail <= shown));
	const Vector2 size = get_size();
	if (!drawn || !(size.x > 0) || !(size.y > 0)) {
		drawn = false;
		return;
	}
	const real_t border = std::min((real_t)settings.border_width, std::min(size.x, size.y) * (real_t)0.5);
	const Vector2 inner = size - Vector2(border, border) * (real_t)2.0;
	if (border > 0) {
		// Four strips: a border over a see-through back must not darken it.
		const Color &c = settings.border_color;
		server->canvas_item_add_rect(item, Rect2(0, 0, size.x, border), c);
		server->canvas_item_add_rect(item, Rect2(0, size.y - border, size.x, border), c);
		server->canvas_item_add_rect(item, Rect2(0, border, border, inner.y), c);
		server->canvas_item_add_rect(item, Rect2(size.x - border, border, border, inner.y), c);
	}
	if (!(inner.x > 0) || !(inner.y > 0)) {
		return;
	}
	const real_t full = inner.x * (real_t)health;
	const real_t lost = in_editor ? full : inner.x * (real_t)trail;
	auto part = [&](real_t from, real_t to, const Color &c) {
		if (to > from) {
			server->canvas_item_add_rect(item, Rect2(border + from, border, to - from, inner.y), c);
		}
	};
	part(lost, inner.x, settings.back_color);
	part(full, lost, settings.trail_color);
	part(0, full, settings.color);
	BulletActor2D *actor = settings.phase_marks ? Object::cast_to<BulletActor2D>(hurtbox) : nullptr;
	for (int i = 0; actor != nullptr && i < actor->get_child_count(); ++i) {
		const ActorState2D *state = Object::cast_to<ActorState2D>(actor->get_child(i));
		const double at = state != nullptr && !state->is_queued_for_deletion() ? state->get_begins_at_once_below_health() : 0.0;
		if (at > 0.0 && at < 1.0) {
			marks.push_back((float)at);
			const real_t x = std::floor(inner.x * (real_t)at);
			part(x, std::min(x + (real_t)1.0, inner.x), settings.mark_color);
		}
	}
}

Dictionary BulletHealthBar::debug_get_state() const {
	Dictionary info;
	info["drawn"] = drawn;
	info["health"] = shown;
	info["trail"] = trail;
	info["marks"] = marks;
	info["draws"] = draws;
	info["running"] = is_processing_internal();
	info["place"] = place;
	return info;
}

// ---- Binds -------------------------------------------------------------------------

void BulletHealthBar::_bind_methods() {
#include "core/property_table_binds2d.inc"
	ClassDB::bind_method(D_METHOD("watch", "node"), &BulletHealthBar::watch);
	ClassDB::bind_method(D_METHOD("get_hurtbox"), &BulletHealthBar::get_hurtbox);
	ClassDB::bind_method(D_METHOD("get_setup_warnings"), &BulletHealthBar::get_setup_warnings);
	ClassDB::bind_method(D_METHOD("debug_get_state"), &BulletHealthBar::debug_get_state);
}
#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

} // namespace BlastBullets2D
