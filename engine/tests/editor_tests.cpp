// The content editor's pilot path, on the game's Data folder: new pilot (a copy of Lucas) ->
// edit every field -> import a photo -> save -> reopen -> the same fields, and the engine's own
// readers see the add-on's pilot through OPENBG_ADDONS. Usage: editor-tests <Data dir>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iterator>

#include "addon.h"
#include "content.h"
#include "de/image.h"
#include "de/scene.h"
#include "game/descriptions.h"
#include "game/runtime.h"
#include "image_io.h"
#include "pilot.h"
#include "validate.h"

namespace fs = std::filesystem;

static int failures = 0;

#define CHECK(cond)                                                                   \
	do {                                                                              \
		if (!(cond)) {                                                                \
			fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
			++failures;                                                               \
		}                                                                             \
	} while (0)

static std::vector<uint8_t> read_file(const fs::path &p) {
	std::ifstream f(p, std::ios::binary);
	return {std::istreambuf_iterator<char>(f), {}};
}

static void set_env(const char *name, const std::string &value) {
#ifdef _WIN32
	_putenv_s(name, value.c_str());
#else
	setenv(name, value.c_str(), 1);
#endif
}

static ed::RgbaImage gradient(int w, int h) {
	ed::RgbaImage img;
	img.width = w, img.height = h;
	for (int y = 0; y < h; ++y) {
		for (int x = 0; x < w; ++x) {
			img.rgba.insert(img.rgba.end(), {uint8_t(x * 255 / (w - 1)), uint8_t(y * 255 / (h - 1)), 128, 255});
		}
	}
	return img;
}

static const ed::BaseObject *base_named(const ed::BaseData &base, const char *cls, const char *name) {
	for (const ed::BaseObject *o : base.of_class(cls)) {
		if (o->name == name) return o;
	}
	return nullptr;
}

