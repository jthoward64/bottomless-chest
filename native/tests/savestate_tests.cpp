// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/SaveState.h"

using namespace Fx;

namespace
{
	SaveState Sample()
	{
		SaveState s;
		s.tree = TreeOf(R"({"preset":"vanilla","nodes":[{"name":"A","storage":true,"children":[{"name":"B","storage":true}]}]})");
		s.storages = { { "a", 0xFF000801 }, { "a/b", 0xFF000802 } };
		s.sortingChest = 0xFF000803;
		s.depositBox = 0xFF000804;
		s.viewBox = 0xFF000805;
		s.placedChests = { 0x05000ABC, 0xFF000ABD };
		s.keep = { { "Skyrim.esm|0x3EADD", 10 }, { "0xFF001234", 1 } };
		s.sortPrompt = SortPrompt::kNever;
		s.allowCells = { "Skyrim.esm|0x165A7" };
		s.allowLocations = { "Mod.esp|0x801", "Mod.esp|0x802" };
		s.editorOpen = true;
		s.collapsed = { "a" };
		s.chestModel = "noble";
		s.chestsTurned = true;
		s.confirmStore = false;
		s.neverStore = { "Skyrim.esm|0xA", "Mod.esp|0x801" };
		s.hotkeys = { { "quickStore", { 0, 0x2F } }, { "open", { 2, 0x1000 } } };
		s.followers = { { "Skyrim.esm|0xA" }, { { "Skyrim.esm|0x3EADD", 3 } } };
		s.followerOwn = { { "Skyrim.esm|0xA2C94", { {}, { { "Skyrim.esm|0x1397E", 1 } } } } };
		return s;
	}

	void CheckSame(const SaveState& a, const SaveState& b)
	{
		CHECK(ToJson(a.tree) == ToJson(b.tree));
		CHECK(a.storages == b.storages);
		CHECK(a.sortingChest == b.sortingChest);
		CHECK(a.depositBox == b.depositBox);
		CHECK(a.viewBox == b.viewBox);
		CHECK(a.hotkeys == b.hotkeys);
		CHECK(a.confirmStore == b.confirmStore);
		CHECK(a.followers == b.followers);
		CHECK(a.followerOwn == b.followerOwn);
		CHECK(a.placedChests == b.placedChests);
		CHECK(a.keep == b.keep);
		CHECK(a.sortPrompt == b.sortPrompt);
		CHECK(a.allowCells == b.allowCells);
		CHECK(a.allowLocations == b.allowLocations);
		CHECK(a.editorOpen == b.editorOpen);
		CHECK(a.collapsed == b.collapsed);
		CHECK(a.chestModel == b.chestModel);
		CHECK(a.chestsTurned == b.chestsTurned);
		CHECK(a.neverStore == b.neverStore);
	}
}

TEST_CASE("save state: sort prompt text both ways, unknown text reads as ask")
{
	for (const auto p : { SortPrompt::kAsk, SortPrompt::kAlways, SortPrompt::kNever }) {
		CHECK(ParseSortPrompt(ToString(p)) == p);
	}
	CHECK(std::string(ToString(SortPrompt::kAlways)) == "always");
	CHECK(ParseSortPrompt("ALWAYS") == SortPrompt::kAsk);
	CHECK(ParseSortPrompt("") == SortPrompt::kAsk);
	CHECK(ParseSortPrompt("sometimes") == SortPrompt::kAsk);
}

TEST_CASE("save state: every field survives a JSON round trip, including through text")
{
	const auto original = Sample();
	SaveState  back;
	CHECK(FromJson(ToJson(original), back).empty());
	CheckSame(original, back);
	SaveState fromText;
	CHECK(FromJson(json::parse(ToJson(original).dump()), fromText).empty());
	CheckSame(original, fromText);
}

TEST_CASE("save state: a fresh state round-trips and missing fields take defaults")
{
	SaveState back = Sample();
	CHECK(FromJson(ToJson(SaveState{}), back).empty());
	CheckSame(SaveState{}, back);
	SaveState empty = Sample();
	CHECK(FromJson(json::object(), empty).empty());
	CheckSame(SaveState{}, empty);
	CHECK(empty.tree.nodes.empty());
	CHECK(empty.sortPrompt == SortPrompt::kAsk);
}

