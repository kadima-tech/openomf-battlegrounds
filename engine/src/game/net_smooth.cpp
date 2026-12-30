// Correction smoothing online: see net_smooth.h. Render only; PLACEHOLDERS.md "Correction smoothing".
#include "game/net_smooth.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <unordered_map>
#include <vector>

#include "game/netplay.h"
#include "game/runtime.h"

namespace game {
namespace {

// The fade's time constant: a jump is at 5% after three of them (about 120 ms, six frames at 50 fps).
constexpr float kFadeMs = 40.0f;
// A jump longer than this (five fighter radii: a respawn, a throw's teleport, a clock reset) is
// drawn at once, as before.
constexpr float kSnap = 300.0f;

struct Fighter {
	GameObject *obj = nullptr;
	std::array<float, 3> offset{0, 0, 0};
	std::array<float, 3> before{0, 0, 0};
	bool had_before = false;
};

struct Smooth {
	std::unordered_map<uint32_t, Fighter> fighters;
	int depth = 0;
	bool drawing = false;
};

// Keyed by the World's address. A destroyed World's entry stays until a later World at the same
// address runs net_smooth_frame, which drops entries whose objects are gone: harmless, as nothing
// reads an entry without checking its object against World::object.
std::unordered_map<const World *, Smooth> g_smooth;

int g_forced = -1;  // net_smooth_force_enabled; -1 reads OPENBG_NET_SMOOTH

// OPENBG_NET_SMOOTH=0 draws corrections at once (comparing).
bool enabled() {
	static const bool env = [] {
		const char *e = getenv("OPENBG_NET_SMOOTH");
		return !e || strcmp(e, "0") != 0;
	}();
	return g_forced >= 0 ? g_forced != 0 : env;
}

bool live(World &w, const Fighter &f, uint32_t h) { return w.object(h) == f.obj; }

// The scene's spawned fighters, by our own walk of its roots: World::scene_objects() would fill
// its cache at a moment the simulation does not, and the smoothing must change nothing there.
void each_fighter(World &w, const std::function<void(GameObject *)> &f) {
	std::vector<GameObject *> todo(w.scene_roots.rbegin(), w.scene_roots.rend());
	while (!todo.empty()) {
		GameObject *o = todo.back();
		todo.pop_back();
		if (!o) continue;
		if (o->fighter) {
			if (o->spawned) f(o);
			continue;  // nothing under a fighter is one
		}
		todo.insert(todo.end(), o->children.rbegin(), o->children.rend());
	}
}

}  // namespace

void net_smooth_begin(World &w) {
	if (!enabled() || net_role(w) == NetRole::None) return;
	Smooth &s = g_smooth[&w];
	// Nothing ticks while a frame is drawn; were it to, the places now carry the offsets: skip.
	if (s.drawing) return;
	if (s.depth++ > 0) return;
	for (auto &[h, f] : s.fighters) f.had_before = false;
	each_fighter(w, [&](GameObject *o) {
		Fighter &f = s.fighters[o->handle];
		if (f.obj != o) f = Fighter{o};
		f.before = o->local.t;
		f.had_before = true;
	});
}

void net_smooth_end(World &w) {
	auto it = g_smooth.find(&w);
	if (it == g_smooth.end() || it->second.depth == 0) return;
	Smooth &s = it->second;
	if (s.drawing || --s.depth > 0) return;
	for (auto &[h, f] : s.fighters) {
		if (!f.had_before) continue;
		f.had_before = false;
		if (!live(w, f, h) || !f.obj->spawned) continue;
		std::array<float, 3> jump, total;
		float j2 = 0, t2 = 0;
		for (int k = 0; k < 3; ++k) {
			jump[k] = f.before[k] - f.obj->local.t[k];
			total[k] = f.offset[k] + jump[k];
			j2 += jump[k] * jump[k];
			t2 += total[k] * total[k];
		}
		if (j2 > kSnap * kSnap || t2 > kSnap * kSnap) f.offset = {0, 0, 0};
		else f.offset = total;
	}
}

void net_smooth_frame(World &w, float ms) {
	auto it = g_smooth.find(&w);
	if (it == g_smooth.end()) return;
	Smooth &s = it->second;
	const float keep = std::exp(-std::max(ms, 0.0f) / kFadeMs);
	for (auto f = s.fighters.begin(); f != s.fighters.end();) {
		if (!live(w, f->second, f->first) || net_role(w) == NetRole::None) {
			f = s.fighters.erase(f);
			continue;
		}
		float o2 = 0;
		for (float &v : f->second.offset) v *= keep, o2 += v * v;
		if (o2 < 0.01f * 0.01f) f->second.offset = {0, 0, 0};
		++f;
	}
	if (s.fighters.empty() && s.depth == 0) g_smooth.erase(it);
}

std::array<float, 3> net_smooth_offset(World &w, const GameObject *o) {
	auto it = g_smooth.find(&w);
	if (!o || it == g_smooth.end()) return {0, 0, 0};
	auto f = it->second.fighters.find(o->handle);
	if (f == it->second.fighters.end() || f->second.obj != o) return {0, 0, 0};
	return f->second.offset;
}

void net_smooth_force_enabled(int on) { g_forced = on; }

size_t net_smooth_tracked(World &w) {
	auto it = g_smooth.find(&w);
	return it == g_smooth.end() ? 0 : it->second.fighters.size();
}

NetSmoothDraw::NetSmoothDraw(World &w) : w_(w) {
	auto it = g_smooth.find(&w);
	if (it == g_smooth.end() || it->second.drawing) return;
	it->second.drawing = true;
	owner_ = true;
	for (auto &[h, f] : it->second.fighters) {
		if (!live(w, f, h) || f.offset == std::array<float, 3>{0, 0, 0}) continue;
		saved_.push_back({h, f.obj, f.obj->local.t});
		for (int k = 0; k < 3; ++k) f.obj->local.t[k] += f.offset[k];
	}
}

NetSmoothDraw::~NetSmoothDraw() {
	// Only the places this guard changed, each back exactly as it was.
	for (const Saved &sv : saved_) {
		if (w_.object(sv.handle) == sv.obj) sv.obj->local.t = sv.place;
	}
	if (!owner_) return;
	if (auto it = g_smooth.find(&w_); it != g_smooth.end()) it->second.drawing = false;
}

}  // namespace game