int main(int argc, char **argv) {
	if (argc < 2) {
		fprintf(stderr, "usage: %s <Data dir>\n", argv[0]);
		return 2;
	}
	const fs::path data = argv[1];
	ed::BaseData base(data);
	CHECK(base.files().size() > 10);
	auto names = ed::base_pilot_names(base);
	CHECK(std::find(names.begin(), names.end(), "Lucas") != names.end());

	fs::path tmp = fs::temp_directory_path() / ("openbg-editor-test-" + std::to_string(std::rand()) + std::to_string(time(nullptr)));
	fs::create_directories(tmp);
	const fs::path addon = tmp / "TestMod.DEObjects";

	// The base content index: every object in one type, the counts the 2.123 data has.
	{
		size_t sum = 0;
		for (int c = 0; c < ed::kCategoryCount; ++c) {
			size_t n = base.category(ed::Category(c)).size();
			printf("  %-12s %zu\n", ed::category_name(ed::Category(c)), n);
			sum += n;
		}
		CHECK(sum == base.object_count());
		CHECK(base.object_count() == 28337);
		CHECK(base.files().size() == 65);
		CHECK(base.category(ed::Category::Pilots).size() == 58);
		CHECK(base.category(ed::Category::Images).size() == 2251);
		CHECK(base.category(ed::Category::Sounds).size() == 255);
		CHECK(base.category(ed::Category::Scripts).size() == 288 + 255 + 286);
		CHECK(base.category(ed::Category::Arenas).size() == 26 + 25);
		for (int c = 0; c < ed::kCategoryCount; ++c) CHECK(!base.category(ed::Category(c)).empty());
		const ed::BaseObject *lucas = base_named(base, "Description\\Pilot", "Lucas");
		CHECK(lucas != nullptr);
		if (lucas) {
			const deo::File &f = base.model(lucas->file);
			bool listed = false;
			for (auto &field : ed::describe_object(base, f, lucas->index)) listed |= field.label == "Listed" && field.value == "yes";
			CHECK(listed);
			CHECK(!ed::guid_zero(ed::description_resource(f.objects[lucas->index])));
			size_t complete = 0;
			for (auto &o : f.objects) {
				bool ok = false;
				ed::decode_references(o.info.class_text(), o.references, f.objects.size(), f.guid_pool.size(), &ok);
				complete += ok;
			}
			CHECK(complete == f.objects.size());
		}
		const ed::BaseObject *script = base.category(ed::Category::Scripts).empty() ? nullptr : base.category(ed::Category::Scripts)[0];
		for (const ed::BaseObject *o : base.category(ed::Category::Scripts)) {
			if (o->class_path == "Behavior") {
				script = o;
				break;
			}
		}
		CHECK(script && script->class_path == "Behavior");
		if (script) CHECK(ed::behavior_source(base.model(script->file).objects[script->index]).find("// Behavior: ") == 0);
	}

	// The image codecs.
	ed::RgbaImage src = gradient(300, 200);
	ed::RgbaImage png = ed::decode_png(ed::encode_png(src.width, src.height, src.rgba));
	CHECK(png.width == 300 && png.height == 200 && png.rgba == src.rgba);

	ed::PilotData want;
	{
		auto p = ed::Project::create(base, addon);
		uint32_t made = ed::create_pilot(*p, "Lucas", "Jetta");
		ed::PilotObjects o = ed::pilot_objects(*p, made);
		CHECK(o.description >= 0 && o.bio >= 0 && o.photo >= 0);
		ed::PilotData d = ed::read_pilot(*p, o);
		CHECK(d.name == "Jetta" && d.listed && !d.locked);
		CHECK(d.stats[0] == 80 && d.stats[1] == 55 && d.stats[2] == 45 && d.stats[3] == 20);
		CHECK(!d.casts.empty());
		for (auto &issue : ed::validate(*p)) {
			if (issue.severity == ed::Issue::Error) fprintf(stderr, "validation: %s\n", issue.text.c_str());
			CHECK(issue.severity != ed::Issue::Error);
		}
		d.sex = ed::kFemale;
		d.bio = "A test pilot from the editor, caf\xc3\xa9 included.";
		d.stats = {91, 12, 33, 64};
		d.colours[0] = {1, 0, 0, 1};
		d.colours[1] = {0, 1, 0, 0};
		d.colours[2] = {0.25f, 0.5f, 0.75f, 0};
		d.weights = {0.5f, 0, 1};
		for (size_t t = 0; t < d.traits.size(); ++t) d.traits[t] = {uint8_t(t % 9), uint8_t(t % 6), uint8_t(t % 4)};
		d.locked = false, d.visible_when_locked = true;
		d.casts.clear();
		for (const char *cast : {"PilotSPLadder", "MultiplayerPilot"}) {
			const ed::BaseObject *c = base_named(base, "Description\\Cast", cast);
			CHECK(c != nullptr);
			if (c) d.casts.push_back(c->guid);
		}
		ed::write_pilot(*p, o, d);
		ed::import_photo(*p, o, src.width, src.height, src.rgba, "jetta_photo.png");
		want = ed::read_pilot(*p, o);
		CHECK(want.photo_source == "jetta_photo.png");
		d.photo_source = want.photo_source;
		CHECK(want == d);
		p->save();
	}

	{
		auto p = ed::Project::open(base, addon);
		auto pilots = ed::addon_pilots(*p);
		CHECK(pilots.size() == 1);
		if (pilots.empty()) return 1;
		ed::PilotObjects o = ed::pilot_objects(*p, pilots[0]);
		ed::PilotData got = ed::read_pilot(*p, o);
		CHECK(got == want);
		int w = 0, h = 0;
		auto px = ed::photo_rgba(*p, o, &w, &h);
		CHECK(w == 256 && h == 256 && px.size() == 256 * 256 * 4);
		if (px.size() == 256 * 256 * 4) CHECK(std::abs(int(px[(128 * 256 + 128) * 4]) - 127) <= 3);
		CHECK(p->bytes() == read_file(addon));
		int errors = 0;
		for (auto &issue : ed::validate(*p)) {
			if (issue.severity == ed::Issue::Error) fprintf(stderr, "validation: %s\n", issue.text.c_str()), ++errors;
		}
		CHECK(errors == 0);
	}

	// The engine's readers, with the add-on beside a data folder of Pilots and SharedObjects.
	{
		fs::path dir = tmp / "Data";
		fs::create_directories(dir);
		for (const char *f : {"Pilots.DEObjects", "SharedObjects.DEObjects"}) fs::copy_file(data / f, dir / f);
		set_env("OPENBG_ADDONS", addon.string());
		de::World world(dir);
		const de::ObjectsFile *mod = world.file("TestMod");
		CHECK(mod != nullptr);
		if (!mod) return 1;
		de::ObjectRef pilot, desc;
		for (uint32_t i = 0; i < mod->objects().size(); ++i) {
			if (mod->objects()[i].class_path == "Actor\\Creature\\Pilot") pilot = {mod, i};
			if (mod->objects()[i].class_path == "Description\\Pilot") desc = {mod, i};
		}
		CHECK(pilot && desc);
		if (!pilot || !desc) return 1;
		auto gp = game::read_pilot(*mod, pilot.info(), 0);
		CHECK(gp.has_value());
		if (gp) {
			CHECK(gp->name == "Jetta" && gp->sex == ed::kFemale);
			CHECK(gp->stats.power == 91 && gp->stats.agility == 12 && gp->stats.endurance == 33 && gp->stats.focus == 64);
			CHECK(gp->colours[2][1] == 0.5f);
			CHECK(gp->ai.at(0x408).level == 1 && gp->ai.at(0x688).level == 30 % 9);
		}
		game::DescriptionInfo di = game::read_description(world, desc);
		CHECK(di.listed && !di.locked_by_default && di.casts.size() == 2);
		for (auto &c : di.casts) CHECK(c && c.file == world.file("SharedObjects"));
		de::ObjectRef photo = game::pilot_photo(world, desc);
		CHECK(photo && photo.file == mod);
		if (photo) {
			de::Image img = de::read_image(*mod, photo.info());
			CHECK(img.width == 256 && img.height == 256 && img.channels.size() == 4);
		}
		std::vector<de::ObjectRef> bio;
		for (uint32_t c : de::ObjectsFile::children(mod->object_data(desc.info()))) bio.push_back({mod, c});
		CHECK(bio.size() == 1 && game::read_string_value(bio[0]) == "A test pilot from the editor, caf\xe9 included.");
		set_env("OPENBG_ADDONS", "");
	}

	// Scripted fields (--pilot-set, the console's set): every key, refusals, and the engine's reader.
	{
		auto p = ed::Project::create(base, tmp / "Scripted.DEObjects");
		uint32_t made = ed::create_pilot(*p, "General Brander", "Major Kreissack");
		ed::PilotObjects o = ed::pilot_objects(*p, made);
		ed::PilotData d = ed::read_pilot(*p, o);
		const std::pair<const char *, const char *> sets[] = {
		    {"sex", "female"},         {"bio", "Line one.\\nLine two."}, {"power", "70"},        {"agility", "65"},
		    {"endurance", "70"},       {"focus", "45"},                  {"colour1", "0.36,0.1,0.55"}, {"weight3", "1.5"},
		    {"locked", "on"},          {"visible", "yes"},               {"listed", "1"},         {"traits-from", "Raven"},
		    {"trait.AffinityGrapple", "Massive"}, {"trait.Special Moves", "7,3,2"}, {"Trait.affinitymercy", "0,0"},
		    {"cast-", "PilotSPLadder"}, {"cast+", "MultiplayerPilot"}, {"name", "Hans Kreissack"},
		};
		for (auto &[k, v] : sets) {
			try {
				ed::set_pilot_field(*p, d, k, v);
			} catch (const std::exception &ex) {
				fprintf(stderr, "set %s=%s: %s\n", k, v, ex.what());
				CHECK(false);
			}
		}
		const auto raven = ed::base_pilot_traits(base, "Raven");
		CHECK(d.name == "Hans Kreissack" && d.sex == ed::kFemale && d.bio == "Line one.\nLine two.");
		CHECK(d.stats[0] == 70 && d.stats[1] == 65 && d.stats[2] == 70 && d.stats[3] == 45);
		CHECK(std::abs(d.colours[0][2] - 0.55f) < 1e-6f && d.weights[2] == 1.5f);
		CHECK(d.locked && d.visible_when_locked && d.listed);
		CHECK(d.traits[13].level == 8 && d.traits[6] == (ed::PilotTrait{7, 3, 2}) && d.traits[29].level == 0 && d.traits[29].variation == 0);
		CHECK(d.traits[0] == raven[0] && d.traits[30] == raven[30]);
		const ed::BaseObject *mp = base_named(base, "Description\\Cast", "MultiplayerPilot");
		CHECK(mp && d.casts.size() == 1 && d.casts[0] == mp->guid);
		for (auto &[k, v] : std::vector<std::pair<const char *, const char *>>{{"power", "1001"}, {"power", "-1"}, {"power", "lots"}, {"sex", "robot"}, {"colour2", "1,1"},
		                                                                       {"trait.Nonsense", "4"}, {"trait.AffinityJump", "9"}, {"cast+", "NoSuchCast"},
		                                                                       {"locked", "maybe"}, {"traits-from", "Nobody"}, {"name", ""}, {"hair", "grey"}}) {
			bool refused = false;
			try {
				ed::set_pilot_field(*p, d, k, v);
			} catch (const deo::Error &) {
				refused = true;
			}
			if (!refused) fprintf(stderr, "set %s=%s was taken\n", k, v);
			CHECK(refused);
		}
		CHECK(d.stats[0] == 70 && d.name == "Hans Kreissack");
		ed::write_pilot(*p, o, d);
		ed::PilotData back = ed::read_pilot(*p, o);
		back.photo_source = d.photo_source;
		CHECK(back == d);
		auto bytes = p->bytes();
		de::ObjectsFile f(std::vector<uint8_t>(bytes.begin(), bytes.end()));
		for (auto &info : f.objects()) {
			if (info.class_path != "Actor\\Creature\\Pilot") continue;
			auto gp = game::read_pilot(f, info, 0);
			CHECK(gp && gp->stats.power == 70 && gp->stats.focus == 45 && gp->sex == ed::kFemale);
			if (gp) CHECK(gp->ai.at(0x588).level == 8 && gp->ai.at(0x4a8).level == 7 && gp->ai.at(0x668).level == 0);
		}
	}

	// Photo import weighs colours by alpha: what lies under transparent pixels never reaches the edges.
	{
		ed::RgbaImage cut;
		cut.width = cut.height = 512;
		for (int y = 0; y < 512; ++y) {
			for (int x = 0; x < 512; ++x) {
				uint8_t v = x >= 201 ? 255 : 0;  // red under the transparent part
				cut.rgba.insert(cut.rgba.end(), {255, v, v, v});
			}
		}
		for (int side : {256, 1024}) {
			auto px = ed::crop_square_resize(cut.width, cut.height, cut.rgba, side);
			int tinted = 0, edges = 0, dirty = 0;
			for (size_t i = 0; i < px.size(); i += 4) {
				if (px[i + 3] == 0) dirty += px[i] || px[i + 1] || px[i + 2];
				else tinted += px[i + 1] != 255 || px[i + 2] != 255, edges += px[i + 3] < 255;
			}
			CHECK(tinted == 0 && dirty == 0 && edges > 0);
		}
	}

	// Copy to a chosen, existing add-on: nothing is written before the user picks or creates
	// one, and the add-on's file changes only when saved.
	{
		fs::path dir = tmp / "chosen";
		fs::create_directories(dir);
		const fs::path chosen = dir / "Chosen.DEObjects";
		auto fresh = ed::Project::create(base, chosen);
		const ed::BaseObject *elizabeth = base_named(base, "Actor\\Creature\\Pilot", "Elizabeth");
		CHECK(elizabeth != nullptr);
		if (elizabeth) ed::create_pilot(*fresh, *elizabeth, "Unsaved");
		CHECK(fs::is_empty(dir));
		fresh.reset();
		CHECK(fs::is_empty(dir));
		ed::Project::create(base, chosen)->save();
		auto before = read_file(chosen);
		auto p = ed::Project::open(base, chosen);
		CHECK(ed::addon_pilots(*p).empty());
		if (elizabeth) {
			uint32_t made = ed::create_pilot(*p, *elizabeth, "Elizabeth Copy");
			CHECK(p->dirty());
			CHECK(read_file(chosen) == before);
			CHECK(!(p->file().objects[made].info.guid == elizabeth->guid));
			p->save();
			auto again = ed::Project::open(base, chosen);
			auto pilots = ed::addon_pilots(*again);
			CHECK(pilots.size() == 1);
			if (!pilots.empty()) {
				ed::PilotData d = ed::read_pilot(*again, ed::pilot_objects(*again, pilots[0]));
				CHECK(d.name == "Elizabeth Copy" && d.listed && !d.locked);
				CHECK(!(again->file().objects[pilots[0]].info.guid == elizabeth->guid));
			}
		}
	}

	// A bio for a pilot whose description has no PilotDescription (Li-Megui in the base data):
	// write_pilot makes one under the description, once.
	{
		auto p = ed::Project::create(base, tmp / "BioMod.DEObjects");
		uint32_t made = ed::create_pilot(*p, "Li-Megui", "Li-Megui Copy");
		ed::PilotObjects o = ed::pilot_objects(*p, made);
		CHECK(o.description >= 0 && o.bio < 0);
		auto bios_under_description = [&] {
			const ed::PilotObjects now = ed::pilot_objects(*p, made);
			std::vector<int> parents = ed::object_parents(p->file());
			int n = 0;
			for (size_t i = 0; i < p->file().objects.size(); ++i) {
				const auto &obj = p->file().objects[i];
				n += parents[i] == now.description && obj.info.class_text() == "Value\\String" && obj.info.name_text() == "PilotDescription";
			}
			return n;
		};
		CHECK(bios_under_description() == 0);
		ed::PilotData d = ed::read_pilot(*p, o);
		CHECK(d.bio.empty());
		d.bio = "Li-Megui teaches in her own temple.";
		ed::write_pilot(*p, o, d);
		ed::PilotObjects after = ed::pilot_objects(*p, made);
		CHECK(after.bio >= 0);
		CHECK(bios_under_description() == 1);
		CHECK(ed::read_pilot(*p, after).bio == "Li-Megui teaches in her own temple.");
		ed::PilotData d2 = ed::read_pilot(*p, after);
		d2.bio = "Her students guard the way.";
		ed::write_pilot(*p, after, d2);
		CHECK(bios_under_description() == 1);
		CHECK(ed::read_pilot(*p, ed::pilot_objects(*p, made)).bio == "Her students guard the way.");
	}

	std::error_code ec;
	fs::remove_all(tmp, ec);
	if (failures) {
		fprintf(stderr, "%d check(s) failed\n", failures);
		return 1;
	}
	printf("editor pilot path ok\n");
	return 0;
}