TEST_CASE("save state: FromJson replaces, never merges with, what was there")
{
	SaveState s = Sample();
	CHECK(FromJson(json::parse(R"({"storages":{"x":1}})"), s).empty());
	CHECK(s.storages.size() == 1u);
	CHECK(s.keep.empty());
	CHECK(s.sortingChest == 0u);
}

TEST_CASE("save state: input that is not an object resets the state and says so")
{
	for (const auto bad : { "[]", "null", "5", "\"x\"" }) {
		INFO(bad);
		SaveState s = Sample();
		CHECK(FromJson(json::parse(bad), s).size() == 1u);
		CheckSame(SaveState{}, s);
	}
}

TEST_CASE("save state: categories that no longer parse are dropped, keeping every storage")
{
	auto j = ToJson(Sample());
	j["tree"] = json::parse(R"({"nodes":[{"name":"A","match":{"bogus":1}}]})");
	SaveState  s;
	const auto problems = FromJson(j, s);
	REQUIRE(problems.size() == 1u);
	CHECK(problems[0].starts_with("tree: "));
	CHECK(s.tree.nodes.empty());
	CHECK(s.storages == Sample().storages);
	CHECK(s.sortingChest == Sample().sortingChest);
	CHECK(s.keep == Sample().keep);
	CHECK(s.sortPrompt == SortPrompt::kNever);
}

TEST_CASE("save state: one bad field costs only that field")
{
	for (const auto& [key, value] : std::vector<std::pair<std::string, std::string>>{
			 { "tree", R"({"nodes":[{"name":"A"},{"name":"a"}]})" },
			 { "tree", "7" },
			 { "storages", "\"x\"" },
			 { "sortingChest", "\"x\"" },
			 { "depositBox", "-1" },
			 { "viewBox", "true" },
			 { "placedChests", "[1, -2]" },
			 { "keep", "3" },
			 { "sortPrompt", "3" },
			 { "allowCells", "\"Skyrim.esm|0x1\"" },
			 { "allowLocations", "true" },
			 { "editorOpen", "\"yes\"" },
			 { "collapsed", "3" },
			 { "chestModel", "3" },
			 { "chestsTurned", "\"yes\"" },
			 { "confirmStore", "1" },
			 { "neverStore", "5" },
			 { "hotkeys", "3" },
			 { "followers", R"({"keep":{"x":0}})" },
			 { "followerOwn", "true" },
		 }) {
		INFO(key << " = " << value);
		auto j = ToJson(Sample());
		j[key] = json::parse(value);
		SaveState  s;
		const auto problems = FromJson(j, s);
		REQUIRE(problems.size() == 1u);
		CHECK(problems[0].starts_with(key + ": "));
		auto expected = ToJson(Sample());
		expected[key] = ToJson(SaveState{})[key];
		CHECK(ToJson(s) == expected);
	}
}

TEST_CASE("save state: one bad entry in a map or list costs only that entry")
{
	const auto j = json::parse(R"({
		"storages": {"good": 2048, "text": "x", "negative": -1, "fraction": 1.5, "huge": 4294967296, "max": 4294967295},
		"keep": {"Skyrim.esm|0x1": 3, "zero": 0, "negative": -2, "text": "many"},
		"allowCells": ["A.esp|0x1", 5, "B.esp|0x2"],
		"allowLocations": [null]
	})");
	SaveState  s;
	const auto problems = FromJson(j, s);
	CHECK(problems.size() == 9u);
	CHECK(s.storages == std::unordered_map<std::string, std::uint32_t>{ { "good", 2048u }, { "max", 0xFFFFFFFFu } });
	CHECK(s.keep == std::map<std::string, std::int32_t>{ { "Skyrim.esm|0x1", 3 } });
	CHECK(s.allowCells == std::vector<std::string>{ "A.esp|0x1", "B.esp|0x2" });
	CHECK(s.allowLocations.empty());
	for (const auto& p : problems) {
		INFO(p);
		CHECK((p.starts_with("storages ") || p.starts_with("keep ") || p.starts_with("allowCells ") || p.starts_with("allowLocations ")));
	}
}

TEST_CASE("save state: unknown fields are ignored, so newer saves still load")
{
	auto j = ToJson(Sample());
	j["fromTheFuture"] = json::array({ 1, 2 });
	SaveState s;
	CHECK(FromJson(j, s).empty());
	CheckSame(Sample(), s);
}

