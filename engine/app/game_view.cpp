#include "game_view.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <set>
#include <stdexcept>

#include "de/contents.h"
#include "de/lighting.h"
#include "game/net_smooth.h"
#include "game/session.h"
#include "game/perf.h"
#include "gl_util.h"
#include "scene_lights.h"

namespace app {

namespace {

// DE_CPilot::UserDefinedColor (OMF 0x3504c8e0): colour 0 is the pilot's faction's colour (+0x32c,
// DE_CFaction +0x314, its last contents chunk v1) when it has one; colours 1 and 2 its own.
std::optional<std::array<std::array<float, 3>, 3>> paint_colours(game::World &world, game::GameObject *fighter) {
	const game::Pilot *pl = game::pilot_of(fighter);
	if (!pl) return std::nullopt;
	auto colours = pl->colours;
	for (game::GameObject *p = fighter; p; p = p->parent) {
		if (!p->fighter) continue;
		for (game::GameObject *ch : p->children) {
			if (!ch->is("Actor\\Creature\\Pilot") || !ch->faction) continue;
			game::GameObject *f = world.object(ch->faction);
			if (!f || !f->file) break;
			static std::map<std::pair<uint64_t, uint32_t>, std::optional<std::array<float, 3>>> cache;
			auto key = std::make_pair(f->file->serial(), f->index);
			if (auto it = cache.find(key); it != cache.end()) {
				if (it->second) colours[0] = *it->second;
				break;
			}
			auto &slot = cache[key];
			try {
				de::Contents c(f->file->object_data(f->file->objects()[f->index]).contents);
				size_t body = 0;
				int version = -1;
				while (c.remaining() > 1) {
					de::Chunk k = de::begin_chunk(c);
					if (k.end > c.size() || k.end < c.pos()) break;
					version = k.version, body = c.pos();
					c.seek(k.end);
				}
				if (version == 1) {
					c.seek(body);
					auto v = de::read_embedded_color(c);
					slot = std::array<float, 3>{v.rgba[0], v.rgba[1], v.rgba[2]};
					colours[0] = *slot;
				}
			} catch (const std::exception &) {
			}
			break;
		}
		break;
	}
	return colours;
}

// The fighter whose paint filter `filter` is: its pilot's colours and the filter's scaled images.
std::optional<render::ActorMeshRenderer::LayerImage> filtered(game::World &world, const game::GameObject *filter, const de::ObjectRef &image) {
	for (game::GameObject *p = filter ? filter->parent : nullptr; p; p = p->parent) {
		if (!p->fighter) continue;
		auto paint = paint_colours(world, p);
		if (!paint) return std::nullopt;
		return render::ActorMeshRenderer::LayerImage{image, paint, filter->scaled_images, filter->static_images};
	}
	return std::nullopt;
}

}  // namespace

// What an instance's texture stages draw: the image its mesh's texture manager reaches (one a
// script set with AddProperty, else its reference as copies and replacements re-pointed it), with
// that image's fighter paint filter. Only data objects some instance has changed are looked up.
std::function<std::optional<render::ActorMeshRenderer::LayerImage>(const de::ObjectRef &, const de::ObjectRef &, const de::ObjectRef &)>
GameView::images_of(const game::GameObject *o) {
	if (world.instance_images.empty()) return nullptr;
	return [this, o](const de::ObjectRef &mesh, const de::ObjectRef &manager, const de::ObjectRef &image) -> std::optional<render::ActorMeshRenderer::LayerImage> {
		auto changed = [this](const de::ObjectRef &r) { return r && world.instance_images.count({r.file, r.index}); };
		if (!changed(manager) && !changed(image)) return std::nullopt;
		const game::GameObject *from = world.referent(o, mesh);
		if (!from) from = o;
		const game::GameObject *t = world.referent(from, manager);
		const bool set = t && t->image_set;
		const game::GameObject *i = set ? world.replacement(t->image) : world.referent(t ? t : from, image);
		de::ObjectRef img = i && i->file ? de::ObjectRef{i->file, i->index} : set ? de::ObjectRef{} : image;
		if (i && i->image_filter) {
			if (auto f = filtered(world, i->image_filter, img)) return f;
		}
		if (!set && img.file == image.file && img.index == image.index) return std::nullopt;
		return render::ActorMeshRenderer::LayerImage{img, std::nullopt, {}};
	};
}

Fighter &setup_fighter(game::World &world, const std::string &name, bool user, bool with_stats) {
	const de::ObjectsFile *ff = world.data().file(name);
	if (!ff) {
		throw std::runtime_error("no fighter file " + name);
	}
	for (uint32_t i = 0; i < ff->objects().size(); ++i) {
		if (ff->objects()[i].class_path == "Actor\\Creature\\OMF2Fighter") return setup_fighter(world, de::ObjectRef{ff, i}, user, with_stats);
	}
	throw std::runtime_error("fighter actor or class not found");
}

Fighter &setup_fighter(game::World &world, const de::ObjectRef &robot, bool user, bool with_stats) {
	const de::ObjectsFile *ff = robot.file;
	if (!ff) {
		throw std::runtime_error("no fighter");
	}
	std::string stem;
	for (auto &[st, f] : world.data().files()) {
		if (f.get() == ff) stem = st;
	}
	world.instantiate_file(stem);
	static std::deque<Fighter> keep;  // banks must outlive the world's pointers
	Fighter &fi = keep.emplace_back();
	const std::string name = robot.info().name;
	fi.name = name;
	fi.file = ff;
	fi.index = robot.index;
	if (int k = de::robot_part(*ff, robot.index, "JoystickInputSequenceGroup"); k >= 0) fi.inputs = game::read_input_bank(*ff, ff->objects()[size_t(k)]);
	if (auto *common = world.data().file("Fighter")) {
		for (auto &o : common->objects()) {
			if (o.class_path == "JoystickInputSequenceGroup" && o.name == "StandardInputSequenceBank") {
				world.standard_inputs = game::read_input_bank(*common, o);
				if (getenv("OPENBG_DEBUG_INPUTS")) {  // the standard move sequences (button value/mask, directions)
					for (auto &[n, seq] : world.standard_inputs) {
						fprintf(stderr, "[input] %s:", n.c_str());
						for (auto &r : seq) fprintf(stderr, " {%x/%x dirs %x age %u-%u gap %u-%u}", r.value, r.mask, r.directions, r.min_age, r.max_age, r.min_gap, r.max_gap);
						fprintf(stderr, "\n");
					}
				}
			}
		}
	}
	// CFighterDescription::NewResource: the fighter is a copy of the file's robot (the file's own
	// objects stay the template, as globals and copies refer to them).
	if (game::GameObject *tpl = world.object_for(ff, robot.index)) fi.actor = world.copy_tree(*tpl);
	if (int k = de::robot_part(*ff, robot.index, "AnimationSequenceGroup"); k >= 0) fi.bank = de::read_anim_bank(*ff, ff->objects()[size_t(k)]);
	de::ObjectRef cls_obj;
	if (int k = de::robot_part(*ff, robot.index, "Class", [&](const de::ObjectInfo &o) { return o.name == "P" + name; }); k >= 0) cls_obj = {ff, uint32_t(k)};
	if (!fi.actor || !cls_obj) {
		throw std::runtime_error("fighter actor or class not found");
	}
	fi.actor->bank = &fi.bank;
	fi.actor->inputs = &fi.inputs;
	if (getenv("OPENBG_DEBUG_INPUTS")) {  // the robot's own move sequences
		for (auto &[n, seq] : fi.inputs) {
			fprintf(stderr, "[input %s] %s:", name.c_str(), n.c_str());
			for (auto &r : seq) fprintf(stderr, " {%x/%x dirs %x age %u-%u gap %u-%u}", r.value, r.mask, r.directions, r.min_age, r.max_age, r.min_gap, r.max_gap);
			fprintf(stderr, "\n");
		}
	}
	if (getenv("OPENBG_DEBUG_CHANNELS")) {  // the animation channels (bone actors the bank drives)
		fprintf(stderr, "[channels] %s:", name.c_str());
		for (auto &ch : fi.bank.channels) fprintf(stderr, " %s", ch.name.c_str());
		fprintf(stderr, "\n");
	}
	fi.actor->user_controlled = user && !world.all_ai;
	// The robot's own executors (its properties: StandardJaguarExecutor running PJaguar, EPreCache),
	// attached as the scene's preparation does; they run from the next tick. A fighter without
	// one gets P<Name> at "Entry".
	world.activate_executors(fi.actor, world.properties_of(*fi.actor), false);
	fi.brain = fi.actor->brain;
	if (!fi.brain || fi.brain->cls.name != "P" + name) fi.brain = world.attach_brain(fi.actor, cls_obj, "Entry");
	// Fighter.DEObjects FighterStatsExecutor: PFighterStats (health, energy, stun) runs on its own
	// object under the fighter (BFighterStats::Entry takes the creature from Parent()).
	if (auto *common = with_stats ? world.data().file("Fighter") : nullptr) {
		for (uint32_t i = 0; i < common->objects().size(); ++i) {
			if (common->objects()[i].class_path == "Class" && common->objects()[i].name == "PFighterStats") {
				auto *stats = world.create_child(fi.actor, "Stats", "ClassExecutor");
				stats->component_owner = fi.actor;  // a component: Interface() reaches its brain
				fi.stats = world.attach_brain(stats, {common, i}, "Entry");
			}
		}
	}
	return fi;
}

// DE_CCamera::ObjProcessContents (Core 0x70187a70): v3 [name][field of view], v4 adds near and
// far; ObjInitContents's 80 degrees, 10 and 100000 otherwise. The actor's first Camera child
// (DE_CCamera::FindCamera).
CameraLens camera_lens(const game::GameObject *actor) {
	CameraLens l;
	for (const game::GameObject *c : actor ? actor->children : std::vector<game::GameObject *>{}) {
		if (c->class_path != "Camera" || !c->file) continue;
		try {
			de::Contents in(c->file->object_data(c->file->objects()[c->index]).contents);
			de::Chunk ch = de::begin_chunk(in);
			if (ch.version >= 3) {
				in.bytes(in.u32());
				l.fov = in.f32();
				if (ch.version >= 4) l.near = in.f32(), l.far = in.f32();
			}
		} catch (const std::exception &) {
		}
		if (c->camera_fov > 0) l.fov = c->camera_fov;
		break;
	}
	return l;
}

GameView::GameView(game::World &w) : world(w) {}

// The renderer's camera when it is not a fighter's (the observer, an environment camera).
game::GameObject *GameView::scene_camera() const {
	if (free_camera) return nullptr;
	game::GameObject *c = world.renderer_camera_actor();
	for (game::GameObject *p = c; p; p = p->parent) {
		if (p->fighter) return nullptr;
	}
	return c;
}

// The fighter whose fight camera the renderer views from: the renderer camera's, else the player.
Fighter *GameView::viewed_fighter() const {
	game::GameObject *c = world.renderer_camera_actor();
	for (game::GameObject *p = c; p; p = p->parent) {
		if (!p->fighter) continue;
		for (Fighter *f : fighters) {
			if (f->actor == p) return f;
		}
	}
	return player;
}

// The renderer draws the one scene its viewer has attached: DE_CStandardSession::Begin attaches
// the newest session's (AttachScene detaches the one before), so a finished match's scene, alive
// until housekeeping deletes it, is not drawn.
bool GameView::shown(const game::GameObject *o) const {
	if (game::in_gui(*o)) return false;
	const game::GameObject *s = world.scene_session_of(o);
	return !s || !world.session || s == world.session->obj;
}

de::LiveFloat actor_values(const game::World &world, const game::GameObject *o) {
	return [&world, o](const de::ObjectRef &r) -> std::optional<float> {
		for (const game::GameObject *p = o; p; p = p->parent) {
			auto it = world.values.find(p);
			if (it == world.values.end()) continue;
			for (const game::GameObject *ch : p->children) {
				if (ch->file != r.file || ch->index != r.index) continue;
				auto v = it->second.find(ch->name);
				if (v == it->second.end()) break;
				float f;
				memcpy(&f, &v->second.bits, 4);
				return f;
			}
		}
		return std::nullopt;
	};
}

void GameView::init_gl() {
	overlay.load(world.data());
	particles_r.load();
	particles_r.only = [this](const game::GameObject *o) { return shown(o); };
	render::g_bump_enabled = &world.bump_enabled;
	render::g_texture_detail = &world.texture_detail;
	// A FLOAT value object as the scripts set it (BSetSceneTime's SceneTime every render tick).
	render::g_live_values = [this](const de::ObjectRef &r) -> std::optional<float> {
		for (auto &[parent, named] : world.values) {
			if (parent->destroyed_seq) continue;  // a page's old copy keeps its last values
			for (const game::GameObject *ch : parent->children) {
				if (ch->file != r.file || ch->index != r.index) continue;
				auto it = named.find(ch->name);
				if (it == named.end()) break;
				float f;
				memcpy(&f, &it->second.bits, 4);
				return f;
			}
		}
		return std::nullopt;
	};
	// An image no instance of is found near the drawn actor: the filter last given its data object.
	actors_r.paint_of = [this](const de::ObjectRef &img) -> std::optional<std::array<std::array<float, 3>, 3>> {
		auto it = world.image_filters.find({img.file, img.index});
		if (it == world.image_filters.end()) return std::nullopt;
		for (game::GameObject *p = it->second; p; p = p->parent) {
			if (p->fighter) return paint_colours(world, p);
		}
		return std::nullopt;
	};
	gl_ready_ = true;
}

void GameView::wire_session() {
	world.make_fighter = [this](const de::ObjectRef &actor, const std::string &title) -> game::GameObject * {
		Fighter &nf = setup_fighter(world, actor, false, false);
		nf.title = title;
		fighters.push_back(&nf);
		return nf.actor;
	};
	world.on_creature_owned = [this](game::GameObject *c, int slot) {
		std::string label = c->name;
		for (auto *fi : fighters) {
			if (fi->actor == c && slot == 0) player = fi;
			if (fi->actor == c) label = fi->label();
		}
		if (player) world.focus = player->actor;
		printf("slot %d: %s%s%s\n", slot, label.c_str(), c->user_controlled ? " (player)" : " (computer)", c->team >= 0 ? (", team " + std::to_string(c->team)).c_str() : "");
	};
}

void GameView::load_arena(const std::string &stem, int environment) {
	PERF_ZONE("draw.load_arena");
	arena = stem;
	arena_environment = environment;
	owners_set = false;
	inherited_owner_.clear();
	arena_r = render::ArenaRenderer();
	arena_r.load(world.data(), stem, environment);
	world.floor = [this](float x, float z, float from) { return arena_r.floor_height(x, z, from); };
	if (auto *f = world.data().file(stem)) render::g_lighting.ambient = de::read_ambient(world.data(), *f);
	printf("arena %s: %zu triangles\n", stem.c_str(), arena_r.triangles);
}

// The session's environment in the scene: its file is the arena.
std::string GameView::find_arena(int *environment) const {
	for (game::GameObject *o : world.scene_objects()) {
		if (!o->file || o->class_path != "Actor\\Creature\\Environment" || !shown(o)) continue;
		if (environment) *environment = int(o->index);
		// The file's stem: Volcano's master object is named "Volcanoe".
		for (auto &[stem, f] : world.data().files()) {
			if (f.get() == o->file) return stem;
		}
	}
	return {};
}

void GameView::load_renderers() {
	for (auto *fi : fighters) {
		if (!fi->renderer_loaded) {
			// The fighter's model (NewResource's chosen or default FighterModel child): its paint.
			const de::ObjectsFile *mf = world.data().file(fi->name + "Model1");
			size_t model = SIZE_MAX;
			for (game::GameObject *ch : fi->actor->children) {
				if (ch->class_path == "FighterModel" && ch->file) mf = ch->file, model = ch->index;
			}
			if (!mf) throw std::runtime_error("no model for " + fi->name);
			fi->renderer.load(world.data(), *mf, fi->file ? fi->file : world.data().file(fi->name), model, fi->file ? fi->index : 0);
			fi->renderer_loaded = true;
		}
	}
}

de::Transform GameView::ear() const {
	de::Transform e;
	if (game::GameObject *sc = scene_camera()) return sc->world();
	Fighter *f = viewed_fighter();
	if (!f) return e;
	std::function<game::GameObject *(game::GameObject *, const char *)> find = [&](game::GameObject *o, const char *n) -> game::GameObject * {
		for (auto *ch : o->children) {
			if (ch->name == n) return ch;
			if (auto *r = find(ch, n)) return r;
		}
		return nullptr;
	};
	auto *cam = find(f->actor, "CameraActor");
	auto *lis = find(f->actor, "Listener");
	e = cam ? cam->world() : f->actor->world();
	if (lis) e.t = lis->world().t;
	return e;
}

void GameView::draw(int dw, int dh, int fr, bool fixed_step) {
	if (!gl_ready_) return;
	// DE_CRenderer::ApplyOptions (Core 2.123 0x2018ae90): ForceReflections on the session's master description reflects whatever the option.
	game::World::ObjectValue *force_reflections = world.session && world.session->master_description ? world.object_value(world.session->master_description, "ForceReflections") : nullptr;
	render::g_reflections_enabled = world.reflections_enabled || (force_reflections && force_reflections->bits);
	if (reflections_built_ != int(render::g_reflections_enabled)) {
		reflections_built_ = int(render::g_reflections_enabled);
		if (!arena.empty()) load_arena(arena, arena_environment);
		for (auto *fi : fighters) fi->renderer_loaded = false;
	}
	if (arena.empty() || follow_scene) {
		// The session's environment came or went (a match began or ended).
		int env = -1;
		std::string a = find_arena(&env);
		if (a != arena || (!a.empty() && env != arena_environment)) {
			if (a.empty()) {
				arena.clear();
				fighters.clear();
				player = nullptr;
			} else {
				load_arena(a, env);
			}
		}
	}
	fighters.erase(std::remove_if(fighters.begin(), fighters.end(), [this](Fighter *f) { return !world.object(f->actor->handle); }), fighters.end());
	// Online, each fighter is drawn where the correction smoothing eases it (its bones, attachments
	// and a camera riding on it follow); its own place comes back when the frame is drawn.
	game::NetSmoothDraw smoothed(world);
	if (player && std::find(fighters.begin(), fighters.end(), player) == fighters.end()) player = nullptr;
	{ PERF_ZONE("draw.load_renderers"); load_renderers(); }
	glViewport(0, 0, dw, dh);
	glEnable(GL_DEPTH_TEST);
	glClearColor(0.62f, 0.55f, 0.45f, 1);
	glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	de::Transform ft = player ? player->actor->world() : de::Transform{};
	float target[3] = {ft.t[0], ft.t[1] + fighter_radius * 0.8f, ft.t[2]};
	// Orbit relative to the fighter's facing so the camera stays behind it while it turns.
	auto facing = ft.rotate({0, 0, 1});
	float base_yaw = std::atan2(-facing[0], -facing[2]);
	if (!cam_init || fixed_step) {
		cam_base = base_yaw;
		cam_init = true;
	}
	float dy = std::remainder(base_yaw - cam_base, 6.2831853f);
	cam_base += dy * 0.06f;  // trail behind the fighter so turning reads on screen
	float cy = cam_base + yaw;
	float eye[3] = {target[0] + distance * std::sin(cy) * std::cos(pitch), target[1] + distance * std::sin(pitch),
	                target[2] + distance * std::cos(cy) * std::cos(pitch)};
	yaw *= dragging ? 1.0f : 0.97f;  // drift back behind the fighter after orbiting
	float proj[16], view[16], vp[16];
	// The game's fight camera: the CameraActor under the player's FighterCamera
	// (BFighterCameraMover places it), with the Camera's 70.5 degree field of view (4:3
	// horizontal; the vertical angle is kept on wider screens).
	game::GameObject *cam = nullptr;
	Fighter *viewed = viewed_fighter();
	game::GameObject *scene_cam = capture_camera ? capture_camera : scene_camera();
	if (!free_camera && viewed && !scene_cam) {
		std::function<game::GameObject *(game::GameObject *)> find = [&](game::GameObject *o) -> game::GameObject * {
			for (auto *ch : o->children) {
				if (ch->name == "CameraActor") return ch;
				if (auto *r = find(ch)) return r;
			}
			return nullptr;
		};
		cam = find(viewed->actor);
	}
	if (scene_cam) {
		// The session's camera (the observer, BObserverCamera; the environment's cameras): its own
		// lens, the field of view horizontal at 4:3 as the fight camera's.
		CameraLens lens = camera_lens(scene_cam);
		// An actor riding on the camera with a "ForceCameraAngle" value sets the view angle while it
		// is there: the pilot quote frame (SinglePlayer SpDialogueFrame's FrameBevel, 70.5 degrees,
		// attached by BAutoAttachToCurrentCamera) is laid out in front of the camera for that angle.
		// Under the observer's own angle (20-34 degrees while it roams, as for a quote from a pilot
		// who is not fighting) the frame was magnified out of the picture: no box, no photo.
		for (game::GameObject *ch : scene_cam->children) {
			if (!ch->is_actor) continue;
			if (game::World::ObjectValue *v = world.value_if_any(ch, "ForceCameraAngle")) {
				float a;
				memcpy(&a, &v->bits, 4);
				if (a > 0 && a < 180) lens.fov = a;
				break;
			}
		}
		auto ct = scene_cam->world();
		auto f = ct.rotate({0, 0, 1}), up = ct.rotate({0, 1, 0});
		float vfov = 2.0f * std::atan(std::tan(0.5f * lens.fov * 0.017453292f) * 0.75f) / 0.017453292f;
		glu::perspective(proj, vfov, float(dw) / float(dh), lens.near, lens.far);
		float ceye[3] = {ct.t[0], ct.t[1], ct.t[2]};
		glu::look_view(view, ceye, f.data(), up.data());
		memcpy(eye, ceye, sizeof ceye);
	} else if (cam && viewed->actor->spawned) {
		auto ct = cam->world();
		auto f = ct.rotate({0, 0, 1});
		float vfov = 2.0f * std::atan(std::tan(0.5f * 70.5f * 0.017453292f) * 0.75f) / 0.017453292f;
		glu::perspective(proj, vfov, float(dw) / float(dh), 10.0f, 100000.0f);
		float ceye[3] = {ct.t[0], ct.t[1], ct.t[2]};
		// The CameraActor's own up keeps BFighterCameraMover's rumble roll.
		auto up = ct.rotate({0, 1, 0});
		glu::look_view(view, ceye, f.data(), up.data());
		memcpy(eye, ceye, sizeof ceye);
	} else {
		glu::perspective(proj, 50.0f, float(dw) / float(dh), 2.0f, 20000.0f);
		glu::fps_view(view, eye, -cy, pitch);
	}
	// OPENBG_EYE=x,y,z,tx,ty,tz: look from there at that point (testing).
	if (const char *e = getenv("OPENBG_EYE"); e && !capture_camera) {
		float v[6];
		if (sscanf(e, "%f,%f,%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6) {
			float f[3] = {v[3] - v[0], v[4] - v[1], v[5] - v[2]}, up[3] = {0, 1, 0};
			float l = std::sqrt(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
			for (float &c : f) c /= l;
			glu::perspective(proj, 50.0f, float(dw) / float(dh), 2.0f, 20000.0f);
			memcpy(eye, v, sizeof eye);
			glu::look_view(view, eye, f, up);
		}
	}
	if (camera_override) camera_override(dw, dh, proj, view, eye);
	glu::mul(vp, proj, view);
	memcpy(drawn_vp.data(), vp, sizeof vp);
	// CRenderer::ConvertFromWorldToScreen for the HUD: screen fractions (y up), view depth.
	if (!capture_camera) {
		memcpy(screen_vp.data(), vp, sizeof vp);
		screen_wide_k = int64_t(dw) * 3 > int64_t(dh) * 4 ? 4.0f * float(dh) / (3.0f * float(dw)) : 1.0f;
	}
	if (!world.world_to_screen) {
		world.world_to_screen = [this](const std::array<float, 3> &p) {
			const float *m = screen_vp.data();
			float x = m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12];
			float y = m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13];
			float w = m[3] * p[0] + m[7] * p[1] + m[11] * p[2] + m[15];
			if (w <= 0) return std::array<float, 3>{0, 0, w};
			float sx = (x / w + 1) / 2;
			// Wide screens: in the centred 4:3 frame the HUD is laid out in.
			if (screen_wide_k != 1.0f) sx = 0.5f + (sx - 0.5f) / screen_wide_k;
			return std::array<float, 3>{sx, (y / w + 1) / 2, w};
		};
	}
	// The frame's lights and their lighting owners (scene_lights.h).
	render::FrameLights frame_lights = render::collect_lights(world, fr, [this](const game::GameObject *o) { return shown(o); });
	render::g_lighting.scene = world.session ? world.session->obj : nullptr;
	// DE_CRenderer::ApplyOptions (Core 2.123 0x2018ae90): a session whose master description has ForceLighting set is lit whatever the option.
	game::World::ObjectValue *force = world.session && world.session->master_description ? world.object_value(world.session->master_description, "ForceLighting") : nullptr;
	const bool lighting = world.lighting_enabled || (force && force->bits);
	if (!lighting) render::g_lighting.lights.clear();  // Preferences\Renderer\Lighting Enabled
	// The applied Shadow Type (default 0), only with the lights on.
	const int shadow_type = lighting ? world.shadow_type : 0;
	shadows_r.append(render::g_lighting);
	const auto &light_owners = frame_lights.owners;
	// An inherited lighting owner is found once, when the actor's meshes are set up in the scene
	// (DE_CStandardRenderActor::AssureLightable); reparenting keeps it (FINDINGS 211).
	for (auto it = inherited_owner_.begin(); it != inherited_owner_.end();) {
		if (game::in_scene(*it->first)) ++it;
		else it = inherited_owner_.erase(it);
	}
	auto light_owner_of = [&](const game::GameObject *o) -> const void * {
		if (light_owners.count(o)) return o;
		auto [it, fresh] = inherited_owner_.try_emplace(o, nullptr);
		if (fresh && o->parent) it->second = static_cast<const game::GameObject *>(frame_lights.owner_of(o->parent));
		return it->second && light_owners.count(it->second) ? it->second : nullptr;
	};
	auto live_of = [this](const game::GameObject *o) { return actor_values(world, o); };
	const de::ObjectsFile *arena_file = world.data().file(arena);
	if (arena_file != environment_tree_file_) {
		environment_tree_file_ = arena_file;
		environment_tree_.clear();
		data_world_.clear();
		turned_.clear();
		if (arena_file) {
			auto parents = arena_file->parents();
			const auto &objs = arena_file->objects();
			environment_tree_.assign(objs.size(), false);
			for (size_t i = 0; i < objs.size(); ++i) {
				for (int p = int(i); p >= 0; p = parents[size_t(p)]) {
					if (objs[size_t(p)].class_path == "Actor\\Creature\\Environment") {
						environment_tree_[i] = true;
						break;
					}
				}
			}
		}
	}
	auto in_environment = [this](uint32_t i) { return i < environment_tree_.size() && environment_tree_[i]; };
	// Where the bake places an arena object: its data transforms down the file's tree.
	auto data_world = [this, arena_file](uint32_t i) -> const de::Transform & {
		if (data_world_.size() != arena_file->objects().size()) {
			data_world_.assign(arena_file->objects().size(), de::Transform{});
			data_world_done_.assign(arena_file->objects().size(), false);
			data_parents_ = arena_file->parents();
		}
		std::vector<uint32_t> chain;
		for (int p = int(i); p >= 0 && !data_world_done_[size_t(p)]; p = data_parents_[size_t(p)]) chain.push_back(uint32_t(p));
		for (size_t k = chain.size(); k-- > 0;) {
			uint32_t c = chain[k];
			de::ActorInfo a;
			try {
				a = de::read_actor(*arena_file, arena_file->objects()[c]);
			} catch (const std::exception &) {
			}
			int p = data_parents_[c];
			data_world_[c] = p >= 0 ? a.placed(data_world_[size_t(p)]) : a.local;
			data_world_done_[c] = true;
		}
		return data_world_[i];
	};
	// The arena's actors that paths move (trains, cars, ...): drawn live, not baked.
	std::vector<render::ActorMeshRenderer::Item> moving_items;
	{
		std::set<uint32_t> moving;
		std::vector<game::GameObject *> roots;
		std::function<void(game::GameObject *)> add = [&](game::GameObject *o) {
			if (!o->file || o->file != arena_file) return;
			if (o->is_actor) {
				const bool fixed = game::position_static(*o);
				moving_items.push_back({{o->file, o->index}, o->world(), light_owner_of(o), live_of(o), images_of(o), o, fixed, !fixed});
			}
			for (game::GameObject *ch : o->children) add(ch);
		};
		for (game::GameObject *o : world.scene_objects()) {
			if (o->file != arena_file || !shown(o)) continue;
			// Any actor can be moved at run time (BActorRotator turns City's sign block, scripts place
			// others before the first draw): one no longer where the bake put it is drawn live.
			if (o->is_actor && !o->path_moved && !turned_.count(o) && in_environment(o->index)) {
				const de::Transform &data = data_world(o->index);
				const de::Transform now = o->world();
				float d = 0;
				for (int k = 0; k < 9; ++k) d = std::fmax(d, std::fabs(data.r[k] - now.r[k]));
				for (int k = 0; k < 3; ++k) d = std::fmax(d, std::fabs(data.t[k] - now.t[k]) * 1e-3f);
				if (d > 1e-4f) {
					turned_.insert(o);
					if (getenv("OPENBG_DEBUG_PATHS")) fprintf(stderr, "[live %d] %s leaves the bake\n", fr, o->name.c_str());
				}
			}
			if (!o->path_moved && !turned_.count(o)) continue;
			moving.insert(o->index);
			roots.push_back(o);
		}
		// Each moving branch once, from its topmost moving actor.
		for (game::GameObject *o : roots) {
			bool under = false;
			for (const game::GameObject *p = o->parent; p && !under; p = p->parent) under = p->file == arena_file && (p->path_moved || turned_.count(p));
			if (!under) add(o);
		}
		arena_r.set_moving(moving);
		// The arena batches' lighting owners: their actors are the arena's scene objects.
		if (!owners_set && !light_owners.empty()) {
			owners_set = true;
			std::map<uint32_t, const game::GameObject *> by_index;
			for (game::GameObject *o : world.scene_objects()) {
				if (o->file == arena_file && shown(o)) by_index.emplace(o->index, o);
			}
			arena_r.set_light_owners([&](const std::vector<uint32_t> &chain) -> const void * {
				for (uint32_t i : chain) {
					auto it = by_index.find(i);
					if (it != by_index.end() && light_owners.count(it->second)) return it->second;
				}
				return nullptr;
			});
		}
		static const bool dbg_paths = getenv("OPENBG_DEBUG_PATHS") != nullptr;
		if (dbg_paths && fr % 120 == 0) {
			for (auto &it : moving_items) fprintf(stderr, "[path %d] %s at %.0f %.0f %.0f\n", fr, it.actor.info().name.c_str(), it.world.t[0], it.world.t[1], it.world.t[2]);
		}
	}
	render::update_animated_textures(world.image_phases);
	// Blended first passes go to the transparent layer, drawn with the effects after the opaque scene
	// (OPENBG_NO_DEFER=1 draws them in their meshes' passes instead, debugging).
	std::vector<render::DeferredDraw> transparent;
	static const bool no_defer = getenv("OPENBG_NO_DEFER") != nullptr;
	static const bool no_actors = getenv("OPENBG_NO_ACTORS") != nullptr;
	static const bool no_particles = getenv("OPENBG_NO_PARTICLES") != nullptr;
	render::set_transparent_sink(no_defer ? nullptr : &transparent);
	std::vector<render::DeferredDraw> top_layer;
	render::set_top_sink(&top_layer);
	{ PERF_ZONE("draw.arena"); arena_r.draw(vp, eye); }
	// Actors made at run time (pickups, jets, spawned props), where they are now: shown,
	// active, and not a fighter's own body.
	std::vector<render::ActorMeshRenderer::Item> items = moving_items;
	{
		for (game::GameObject *o : world.scene_objects()) {
			if (!o->copied || !o->is_actor || o->fighter || !o->file || o->meshes_disabled || !shown(o)) continue;
			// The arena's own actors are the static scene ArenaRenderer draws; a copy of one of its
			// file's objects outside the environment (the Trophy Room's trophies) is drawn live.
			if (o->file == arena_file && in_environment(o->index)) continue;
			bool live = game::in_scene(*o);
			live = live && o->visible;  // its own Renderable flag (not inherited)
			static const char *sk = getenv("OPENBG_SKIP_ACTOR");
			if (sk) {
				for (const game::GameObject *p = o; p && live; p = p->parent) live = p->name != sk;
			}
			if (live) items.push_back({{o->file, o->index}, o->world(), light_owner_of(o), live_of(o), images_of(o), o, game::position_static(*o)});
			static const bool dbg_debris = getenv("OPENBG_DEBUG_DEBRIS") != nullptr;
			if (dbg_debris && live && o->name.rfind("Piece", 0) == 0 && world.world_to_screen) {
				auto sp = world.world_to_screen(o->world().t);
				fprintf(stderr, "[debris %d] draw %s at screen %.0f %.0f (depth %.0f)\n", fr, o->name.c_str(), sp[0] * dw, (1 - sp[1]) * dh, sp[2]);
			}
			static const bool dbg = getenv("OPENBG_DEBUG_ACTOR_MESHES") != nullptr;
			if (dbg && live && fr == 900) fprintf(stderr, "[actor mesh] %s (%s) under %s\n", o->name.c_str(), o->class_path.c_str(), o->parent ? o->parent->name.c_str() : "-");
		}
		actors_r.texture_version = world.texture_override_version;
		if (!no_actors) { PERF_ZONE("draw.actors"); actors_r.draw(world.data(), items, vp, eye); }
	}
	load_renderers();
	{
		for (auto *fi : fighters) {
			auto *a = fi->actor;
			if (!a->spawned || !a->visible || !shown(a)) continue;
			render::FighterRenderer::AnimState st{a->sequence, a->anim_time, a->prelude, a->prelude_time, a->activations,
			                                      a->captured_blend, a->capture_initial.sequence, a->capture_final.sequence,
			                                      a->capture_initial.time, a->capture_final.time};
			// The skeleton as the game posed it: the validated pose plus whatever moved the
			// bone actors since (the body rotation on the Pelvis, a throw's follow).
			de::Transform body = a->world();
			std::vector<de::Transform> pose = world.current_pose(*a);
			if (!pose.empty()) st.pose = &pose;
			st.light_owner = light_owner_of(a);
			// Attachments (Gargoyle's wings): the AnimationSequenceManager under each one's root actor.
			for (const std::string &root : fi->renderer.attachment_roots()) {
				render::FighterRenderer::AnimState::Attachment as;
				std::function<game::GameObject *(game::GameObject *)> find = [&](game::GameObject *o) -> game::GameObject * {
					if (o->name == root) return o;
					for (auto *ch : o->children) {
						if (auto *r = find(ch)) return r;
					}
					return nullptr;
				};
				if (game::GameObject *r = find(a)) {
					for (auto *ch : r->children) {
						if (ch->class_path == "AnimationSequenceManager") {
							as = {ch->sequence, ch->anim_time, ch->prelude, ch->prelude_time, ch->activations, {}};
							break;
						}
					}
					std::function<void(game::GameObject *, const de::Transform &)> gather = [&](game::GameObject *o, const de::Transform &t) {
						for (auto *ch : o->children) {
							if (!ch->is_actor) continue;
							de::Transform m = t.then(ch->local);
							as.actors.push_back({ch->name, m});
							gather(ch, m);
						}
					};
					gather(r, r->local);
				}
				st.attachments.push_back(as);
			}
			if (auto paint = paint_colours(world, a)) fi->renderer.set_paint(*paint);
			{ PERF_ZONE("draw.fighters"); fi->renderer.draw(vp, eye, body, st); }
		}
		render::set_transparent_sink(nullptr);
		// The robots' shadows from this frame's poses (they project in the next frame's light passes).
		std::vector<render::ShadowRenderer::Caster> casters;
		if (shadow_type > 0) {
			for (auto *fi : fighters) {
				if (!fi->actor->spawned || !shown(fi->actor)) continue;
				const void *owner = light_owner_of(fi->actor);
				for (auto &[aff, own] : frame_lights.render_affectors) {
					if (own != fi->actor || aff->shape != game::GameObject::Shape::Sphere) continue;
					render::ShadowRenderer::Caster c;
					c.owner = owner;
					c.centre = aff->world().t;
					c.radius = aff->falloff;
					c.draw = [fi](GLuint) { fi->renderer.draw_flat(); };
					casters.push_back(c);
					break;
				}
			}
		}
		// The applied Texture Detail (renderer +0x1a0).
		PERF_ZONE("draw.shadows");
		shadows_r.update(shadow_type, world.texture_detail, casters, render::g_lighting, view, 70.5f);
	}
	if (!capture_camera) world.particles->process_trailers();
	render::set_transparent_sink(nullptr);
	render::set_top_sink(nullptr);
	if (!no_particles) { PERF_ZONE("draw.particles"); particles_r.draw(world, vp, view, eye, false, &transparent); }
	else for (auto &t : transparent) t.draw();
	overlay.draw_world(world, vp);
	// The glow layer, added over the scene (OPENBG_NO_GLOW=1 leaves it out).
	static const bool no_glow = getenv("OPENBG_NO_GLOW") != nullptr;
	if (!no_glow && world.glow_enabled) {
		PERF_ZONE("draw.glow");
		glow_r.begin();
		// Opaque meshes first, black with depth (DE_CClipVolume::DrawLayer into the glow target), then
		// the glow passes; moved and run-time actors keep theirs (DE_CShader::GetShader is per mesh).
		for (bool occluders : {true, false}) {
			render::set_glow_occluders(occluders);
			arena_r.draw_glow(vp, eye);
			if (!no_actors) actors_r.draw_glow(items, vp, eye);
			for (auto *fi : fighters) {
				if (fi->actor->spawned && fi->renderer_loaded && shown(fi->actor)) fi->renderer.draw_glow(vp, eye);
			}
		}
		render::set_glow_occluders(false);
		if (!no_particles) particles_r.draw(world, vp, view, eye, true);
		glow_r.end(dw, dh);
	}
	render::draw_top_layer(top_layer, view);
	if (!capture_camera) overlay.draw(world, dw, dh);
}

}  // namespace app
