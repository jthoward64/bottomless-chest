// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/FormRef.h"
#include "core/Search.h"

using namespace Fx;

TEST_CASE("search: plain text is a lowercased, trimmed name search")
{
	const auto q = ParseQuery("  Iron Sword\t");
	CHECK(q.kind == Query::Kind::kName);
	CHECK(q.text == "iron sword");
	CHECK(q.valid);
}

TEST_CASE("search: empty or blank input is invalid")
{
	CHECK(!ParseQuery("").valid);
	CHECK(!ParseQuery("   \t ").valid);
}

TEST_CASE("search: unknown prefixes are part of the name")
{
	const auto q = ParseQuery("Note: Hello");
	CHECK(q.kind == Query::Kind::kName);
	CHECK(q.text == "note: hello");
	CHECK(ParseQuery("dbg").kind == Query::Kind::kName);
	CHECK(ParseQuery(":x").kind == Query::Kind::kName);
}

TEST_CASE("search: prefixes are case-insensitive and their text is trimmed and lowercased")
{
	auto q = ParseQuery("KWD:  WeapTypeSword ");
	CHECK(q.kind == Query::Kind::kKeyword);
	CHECK(q.text == "weaptypesword");
	q = ParseQuery("EditorID:IronSword");
	CHECK(q.kind == Query::Kind::kEditorId);
	CHECK(q.text == "ironsword");
	CHECK(!ParseQuery("kwd:").valid);
	CHECK(!ParseQuery("editorid:  ").valid);
}

TEST_CASE("search: dbg is valid with or without narrowing text")
{
	auto q = ParseQuery("dbg:");
	CHECK(q.kind == Query::Kind::kDisplay);
	CHECK(q.valid);
	CHECK(q.text.empty());
	q = ParseQuery("DBG: Amulet");
	CHECK(q.valid);
	CHECK(q.text == "amulet");
}

TEST_CASE("search: baseid takes hex with or without 0x, alone or plugin-qualified")
{
	auto q = ParseQuery("baseid:0x12EB7");
	CHECK((q.kind == Query::Kind::kBaseId && q.valid));
	CHECK(q.id == 0x12EB7u);
	CHECK(q.text.empty());
	q = ParseQuery("baseid:12eb7");
	CHECK((q.valid && q.id == 0x12EB7u));
	q = ParseQuery("BaseID: Skyrim.esm | 0X12EB7 ");
	CHECK(q.valid);
	CHECK(q.text == "skyrim.esm");
	CHECK(q.id == 0x12EB7u);
}

TEST_CASE("search: malformed base ids are invalid")
{
	for (const auto bad : { "baseid:", "baseid:0x", "baseid:zz", "baseid:12 34", "baseid:Skyrim.esm|", "baseid:Skyrim.esm|0xG", "baseid:123456789", "baseid:-1" }) {
		INFO(bad);
		CHECK_FALSE(ParseQuery(bad).valid);
	}
}

TEST_CASE("search: an unqualified base id matches the runtime or the local id")
{
	const auto q = ParseQuery("baseid:12EB7");
	CHECK(MatchesBaseId(q, 0x00012EB7, 0x12EB7, "Skyrim.esm"));
	CHECK(MatchesBaseId(q, 0x05012EB7, 0x12EB7, "Other.esp"));
	CHECK(!MatchesBaseId(q, 0x00012EB8, 0x12EB8, "Skyrim.esm"));
	const auto runtime = ParseQuery("baseid:0x05012EB7");
	CHECK(MatchesBaseId(runtime, 0x05012EB7, 0x12EB7, "Other.esp"));
	CHECK(!MatchesBaseId(runtime, 0x00012EB7, 0x12EB7, "Skyrim.esm"));
}

TEST_CASE("search: a plugin-qualified base id needs both the plugin and the local id")
{
	const auto q = ParseQuery("baseid:skyrim.ESM|12EB7");
	CHECK(MatchesBaseId(q, 0x00012EB7, 0x12EB7, "Skyrim.esm"));
	CHECK(!MatchesBaseId(q, 0x05012EB7, 0x12EB7, "Other.esp"));
	CHECK(!MatchesBaseId(q, 0x00012EB7, 0x12EB8, "Skyrim.esm"));
	const auto light = ParseQuery("baseid:Light.esp|0x801");
	CHECK(MatchesBaseId(light, 0xFE001801, 0x801, "Light.esp"));
}

TEST_CASE("form refs: hex ids parse strictly")
{
	CHECK(ParseHexId("12EB7") == std::optional<std::uint32_t>(0x12EB7));
	CHECK(ParseHexId("0x12eb7") == std::optional<std::uint32_t>(0x12EB7));
	CHECK(ParseHexId("0XFFFFFFFF") == std::optional<std::uint32_t>(0xFFFFFFFF));
	CHECK(ParseHexId("0") == std::optional<std::uint32_t>(0));
	for (const auto bad : { "", "0x", "x12", "12 ", " 12", "1G", "100000000", "-1", "+1", "0x-1" }) {
		INFO(bad);
		CHECK_FALSE(ParseHexId(bad).has_value());
	}
}

