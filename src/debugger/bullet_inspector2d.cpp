#include "debugger/bullet_inspector2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "core/mesh_buffer2d.hpp"
#include "debugger/debug_pen2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/core/math.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr size_t PATH_TICKS = 240; // how much of its way is drawn
constexpr size_t EVENTS_KEPT = 3;
constexpr double GONE_SHOWN_SEC = 2.0; // how long the card outlives its bullet

const BulletVolley2D *volley_of(uint64_t id) {
	const BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(id)));
	return volley != nullptr && !volley->is_queued_for_deletion() ? volley : nullptr;
}

} // namespace

void BulletInspector2D::take(const BulletVolley2D &volley, int p_bullet) {
	const Vector2 mouse = last_mouse;
	stop();
	last_mouse = mouse;
	volley_id = volley.get_instance_id();
	bullet = p_bullet;
	life = volley.get_life_id();
	flying = volley.has_bullet_flying(bullet);
	box = volley.get_hitbox(bullet);
}

void BulletInspector2D::follow(const BulletVolley2D &volley, int p_bullet) {
	take(volley, p_bullet);
	followed = true;
}

const BulletVolley2D *BulletInspector2D::subject() const {
	const BulletVolley2D *volley = volley_id != 0 && !gone ? volley_of(volley_id) : nullptr;
	const bool same = volley != nullptr && volley->get_life_id() == life && (!flying || volley->has_bullet_flying(bullet));
	return same ? volley : nullptr;
}

void BulletInspector2D::look_at(const Vector2 &mouse, real_t reach, const std::vector<uint64_t> &volleys, bool waiting_ones_too) {
	const bool rests = mouse.is_equal_approx(last_mouse);
	last_mouse = mouse;
	if (followed || (rests && flying)) {
		return; // also while its card says how it ended
	}
	const BulletVolley2D *found = nullptr;
	int found_bullet = -1;
	real_t nearest = 0;
	bool found_flies = false;
	for (const uint64_t id : volleys) {
		const BulletVolley2D *volley = volley_of(id);
		if (volley == nullptr || (!waiting_ones_too && !volley->is_volley_active())) {
			continue;
		}
		const std::vector<Transform2D> &poses = volley->get_hitbox_poses();
		const real_t touch = Math::max(reach, volley->get_hitbox(0).reach());
		for (int i = 0; i < (int)poses.size(); ++i) {
			const real_t dx = poses[(size_t)i].columns[2].x - mouse.x;
			const real_t dy = poses[(size_t)i].columns[2].y - mouse.y;
			const real_t distance = dx * dx + dy * dy;
			if (!(distance <= touch * touch)) {
				continue;
			}
			// A flying bullet before any that waits, then the nearest.
			const bool flies = volley->has_bullet_flying(i);
			if ((!flies && !waiting_ones_too) || (found != nullptr && (found_flies != flies ? found_flies : nearest <= distance))) {
				continue;
			}
			found = volley;
			found_bullet = i;
			nearest = distance;
			found_flies = flies;
		}
	}
	if (found == nullptr) {
		if (volley_id != 0 && !flying) {
			stop(); // the mouse left a bullet that waits
			last_mouse = mouse;
		}
	} else if (volley_id != found->get_instance_id() || bullet != found_bullet || subject() == nullptr) {
		take(*found, found_bullet);
	}
}

void BulletInspector2D::refresh(double sec) {
	if (volley_id == 0) {
		return;
	}
	const BulletVolley2D *volley = subject();
	if (volley == nullptr && !flying) {
		// It waited, and its volley was fired again (or deleted): a script
		// goes on following it, the mouse has nothing to point at any more.
		const BulletVolley2D *again = followed ? volley_of(volley_id) : nullptr;
		if (again == nullptr) {
			const Vector2 mouse = last_mouse;
			stop();
			last_mouse = mouse;
			return;
		}
		follow(*again, bullet);
		volley = again;
	}
	if (volley == nullptr) {
		gone = true;
		gone_sec += sec;
		if (!followed && gone_sec > GONE_SHOWN_SEC) {
			const Vector2 mouse = last_mouse;
			stop();
			last_mouse = mouse;
		}
		return;
	}
	flying = volley->has_bullet_flying(bullet); // a frozen one may have been woken
	box = volley->get_hitbox(bullet);
	lines.clear();
	const Dictionary facts = volley->debug_describe_bullet(bullet);
	const Array names = facts.keys();
	for (int64_t i = 0; i < names.size(); ++i) {
		const String name = names[i];
		const String value = facts[names[i]];
		lines.push_back(name + String(i == 0 ? " " : ": ") + value);
	}
}

