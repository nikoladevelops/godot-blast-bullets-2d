#include "look/look_renderer2d.hpp"

#include "core/cosmetic_rng2d.hpp"

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

namespace {
// Sweeps after which something nobody uses is dropped (a look comes back with
// the next shot: reading it again each time would hitch).
constexpr uint64_t KEPT_IDLE_STEPS = 1200;
// A ghost's birth is a float32 for the shader: 1 ms exact up to here.
constexpr double LONGEST_CLOCK_SEC = 4096.0;
} // namespace

void LookBurstStage2D::read(const LookColoring2D &coloring, double art, LookLibrary2D &library, const LookPaint2D::TextureBake &bake) {
	serial = burst->get_serial();
	trigger_mask = (uint32_t)burst->get_triggers();
	every_sec = burst->get_every_sec();
	chance = burst->get_chance();
	y_sort_offset = (float)burst->get_y_sort_offset();
	delay_sec = burst->get_delay_sec();
	offset = burst->get_offset();
	scatter = burst->get_scatter();
	scale = (float)burst->get_scale() * (burst->get_direction() == LookBurst2D::DIRECTION_BACK ? -1.0f : 1.0f);
	std::vector<LookLayerPlan2D> plans;
	collect_look_layers2d(burst->get_layers(), plans);
	ghosts.paint.paint(plans, coloring, LookFeatures2D::BURST, library, bake);
	ghosts.paint.set_flash(burst->get_flash_sec(), burst->get_flash_from(), burst->get_flash_to());
	ghosts.paint.material->set_shader_parameter("bb_art", art);
}

Vector2 LookBurstStage2D::place_off(const Vector2 &axis_x, const Vector2 &axis_y) const {
	Vector2 at = offset;
	if (scatter > 0.0) {
		const double turn = Math::TAU * CosmeticRng2D::randf();
		const double far = scatter * Math::sqrt(CosmeticRng2D::randf());
		at += Vector2((real_t)(Math::cos(turn) * far), (real_t)(Math::sin(turn) * far));
	}
	return axis_x * at.x + axis_y * at.y;
}

bool LookBurstStage2D::is_thrown_now() const {
	return chance >= 1.0 || (chance > 0.0 && CosmeticRng2D::randf() < chance);
}

void LookStage2D::read(LookLibrary2D &library, const LookPaint2D::TextureBake &bake) {
	serial = look->get_serial(); // refreshed by the caller: nothing below runs a handler
	std::vector<LookLayerPlan2D> plans;
	look->collect_layers(plans);
	flight.paint(plans, look->get_coloring(), LookFeatures2D::FLIGHT, library, bake);
	flight.material->set_shader_parameter("bb_art", art);
	if (flight.streams_sec != paths_window) {
		paths_window = flight.streams_sec;
		afterglow.clear(); // what it left lies on the old paths
		paths.set_window(paths_window);
	}
	// Only what streams leaves something behind: a bullet of bodies alone is
	// gone at once.
	leaves_afterglow = look->get_afterglow() && std::any_of(plans.begin(), plans.end(), [](const LookLayerPlan2D &plan) { return plan.kind != LookLayerPlan2D::BODY; });
	if (leaves_afterglow) {
		afterglow.paint.paint(plans, look->get_coloring(), LookFeatures2D::AFTERGLOW, library, bake);
		afterglow.paint.material->set_shader_parameter("bb_art", art);
		afterglow.paint.material->set_shader_parameter("bb_path_rate", paths.get_rate());
	}
	flight.material->set_shader_parameter("bb_path_rate", paths.get_rate());
	paths.samplers = leaves_afterglow ? std::vector<RID>{ flight.material->get_rid(), afterglow.paint.material->get_rid() } : std::vector<RID>{ flight.material->get_rid() };
	paths.show_to_samplers();

	std::vector<std::unique_ptr<LookBurstStage2D>> old = std::move(bursts);
	bursts.clear();
	trigger_mask = 0;
	has_timed_bursts = false;
	const TypedArray<LookBurst2D> wanted = look->get_bursts();
	for (int64_t i = 0; i < wanted.size(); ++i) {
		const Ref<LookBurst2D> burst = wanted[i];
		if (burst.is_null()) {
			continue;
		}
		// What is in the air of a burst stays there through an edit.
		const auto known = std::find_if(old.begin(), old.end(), [&](const std::unique_ptr<LookBurstStage2D> &stage) { return stage != nullptr && stage->burst == burst; });
		std::unique_ptr<LookBurstStage2D> stage = known != old.end() ? std::move(*known) : std::make_unique<LookBurstStage2D>();
		stage->burst = burst;
		stage->ghosts.paint.set_detail(flight.get_detail());
		stage->read(look->get_coloring(), art, library, bake);
		trigger_mask |= stage->trigger_mask;
		has_timed_bursts = has_timed_bursts || stage->every_sec > 0.0;
		bursts.push_back(std::move(stage));
	}
	read_parameters();
}

