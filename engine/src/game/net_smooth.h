// Correction smoothing online (not the original's; PLACEHOLDERS.md "Correction smoothing").
//
// A received state that a machine takes in the past restores and re-simulates its owner, and a
// fighter can come out of that somewhere else than where it was drawn the frame before: the
// guest's own fighter is pulled back, the other machine's jumps ahead. The simulation keeps the
// new place; only the drawing eases into it. Each fighter's jump joins a drawn offset (old place
// minus new) that fades over about 120 ms, and is added to the fighter's place for the draw only.
// Hit tests, physics, scripts and the network states never see it.
#pragma once

#include <array>

namespace game {

struct GameObject;
class World;

// Around anything that may move fighters by a rollback (the fixups, the deferred SetTime of
// restored creatures): their places before, then each one's jump into its offset. Nested calls
// count as one. Online only; a no-op otherwise.
void net_smooth_begin(World &w);
void net_smooth_end(World &w);

// Once per frame, before World::tick: the offsets fade by `ms` of real time.
void net_smooth_frame(World &w, float ms);

// The fighter's drawn offset (zero when it has none).
std::array<float, 3> net_smooth_offset(World &w, const GameObject *o);

// While one lives, each smoothed fighter's local place carries its offset; the exact places come
// back when it goes. Only for drawing: nothing may tick in between.
class NetSmoothDraw {
public:
	explicit NetSmoothDraw(World &w);
	~NetSmoothDraw();
	NetSmoothDraw(const NetSmoothDraw &) = delete;
	NetSmoothDraw &operator=(const NetSmoothDraw &) = delete;

private:
	World &w_;
};

}  // namespace game
