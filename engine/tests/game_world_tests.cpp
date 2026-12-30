// World behaviour on objects made in the test, without game data (an empty data folder).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>

#include "game/net_smooth.h"
#include "game/netplay.h"
#include "game/runtime.h"

namespace {

int failures = 0;
void check(bool ok, const char *what) {
	printf("%s %s\n", ok ? "ok  " : "FAIL", what);
	if (!ok) ++failures;
}

void set_float(game::World &w, const game::GameObject *holder, const std::string &name, float f) {
	uint32_t bits;
	memcpy(&bits, &f, 4);
	w.values[holder][name].bits = bits;
}

// World::held_value: the value a light's reference reads (the super fireball's ExplosionActor
// reading the fireball's LightColorModulate after it is detached).
void test_held_value(game::World &w) {
	// A stand-in for the data file: held_value only compares file and index.
	static const int file_tag = 0;
	const auto *file = reinterpret_cast<const de::ObjectsFile *>(&file_tag);
	const de::ObjectRef ref{file, 7};

	game::GameObject *holder = w.create_child(nullptr, "Fireball", "Actor");
	game::GameObject *value = w.create_child(holder, "LightColorModulate", "Value\\Float");
	value->file = file, value->index = 7;
	game::GameObject *light = w.create_child(holder, "ExplosionActor", "Actor");
	set_float(w, holder, "LightColorModulate", 0.25f);

	auto v = w.held_value(light, ref);
	check(v && *v == 0.25f, "held_value: a child reads the value its parent holds");

	// SetParent(null), as the scripts detach it: the parent is the former owner.
	auto &ch = holder->children;
	ch.erase(std::remove(ch.begin(), ch.end(), light), ch.end());
	light->detached_from = holder;
	light->parent = nullptr;
	v = w.held_value(light, ref);
	check(v && *v == 0.25f, "held_value: once detached it still reads its former owner's value");

	set_float(w, holder, "LightColorModulate", 0.0f);
	v = w.held_value(light, ref);
	check(v && *v == 0.0f, "held_value: the former owner's fade reaches it");

	// A copy of the detached actor (NewCopy) has no former owner of its own.
	set_float(w, holder, "LightColorModulate", 0.5f);
	game::GameObject *copy = w.copy_tree(*light);
	check(copy && copy->detached_from == nullptr, "copy_tree: a copy does not inherit detached_from");
	check(copy && !w.held_value(copy, ref), "held_value: a copy does not reach the original's former owner");

	// The former owner destroyed: its value objects are gone, the reference reads 0.
	w.destroy(holder);
	v = w.held_value(light, ref);
	check(v && *v == 0.0f, "held_value: a destroyed former owner gives 0");

	// Nothing holds a value: the data's (nullopt).
	game::GameObject *loose = w.create_child(nullptr, "Loose", "Actor");
	check(!w.held_value(loose, ref), "held_value: no holder gives the data's value");

	// The walk stops: a detached_from cycle ends after 64 steps.
	game::GameObject *x = w.create_child(nullptr, "X", "Actor");
	game::GameObject *y = w.create_child(nullptr, "Y", "Actor");
	x->detached_from = y, y->detached_from = x;
	check(!w.held_value(x, ref), "held_value: a cycle of former owners ends");
}

// A method's instance locals are freed at the next tick (World::destroy_closed_instances), once,
// and their blocks come back zeroed; instances the engine keeps (members, natives') are not freed.
void test_instance_reuse(game::World &w) {
	vm::Instance inst;
	vm::Executor ex(w.memory(), w, inst, 4096);
	auto &mem = w.memory();

	// An op 42 copy, destroyed as its frame ends: not reused within the tick, reused after it.
	uint32_t a = w.new_local_instance(ex, 0, 0);
	mem.set<uint32_t>(a, 0xdeadbeef);
	w.destroy_instance(ex, a);
	uint32_t b = w.new_local_instance(ex, 0, 0);
	check(b != a, "instances: a destroyed local is not reused within the tick");
	w.destroy_closed_instances();
	uint32_t c = w.new_local_instance(ex, 0, 0);
	check(c == a, "instances: after the tick its block is reused");
	check(mem.get<uint32_t>(c) == 0, "instances: a reused block comes back zeroed");

	// A SetupStack instance (new_instance), closed when its frame ends: freed too, arrays included.
	uint32_t d = w.new_instance(ex, 0, 3);
	w.close_instance(ex, d);
	w.destroy_closed_instances();
	check(w.new_instance(ex, 0, 3) == d, "instances: a closed SetupStack block (3 instances) is reused");

	// Closed and destroyed in one tick: freed once, so two new locals get two blocks.
	w.destroy_instance(ex, b);
	w.close_instance(ex, b);
	w.destroy_closed_instances();
	uint32_t e = w.new_local_instance(ex, 0, 0), f = w.new_local_instance(ex, 0, 0);
	check(e == b && f != b, "instances: a block closed twice is freed once");

	// An instance the engine made for itself (a member, a native's): never freed.
	uint32_t m = w.make_instance("CText", 1);
	w.close_instance(ex, m);
	w.destroy_closed_instances();
	check(w.new_local_instance(ex, 0, 0) != m, "instances: a member instance is not freed");
}

// scene_objects() and affectors() are reused until the scene can have changed (touch_scene):
// entering the scene, a new child and a destroyed one show at once.
void test_scene_lists(game::World &w) {
	auto has = [](const std::vector<game::GameObject *> &v, const game::GameObject *o) { return std::find(v.begin(), v.end(), o) != v.end(); };
	game::GameObject *root = w.create_child(nullptr, "Arena", "Actor");
	root->is_actor = true;
	check(!has(w.scene_objects(), root), "scene lists: an object not in the scene is not listed");
	w.enter_scene(root);
	check(has(w.scene_objects(), root), "scene lists: entering the scene shows at once");
	auto before = w.scene_objects();
	check(w.scene_objects() == before, "scene lists: asked again with nothing changed, the same list");

	game::GameObject *hit = w.create_child(root, "HitSphere", "Affector\\Sphere");
	hit->shape = game::GameObject::Shape::Sphere;
	hit->groups = 0x1;  // an affector in no group is never walked
	w.touch_scene();  // a shape set by hand, as the data's readers do before an object joins
	check(has(w.scene_objects(), hit), "scene lists: a new child shows at once");
	check(has(w.affectors(), hit), "scene lists: a new affector is listed");
	int walked = 0;
	w.walk_affectors(~0u, [&](game::GameObject *t, bool) { walked += t == hit; return true; });
	check(walked == 1, "scene lists: walk_affectors meets the new affector");

	w.destroy(hit);
	check(!has(w.scene_objects(), hit), "scene lists: a destroyed child is gone at once");
	check(!has(w.affectors(), hit), "scene lists: a destroyed affector is gone at once");
	walked = 0;
	w.walk_affectors(~0u, [&](game::GameObject *t, bool) { walked += t == hit; return true; });
	check(walked == 0, "scene lists: walk_affectors no longer meets it");
}

}  // namespace