void BulletInspector2D::note_place() {
	const BulletVolley2D *volley = subject();
	if (volley == nullptr || !flying) {
		return;
	}
	const Vector2 at = volley->get_hitbox_poses()[(size_t)bullet].get_origin();
	if (!path.empty() && path.back() == at) {
		return; // a world that stands still
	}
	if (path.size() >= PATH_TICKS) {
		path.erase(path.begin());
	}
	path.push_back(at);
}

void BulletInspector2D::note_event(uint64_t volley, int p_bullet, const String &what) {
	if (volley != volley_id || p_bullet != bullet || gone) {
		return;
	}
	if (events.size() >= EVENTS_KEPT) {
		events.erase(events.begin());
	}
	events.push_back(what);
	if (const BulletVolley2D *owner = subject()) {
		box = owner->get_hitbox(bullet); // where it happened
	}
}

void BulletInspector2D::draw(const RID &item, const DebuggerSettings2D &look, const DebugPen2D &pen) {
	if (volley_id == 0 || !pen.ready() || !box.pose.is_finite()) {
		return;
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	Color accent = gone ? look.debugger_hit_color : (flying ? look.debugger_color : look.debugger_inactive_color);
	accent.a = 1;

	// Its way, with a cross at every place the physics saw it (as far as the
	// eye can tell them apart).
	MeshBuffer2D<Vector2> way;
	const real_t cross = pen.pixel() * 3;
	Vector2 crossed;
	for (size_t i = 0; i < path.size(); ++i) {
		if (i > 0) {
			way.add_all({ path[i - 1], path[i] });
		}
		if (i == 0 || crossed.distance_to(path[i]) >= cross * 3) {
			crossed = path[i];
			way.add_all({ crossed - Vector2(cross, 0), crossed + Vector2(cross, 0), crossed - Vector2(0, cross), crossed + Vector2(0, cross) });
		}
	}
	if (!way.empty()) {
		rs->canvas_item_add_multiline(item, packed_copy<PackedVector2Array>(way), PackedColorArray({ accent }), -1.0);
	}

	// Its hitbox, framed.
	PackedVector2Array frame;
	for (const Vector2 &corner : hitbox_outline2d(box)) {
		frame.push_back(box.pose.xform(corner));
	}
	frame.push_back(frame[0]);
	rs->canvas_item_add_polyline(item, frame, PackedColorArray({ Color(1, 1, 1) }), pen.pixel() * 2);

	// The card beside it, on the screen as a whole.
	PackedStringArray said = lines;
	if (!events.empty()) {
		String last = events[0];
		for (size_t i = 1; i < events.size(); ++i) {
			last += ", " + events[i];
		}
		said.push_back("last: " + last);
	}
	if (gone) {
		said.push_back(events.empty() ? String("it is gone") : String("it is gone: ") + events.back());
	}
	const Vector2 at = pen.to_screen(box.pose.get_origin());
	const Vector2 size = pen.size_of(said);
	const real_t aside = box.reach() / pen.pixel() + 20;
	const Rect2 &screen = pen.screen();
	Vector2 corner(at.x + aside, at.y - size.y * (real_t)0.5);
	if (corner.x + size.x > screen.get_end().x) {
		corner.x = at.x - aside - size.x; // no room on its right
	}
	corner.x = Math::max(screen.position.x, Math::min(corner.x, screen.get_end().x - size.x));
	corner.y = Math::max(screen.position.y, Math::min(corner.y, screen.get_end().y - size.y));
	card = Rect2(corner, size);
	pen.write_box(item, corner, said, accent);
}

Dictionary BulletInspector2D::readout() const {
	Dictionary d;
	if (volley_id == 0) {
		return d;
	}
	d["volley"] = (int64_t)volley_id;
	d["bullet"] = bullet;
	d["followed"] = followed;
	d["gone"] = gone;
	d["lines"] = lines;
	PackedStringArray said;
	for (const String &event : events) {
		said.push_back(event);
	}
	d["events"] = said;
	PackedVector2Array places;
	for (const Vector2 &place : path) {
		places.push_back(place);
	}
	d["path"] = places;
	d["card"] = card;
	return d;
}

} // namespace BlastBullets2D