void LookStage2D::read_parameters() {
	parameter_serial = look->get_parameter_serial();
	const Dictionary &parameters = look->shader_parameter_values();
	flight.set_parameters(parameters);
	if (leaves_afterglow) {
		afterglow.paint.set_parameters(parameters);
	}
	for (const std::unique_ptr<LookBurstStage2D> &burst : bursts) {
		burst->ghosts.paint.set_parameters(parameters);
	}
}

void LookStage2D::catch_up(LookLibrary2D &library, const LookPaint2D::TextureBake &bake) {
	if (serial != look->get_serial()) {
		read(library, bake);
	} else if (parameter_serial != look->get_parameter_serial()) {
		read_parameters();
	}
}

bool LookStage2D::has_ghosts() const {
	return !afterglow.is_empty() || std::any_of(bursts.begin(), bursts.end(), [](const std::unique_ptr<LookBurstStage2D> &burst) { return !burst->ghosts.is_empty(); });
}

LookRenderer2D::LookRenderer2D(double p_detail) :
		library(LookLibrary2D::get()), detail(p_detail) {}

void LookRenderer2D::set_detail(double value) {
	detail = value;
	for (const auto &stage : stages) {
		stage->flight.set_detail(value);
	}
	each_ghosts([value](LookGhosts2D &ghosts) { ghosts.paint.set_detail(value); });
}

std::shared_ptr<LookStage2D> LookRenderer2D::stage_for(const Ref<BulletLook2D> &look, double art, const LookPaint2D::TextureBake &bake) {
	for (const std::shared_ptr<LookStage2D> &known : stages) {
		if (known->look == look && known->art == art) {
			const std::shared_ptr<LookStage2D> stage = known;
			stage->catch_up(*library, bake);
			return stage;
		}
	}
	const std::shared_ptr<LookStage2D> stage(new LookStage2D());
	stage->flight.set_detail(detail);
	stage->afterglow.paint.set_detail(detail);
	stage->look = look;
	stage->art = art;
	stage->idle_since = steps;
	stage->read(*library, bake);
	stages.push_back(stage);
	return stage;
}

LookBurstStage2D &LookRenderer2D::burst_for(const Ref<LookBurst2D> &burst, const LookPaint2D::TextureBake &bake) {
	LookBurstStage2D *stage = nullptr;
	for (const std::unique_ptr<LookBurstStage2D> &known : thrown) {
		if (known->burst == burst) {
			stage = known.get();
		}
	}
	const bool is_new = stage == nullptr;
	if (is_new) {
		thrown.push_back(std::make_unique<LookBurstStage2D>());
		stage = thrown.back().get();
		stage->burst = burst;
		stage->ghosts.paint.set_detail(detail);
	}
	stage->idle_since = steps;
	if (is_new || stage->serial != burst->get_serial()) {
		stage->read(LookColoring2D(), 0.0, *library, bake);
	}
	return *stage;
}

void LookRenderer2D::advance(double delta) {
	clock_sec += delta;
	last_step_sec = delta;
	++steps;
	if (clock_sec > LONGEST_CLOCK_SEC) {
		each_ghosts([this](LookGhosts2D &ghosts) { ghosts.turn_clock_back(clock_sec); });
		clock_sec = 0.0;
	}
	for (const std::shared_ptr<LookStage2D> &stage : stages) {
		if (stage.use_count() > 1 || stage->has_ghosts()) {
			stage->idle_since = steps;
		}
	}
}