// Correction smoothing (game/net_smooth.h): a rollback's jump becomes a drawn offset that fades;
// drawing adds it and puts the exact place back; the simulation never keeps it.
void test_net_smooth(game::World &w) {
	using A = std::array<float, 3>;
	auto near = [](const A &a, const A &b, float eps) {
		for (int k = 0; k < 3; ++k) {
			if (std::fabs(a[k] - b[k]) > eps) return false;
		}
		return true;
	};
	game::GameObject *f = w.create_child(nullptr, "SmoothFighter", "Actor\\Creature");
	f->fighter = true, f->spawned = true;
	w.scene_roots.push_back(f);
	auto jump = [&](A from, A to) {
		f->local.t = from;
		game::net_smooth_begin(w);
		f->local.t = to;
		game::net_smooth_end(w);
	};

	// Off: no net role, or OPENBG_NET_SMOOTH=0.
	game::net_smooth_force_enabled(1);
	jump({0, 0, 0}, {20, 0, 0});
	check(game::net_smooth_tracked(w) == 0 && game::net_smooth_offset(w, f) == A{0, 0, 0}, "net_smooth: nothing without a net role");
	game::net_managers_begin(w, game::NetRole::Client, nullptr);
	game::net_smooth_force_enabled(0);
	jump({0, 0, 0}, {20, 0, 0});
	check(game::net_smooth_tracked(w) == 0 && game::net_smooth_offset(w, f) == A{0, 0, 0}, "net_smooth: nothing with OPENBG_NET_SMOOTH=0");
	game::net_smooth_force_enabled(1);

	// The jump: old place minus new.
	jump({100, 0, 50}, {110, -4, 50});
	check(game::net_smooth_offset(w, f) == A{-10, 4, 0}, "net_smooth: a jump's offset is old place minus new");
	// Fading: exp(-ms / 40).
	game::net_smooth_frame(w, 40);
	check(near(game::net_smooth_offset(w, f), {-10 * std::exp(-1.0f), 4 * std::exp(-1.0f), 0}, 1e-4f), "net_smooth: 40 ms fades it by exp(-1)");
	game::net_smooth_frame(w, 1000);
	check(game::net_smooth_offset(w, f) == A{0, 0, 0}, "net_smooth: it reaches exactly zero");
	jump({0, 0, 0}, {-0.012f, 0, 0});
	game::net_smooth_frame(w, 10);  // 0.012 * exp(-0.25) = 0.0093: below 0.01
	check(game::net_smooth_offset(w, f) == A{0, 0, 0}, "net_smooth: an offset below 0.01 becomes zero");

	// Nested begin / end count once, from the outer begin's place.
	f->local.t = {0, 0, 0};
	game::net_smooth_begin(w);
	f->local.t = {5, 0, 0};
	game::net_smooth_begin(w);
	f->local.t = {8, 0, 0};
	game::net_smooth_end(w);
	check(game::net_smooth_offset(w, f) == A{0, 0, 0}, "net_smooth: an inner end takes nothing yet");
	game::net_smooth_end(w);
	check(game::net_smooth_offset(w, f) == A{-8, 0, 0}, "net_smooth: nested begin / end count once");
	game::net_smooth_frame(w, 1000);

	// Snaps: one jump over 300, or offsets adding up past 300.
	jump({0, 0, 0}, {301, 0, 0});
	check(game::net_smooth_offset(w, f) == A{0, 0, 0}, "net_smooth: a jump over 300 units snaps");
	jump({0, 0, 0}, {0, 0, 200});
	jump({0, 0, 0}, {0, 0, 150});
	check(game::net_smooth_offset(w, f) == A{0, 0, 0}, "net_smooth: offsets adding up past 300 snap");

	// Drawing: the offset is added, then the exact place comes back.
	const A place{1234.567f, 0.1f, -98.7654f};
	jump({1234.567f + 0.3f, 0.1f - 0.7f, -98.7654f + 0.11f}, place);
	const A off = game::net_smooth_offset(w, f);
	{
		game::NetSmoothDraw d(w);
		check(f->local.t == A{place[0] + off[0], place[1] + off[1], place[2] + off[2]}, "NetSmoothDraw: the place carries the offset while drawing");
		// A rollback during a draw (nothing should tick then) is skipped, and a fighter the
		// smoothing first sees then is not moved by the guard.
		game::GameObject *g = w.create_child(nullptr, "LateFighter", "Actor\\Creature");
		g->fighter = true, g->spawned = true, g->local.t = {7, 8, 9};
		w.scene_roots.push_back(g);
		game::net_smooth_begin(w);
		game::net_smooth_end(w);
		{
			game::NetSmoothDraw inner(w);
		}
		check(f->local.t == A{place[0] + off[0], place[1] + off[1], place[2] + off[2]}, "NetSmoothDraw: an inner guard changes nothing");
		check(g->local.t == A{7, 8, 9}, "NetSmoothDraw: a fighter it did not move stays");
	}
	check(f->local.t == place, "NetSmoothDraw: the exact place comes back");
	check(game::net_smooth_offset(w, f) == off, "NetSmoothDraw: the offset is unchanged by drawing");

	// The net game over: the next frame forgets the fighters.
	game::net_managers_end(w);
	game::net_smooth_frame(w, 20);
	check(game::net_smooth_tracked(w) == 0, "net_smooth: forgotten once the net game is over");
	game::net_smooth_force_enabled(-1);
}

int main() {
	const auto dir = std::filesystem::temp_directory_path() / "openbg-game-world-tests";
	std::filesystem::create_directories(dir);
	{
		game::World w(dir);
		test_held_value(w);
		test_instance_reuse(w);
		test_scene_lists(w);
		test_net_smooth(w);
	}
	printf("%s (%d failures)\n", failures ? "FAIL" : "OK", failures);
	return failures != 0;
}