TEST_CASE("form refs: Plugin|id and bare ids")
{
	auto r = ParseFormRef("Skyrim.esm|0x12EB7");
	CHECK(r.has_value());
	CHECK(std::string(r->plugin) == "Skyrim.esm");
	CHECK(r->id == 0x12EB7u);
	r = ParseFormRef("My Mod.esp|800");
	CHECK((r && r->plugin == "My Mod.esp" && r->id == 0x800u));
	r = ParseFormRef("0xFF000ABC");
	CHECK((r && r->plugin.empty() && r->id == 0xFF000ABCu));
	for (const auto bad : { "", "|0x1", "Skyrim.esm|", "Skyrim.esm|zz", "Skyrim.esm|0x1|0x2", "Skyrim.esm", "nope" }) {
		INFO(bad);
		CHECK_FALSE(ParseFormRef(bad).has_value());
	}
}

TEST_CASE("form refs: formatting round-trips through parsing")
{
	CHECK(FormatFormRef("Skyrim.esm", 0x12EB7) == "Skyrim.esm|0x12EB7");
	CHECK(FormatFormRef("", 0xFF000ABC) == "0xFF000ABC");
	CHECK(FormatFormRef("A.esp", 0) == "A.esp|0x0");
	for (const auto& [plugin, id] : std::vector<std::pair<std::string, std::uint32_t>>{ { "Skyrim.esm", 0x12EB7 }, { "", 0xFF001234 }, { "X.esl", 0x801 } }) {
		const auto text = FormatFormRef(plugin, id);
		const auto back = ParseFormRef(text);
		CHECK((back && back->plugin == plugin && back->id == id));
	}
}

TEST_CASE("form refs: local ids strip the load order index, keeping 12 bits for light plugins")
{
	CHECK(LocalId(0x00012EB7) == 0x12EB7u);
	CHECK(LocalId(0x05ABCDEF) == 0xABCDEFu);
	CHECK(LocalId(0xFE001801) == 0x801u);
	CHECK(LocalId(0xFE123FFF) == 0xFFFu);
	CHECK(LocalId(0xFF000ABC) == 0x000ABCu);
}

TEST_CASE("search: typo tolerance allows one slip in 4 to 7 letters, two from 8, none below")
{
	CHECK(FuzzyMatch("ebony sword", "ebny"));
	CHECK(FuzzyMatch("ebony sword", "ebnoy"));
	CHECK(FuzzyMatch("ebony sword", "sowrd ebony"));
	CHECK(FuzzyMatch("daedric battleaxe", "battlaxee"));
	CHECK(FuzzyMatch("daedric battleaxe", "daed"));
	CHECK(FuzzyMatch("glass dagger", "glas"));
	CHECK(!FuzzyMatch("iron sword", "irn"));
	CHECK(!FuzzyMatch("iron sword", "ebny"));
	CHECK(!FuzzyMatch("ebony sword", "ebny mace"));
	CHECK(!FuzzyMatch("daedric battleaxe", "bttlxxe"));
	CHECK(!FuzzyMatch("iron sword", ""));
	CHECK(!FuzzyMatch("", "iron"));
}

TEST_CASE("search: set filters keep only hits with those flags")
{
	SearchHit plain{ .name = "Iron Sword" };
	SearchHit magic{ .name = "Iron Sword of Embers", .enchanted = true, .stolen = true };
	SearchOptions none;
	CHECK(PassesFilters(plain, none));
	CHECK(PassesFilters(magic, none));
	SearchOptions ench{ .enchanted = true };
	CHECK(!PassesFilters(plain, ench));
	CHECK(PassesFilters(magic, ench));
	SearchOptions both{ .enchanted = true, .stolen = true };
	CHECK(PassesFilters(magic, both));
	CHECK(!PassesFilters(SearchHit{ .enchanted = true }, both));
	SearchOptions stolen{ .stolen = true };
	CHECK(PassesFilters(magic, stolen));
}

TEST_CASE("search: sorting by name ignores case; by value or weight puts the highest first; by mod follows form ids; name breaks ties")
{
	std::vector<SearchHit> hits{
		{ .formID = 0x02000801, .name = "b", .value = 5, .weight = 1.0f },
		{ .formID = 0x00012EB7, .name = "A", .value = 50, .weight = 1.0f },
		{ .formID = 0x02000801, .name = "c", .value = 5, .weight = 9.0f },
	};
	auto names = [&] {
		std::vector<std::string> out;
		for (const auto& h : hits) {
			out.push_back(h.name);
		}
		return out;
	};
	SortHits(hits, ParseSort("name"));
	CHECK(names() == std::vector<std::string>{ "A", "b", "c" });
	SortHits(hits, ParseSort("value"));
	CHECK(names() == std::vector<std::string>{ "A", "b", "c" });
	SortHits(hits, ParseSort("weight"));
	CHECK(names() == std::vector<std::string>{ "c", "A", "b" });
	SortHits(hits, ParseSort("mod"));
	CHECK(names() == std::vector<std::string>{ "A", "b", "c" });
	CHECK(ParseSort("nonsense") == SearchOptions::Sort::kName);
}