bool LookRenderer2D::needs_upkeep() const {
	for (const std::shared_ptr<LookStage2D> &stage : stages) {
		if (!stage->is_up_to_date() || steps - stage->idle_since > KEPT_IDLE_STEPS) {
			return true;
		}
	}
	for (const std::unique_ptr<LookBurstStage2D> &burst : thrown) {
		if (steps - burst->idle_since > KEPT_IDLE_STEPS && burst->ghosts.is_empty()) {
			return true;
		}
	}
	return false;
}

void LookRenderer2D::upkeep(const LookPaint2D::TextureBake &bake) {
	// A dropped look's last Ref runs its script's farewell: held here until
	// the lists are whole again.
	std::vector<std::shared_ptr<LookStage2D>> left;
	std::vector<std::unique_ptr<LookBurstStage2D>> left_bursts;
	for (size_t i = 0; i < stages.size();) {
		if (steps - stages[i]->idle_since > KEPT_IDLE_STEPS) {
			left.push_back(std::move(stages[i]));
			stages.erase(stages.begin() + (ptrdiff_t)i);
		} else {
			++i;
		}
	}
	for (size_t i = 0; i < thrown.size();) {
		if (steps - thrown[i]->idle_since > KEPT_IDLE_STEPS && thrown[i]->ghosts.is_empty()) {
			left_bursts.push_back(std::move(thrown[i]));
			thrown.erase(thrown.begin() + (ptrdiff_t)i);
		} else {
			++i;
		}
	}
	const std::vector<std::shared_ptr<LookStage2D>> now = stages;
	for (const std::shared_ptr<LookStage2D> &stage : now) {
		stage->catch_up(*library, bake);
	}
}

void LookRenderer2D::hand_over(const Transform2D &world) {
	each_ghosts([&](LookGhosts2D &ghosts) { ghosts.update(world, clock_sec); });
	upload_paths();
}

void LookRenderer2D::upload_paths() {
	for (const std::shared_ptr<LookStage2D> &stage : stages) {
		stage->paths.upload();
	}
}

void LookRenderer2D::draw_between(double back) {
	drawn_back = back;
	RenderingServer *rs = RenderingServer::get_singleton();
	for (const std::shared_ptr<LookStage2D> &stage : stages) {
		if (stage.use_count() > 1) {
			const RID material = stage->flight.material->get_rid();
			rs->material_set_param(material, "bb_back", back);
			if (stage->paths.is_used()) {
				rs->material_set_param(material, "bb_step_sec", last_step_sec);
			}
		}
	}
	each_ghosts([&](LookGhosts2D &ghosts) { ghosts.set_now(clock_sec - last_step_sec * back); });
}

bool LookRenderer2D::has_ghosts() const {
	bool any = false;
	each_ghosts([&any](const LookGhosts2D &ghosts) { any = any || !ghosts.is_empty(); });
	return any;
}

bool LookRenderer2D::debug_paths_add_up(const std::unordered_map<const LookStage2D *, int> &flying) const {
	return std::all_of(stages.begin(), stages.end(), [&](const std::shared_ptr<LookStage2D> &stage) {
		const auto held = flying.find(stage.get());
		return stage->paths.count() == stage->afterglow.count_paths() + (held == flying.end() ? 0 : held->second);
	});
}

Dictionary LookRenderer2D::describe() const {
	int ghosts = 0;
	int blocks = 0;
	int paths = 0;
	for (const std::shared_ptr<LookStage2D> &stage : stages) {
		paths += stage->paths.count();
	}
	Array drawn;
	each_ghosts([&](LookGhosts2D &some) {
		ghosts += some.count();
		blocks += some.block_count();
		drawn.append_array(some.describe());
	});
	Dictionary out;
	out["looks"] = (int64_t)stages.size();
	out["thrown_bursts"] = (int64_t)thrown.size();
	out["shaders"] = library->shader_count();
	out["ghosts"] = ghosts;
	out["ghost_blocks"] = blocks;
	out["paths"] = paths;
	out["drawn"] = drawn;
	out["now_sec"] = clock_sec;
	out["back"] = drawn_back;
	return out;
}

} // namespace BlastBullets2D