TEST_CASE("save state: an older save's single placed chest becomes the list")
{
	auto j = ToJson(Sample());
	j.erase("placedChests");
	j["placedChest"] = 0xFF000777u;
	SaveState s;
	CHECK(FromJson(j, s).empty());
	CHECK(s.placedChests == std::vector<std::uint32_t>{ 0xFF000777 });
	j["placedChest"] = 0u;
	SaveState none;
	CHECK(FromJson(j, none).empty());
	CHECK(none.placedChests.empty());
	j["placedChest"] = 1.5;
	SaveState bad;
	CHECK(FromJson(j, bad).size() == 1u);
}

TEST_CASE("save state: remapping resolves plugin refs and keeps runtime and empty refs")
{
	SaveState s;
	s.storages = { { "a", 0xFF000801 }, { "b", 0x05000900 }, { "c", 0x06000901 } };
	s.sortingChest = 0;
	s.depositBox = 0x05000902;
	s.viewBox = 0x05000903;
	s.placedChests = { 0xFF000999, 0x05000904, 0x06000905 };
	std::vector<std::uint32_t> asked;
	RemapRefs(s, [&](std::uint32_t id) {
		asked.push_back(id);
		return (id >> 24) == 0x06 ? 0u : (id & 0x00FFFFFF) | 0x07000000;
	});
	CHECK(s.storages.at("a") == 0xFF000801u);
	CHECK(s.storages.at("b") == 0x07000900u);
	CHECK(s.storages.at("c") == 0u);
	CHECK(s.sortingChest == 0u);
	CHECK(s.depositBox == 0x07000902u);
	CHECK(s.viewBox == 0x07000903u);
	CHECK(s.placedChests == std::vector<std::uint32_t>{ 0xFF000999, 0x07000904 });
	std::ranges::sort(asked);
	CHECK(asked == (std::vector<std::uint32_t>{ 0x05000900, 0x05000902, 0x05000903, 0x05000904, 0x06000901, 0x06000905 }));
}

TEST_CASE("save state: never store defaults to septims and lockpicks, and a saved list, even empty, replaces them")
{
	CHECK(SaveState{}.neverStore == std::vector<std::string>{ "Skyrim.esm|0xF", "Skyrim.esm|0xA" });
	SaveState s;
	CHECK(FromJson(json::parse(R"({"storages":{}})"), s).empty());
	CHECK(s.neverStore == SaveState{}.neverStore);
	CHECK(FromJson(json::parse(R"({"neverStore":[]})"), s).empty());
	CHECK(s.neverStore.empty());
	CHECK(FromJson(json::parse(R"({"neverStore":["A.esp|0x1",7]})"), s).size() == 1u);
	CHECK(s.neverStore == std::vector<std::string>{ "A.esp|0x1" });
}

TEST_CASE("save state: a hotkey for an unknown action, or without a device and id, is dropped alone")
{
	auto j = ToJson(Sample());
	j["hotkeys"]["dance"] = { { "device", 0 }, { "id", 1 } };
	j["hotkeys"]["storeAll"] = { { "device", 0 } };
	SaveState  s;
	const auto problems = FromJson(j, s);
	CHECK(problems.size() == 2u);
	CHECK(s.hotkeys == Sample().hotkeys);
	CHECK(SaveState{}.hotkeys.empty());
	CHECK(SaveState{}.confirmStore);
}

TEST_CASE("save state: one follower's bad rules are dropped alone")
{
	auto j = ToJson(Sample());
	j["followerOwn"]["Mod.esp|0x1"] = { { "keep", { { "x", -2 } } } };
	SaveState  s;
	const auto problems = FromJson(j, s);
	CHECK(problems.size() == 1u);
	CHECK(s.followerOwn == Sample().followerOwn);
}

TEST_CASE("follower rules: shared and own combine, the higher keep count winning")
{
	const ItemRules shared{ { "A", "B" }, { { "P", 5 }, { "Q", 1 } } };
	const ItemRules own{ { "B", "C" }, { { "P", 2 }, { "Q", 4 }, { "R", 1 } } };
	const auto      m = MergeRules(shared, &own);
	CHECK(m.neverStore == std::vector<std::string>{ "A", "B", "C" });
	CHECK(m.keep == std::map<std::string, std::int32_t>{ { "P", 5 }, { "Q", 4 }, { "R", 1 } });
	CHECK(MergeRules(shared, nullptr) == shared);
	CHECK(MergeRules({}, &own) == own);
}
