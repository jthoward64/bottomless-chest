// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

using namespace Fx;

namespace
{
	// Owns the Match a CompiledMatch points at
	struct Compiled
	{
		std::unique_ptr<Match> m;
		std::unique_ptr<CompiledMatch> c;

		bool operator()(const Item& a_item) const { return c->Test(a_item.Facts()); }
	};

	Compiled C(const FakeGame& a_game, std::string_view a_json)
	{
		Compiled out;
		out.m = std::make_unique<Match>(ParseMatch(json::parse(a_json)));
		out.c = std::make_unique<CompiledMatch>(*out.m, a_game.MakeResolver());
		return out;
	}
}

TEST_CASE("match: the empty match accepts anything")
{
	FakeGame g;
	const auto any = C(g, "{}");
	CHECK(any(g.NewItem(ItemKind::kOther)));
	CHECK(any(g.NewItem(ItemKind::kWeapon).Enchanted().Stolen()));
}

TEST_CASE("match: formType")
{
	FakeGame g;
	const auto m = C(g, R"({"formType":["Weapon","Ammo"]})");
	CHECK(m(g.NewItem(ItemKind::kWeapon)));
	CHECK(m(g.NewItem(ItemKind::kAmmo)));
	CHECK(!m(g.NewItem(ItemKind::kArmor)));
	CHECK(!m(g.NewItem(ItemKind::kOther)));
}

TEST_CASE("match: keywords allOf needs every keyword, and fails if any does not exist")
{
	FakeGame g;
	g.Keyword("A");
	g.Keyword("B");
	const auto m = C(g, R"({"keywords":["A","B"]})");
	CHECK(m(g.NewItem(ItemKind::kMisc).Kw({ "A", "B", "Z" })));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Kw({ "A" })));
	CHECK(!m(g.NewItem(ItemKind::kMisc)));
	const auto missing = C(g, R"({"keywords":{"allOf":["A","NotInGame"]}})");
	CHECK(!missing(g.NewItem(ItemKind::kMisc).Kw({ "A" })));
}

TEST_CASE("match: keywords anyOf ignores keywords that do not exist, and fails when none do")
{
	FakeGame g;
	g.Keyword("A");
	const auto m = C(g, R"({"keywords":{"anyOf":["NotInGame","A"]}})");
	CHECK(m(g.NewItem(ItemKind::kMisc).Kw({ "A" })));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Kw({ "B" })));
	const auto none = C(g, R"({"keywords":{"anyOf":["Gone1","Gone2"]}})");
	CHECK(!none(g.NewItem(ItemKind::kMisc)));
	CHECK(!none(g.NewItem(ItemKind::kMisc).Kw({ "A" })));
}

TEST_CASE("match: keywords noneOf excludes, and ignores keywords that do not exist")
{
	FakeGame g;
	g.Keyword("Bad");
	const auto m = C(g, R"({"keywords":{"noneOf":["Bad","NotInGame"]}})");
	CHECK(m(g.NewItem(ItemKind::kMisc)));
	CHECK(m(g.NewItem(ItemKind::kMisc).Kw({ "Fine" })));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Kw({ "Fine", "Bad" })));
}

TEST_CASE("match: keyword lookup is by editor ID, case-insensitively in the game's index")
{
	FakeGame g;
	g.Keyword("VendorItemGem");
	const auto m = C(g, R"({"keywords":["vendoritemgem"]})");
	CHECK(m(g.NewItem(ItemKind::kMisc).Kw({ "VendorItemGem" })));
}

TEST_CASE("match: keywords allOf + anyOf + noneOf combine")
{
	FakeGame g;
	for (const auto k : { "A", "B", "C", "D" }) {
		g.Keyword(k);
	}
	const auto m = C(g, R"({"keywords":{"allOf":["A"],"anyOf":["B","C"],"noneOf":["D"]}})");
	CHECK(m(g.NewItem(ItemKind::kMisc).Kw({ "A", "C" })));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Kw({ "A" })));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Kw({ "B", "C" })));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Kw({ "A", "B", "D" })));
}

TEST_CASE("match: weaponType, armorType, alchemyType, bookType")
{
	FakeGame g;
	const auto w = C(g, R"({"weaponType":["Bow","Crossbow"]})");
	CHECK(w(g.NewItem(ItemKind::kWeapon).WeaponType(7)));
	CHECK(w(g.NewItem(ItemKind::kWeapon).WeaponType(9)));
	CHECK(!w(g.NewItem(ItemKind::kWeapon).WeaponType(1)));
	CHECK(!w(g.NewItem(ItemKind::kArmor)));
	const auto a = C(g, R"({"armorType":"Heavy"})");
	CHECK(a(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy)));
	CHECK(!a(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kLight)));
	CHECK(!a(g.NewItem(ItemKind::kWeapon)));
	const auto al = C(g, R"({"alchemyType":"Food"})");
	CHECK(al(g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood)));
	CHECK(!al(g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPoison)));
	const auto b = C(g, R"({"bookType":["SpellTome","SkillBook"]})");
	CHECK(b(g.NewItem(ItemKind::kBook).Book(BookKind::kSkillBook)));
	CHECK(!b(g.NewItem(ItemKind::kBook).Book(BookKind::kNote)));
	CHECK(!b(g.NewItem(ItemKind::kBook)));
}

TEST_CASE("match: slots anyOf, allOf and noneOf")
{
	FakeGame g;
	const auto any = C(g, R"({"slots":[46,56]})");
	CHECK(any(g.NewItem(ItemKind::kArmor).Slots({ 56 })));
	CHECK(any(g.NewItem(ItemKind::kArmor).Slots({ 46, 32 })));
	CHECK(!any(g.NewItem(ItemKind::kArmor).Slots({ 32 })));
	CHECK(!any(g.NewItem(ItemKind::kArmor)));
	const auto all = C(g, R"({"slots":{"allOf":[46,49]}})");
	CHECK(all(g.NewItem(ItemKind::kArmor).Slots({ 46, 49, 52 })));
	CHECK(!all(g.NewItem(ItemKind::kArmor).Slots({ 46 })));
	const auto none = C(g, R"({"slots":{"noneOf":[52]}})");
	CHECK(none(g.NewItem(ItemKind::kArmor).Slots({ 32 })));
	CHECK(none(g.NewItem(ItemKind::kMisc)));
	CHECK(!none(g.NewItem(ItemKind::kArmor).Slots({ 32, 52 })));
	const auto edge = C(g, R"({"slots":[30,61]})");
	CHECK(edge(g.NewItem(ItemKind::kArmor).Slots({ 61 })));
	CHECK(edge(g.NewItem(ItemKind::kArmor).Slots({ 30 })));
}

TEST_CASE("match: weight, value and value per weight ranges")
{
	FakeGame g;
	const auto w = C(g, R"({"weight":{"min":1,"max":5}})");
	CHECK(w(g.NewItem(ItemKind::kMisc).Weight(1)));
	CHECK(w(g.NewItem(ItemKind::kMisc).Weight(5)));
	CHECK(!w(g.NewItem(ItemKind::kMisc).Weight(0.5f)));
	CHECK(!w(g.NewItem(ItemKind::kMisc).Weight(5.5f)));
	const auto v = C(g, R"({"value":{"min":100}})");
	CHECK(v(g.NewItem(ItemKind::kMisc).Value(100)));
	CHECK(!v(g.NewItem(ItemKind::kMisc).Value(99)));
	const auto r = C(g, R"({"valuePerWeight":{"min":10}})");
	CHECK(r(g.NewItem(ItemKind::kMisc).Value(100).Weight(10)));
	CHECK(!r(g.NewItem(ItemKind::kMisc).Value(99).Weight(10)));
}

TEST_CASE("match: a weightless item has unbounded value per weight")
{
	FakeGame g;
	const auto cheap = C(g, R"({"valuePerWeight":{"max":2}})");
	const auto dear = C(g, R"({"valuePerWeight":{"min":1000000}})");
	const auto ring = g.NewItem(ItemKind::kArmor).Value(1).Weight(0);
	CHECK(!cheap(ring));
	CHECK(dear(ring));
}

TEST_CASE("match: enchanted, tempered and stolen match true and false exactly")
{
	FakeGame g;
	for (const auto& [field, set] : std::vector<std::pair<std::string, Item& (Item::*)(bool)>>{
			 { "enchanted", &Item::Enchanted }, { "tempered", &Item::Tempered }, { "stolen", &Item::Stolen } }) {
		const auto yes = C(g, "{\"" + field + "\":true}");
		const auto no = C(g, "{\"" + field + "\":false}");
		auto       on = g.NewItem(ItemKind::kWeapon);
		(on.*set)(true);
		const auto off = g.NewItem(ItemKind::kWeapon);
		CHECK(yes(on));
		CHECK(!yes(off));
		CHECK(no(off));
		CHECK(!no(on));
	}
}

TEST_CASE("match: name contains is case-insensitive and regex is ECMAScript, case-insensitive")
{
	FakeGame g;
	const auto c = C(g, R"({"name":"IRON"})");
	CHECK(c(g.NewItem(ItemKind::kWeapon).Name("Iron Sword")));
	CHECK(c(g.NewItem(ItemKind::kWeapon).Name("Glass and iron")));
	CHECK(!c(g.NewItem(ItemKind::kWeapon).Name("Steel Sword")));
	CHECK(!c(g.NewItem(ItemKind::kWeapon)));
	const auto r = C(g, R"({"name":{"regex":"^(iron|steel) (sword|dagger)$"}})");
	CHECK(r(g.NewItem(ItemKind::kWeapon).Name("Steel Dagger")));
	CHECK(!r(g.NewItem(ItemKind::kWeapon).Name("Steel Dagger of Fire")));
	const auto both = C(g, R"({"name":{"contains":"sword","regex":"^iron"}})");
	CHECK(both(g.NewItem(ItemKind::kWeapon).Name("Iron Sword")));
	CHECK(!both(g.NewItem(ItemKind::kWeapon).Name("Iron Dagger")));
	CHECK(!both(g.NewItem(ItemKind::kWeapon).Name("Steel Sword")));
}

TEST_CASE("match: an invalid regex that bypassed parsing never matches, and does not throw")
{
	FakeGame g;
	Match    m;
	m.nameRegex = "(unclosed";
	const CompiledMatch r(m, g.MakeResolver());
	CHECK(!r.Test(g.NewItem(ItemKind::kWeapon).Name("(unclosed").Facts()));
	CHECK(!r.Test(g.NewItem(ItemKind::kWeapon).Name("").Facts()));
}

TEST_CASE("match: plugin compares file names case-insensitively")
{
	FakeGame g;
	const auto m = C(g, R"({"plugin":["skyrim.ESM","Other.esp"]})");
	CHECK(m(g.NewItem(ItemKind::kMisc).Plugin("Skyrim.esm")));
	CHECK(m(g.NewItem(ItemKind::kMisc).Plugin("OTHER.ESP")));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Plugin("Update.esm")));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Plugin("")));
}

TEST_CASE("match: formId resolves plugin-relative ids against the load order")
{
	FakeGame g;
	g.Load("Mod.esp");
	const auto m = C(g, R"({"formId":["Skyrim.esm|0x12EB7","Mod.esp|800","Absent.esp|0x1","garbage","NoHex|","|0x5"]})");
	CHECK(m(g.NewItem(ItemKind::kWeapon).Form("Skyrim.esm", 0x12EB7)));
	CHECK(m(g.NewItem(ItemKind::kWeapon).Form("Mod.esp", 0x800)));
	CHECK(!m(g.NewItem(ItemKind::kWeapon).Form("Mod.esp", 0x801)));
	CHECK(!m(g.NewItem(ItemKind::kWeapon).Form("Update.esm", 0x12EB7)));
	const auto nothing = C(g, R"({"formId":"Absent.esp|0x1"})");
	CHECK(!nothing(g.NewItem(ItemKind::kWeapon)));
	const auto bare = C(g, R"({"formId":"0x12EB7"})");
	CHECK(!bare(g.NewItem(ItemKind::kWeapon).Form("Skyrim.esm", 0x12EB7)));
}

TEST_CASE("match: inList and notInList read list members at compile time")
{
	FakeGame g;
	g.Load("Lists.esp");
	const auto in1 = g.Form("Skyrim.esm", 0x10);
	const auto in2 = g.Form("Skyrim.esm", 0x11);
	g.SetList("Lists.esp", 0x800, { in1, in2 });
	g.SetList("Lists.esp", 0x801, { in2 });
	const auto m = C(g, R"({"inList":"Lists.esp|0x800","notInList":"Lists.esp|0x801"})");
	CHECK(m(g.NewItem(ItemKind::kMisc).Form("Skyrim.esm", 0x10)));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Form("Skyrim.esm", 0x11)));
	CHECK(!m(g.NewItem(ItemKind::kMisc).Form("Skyrim.esm", 0x12)));
	const auto either = C(g, R"({"inList":["Lists.esp|0x801","Lists.esp|0x999"]})");
	CHECK(either(g.NewItem(ItemKind::kMisc).Form("Skyrim.esm", 0x11)));
	const auto missingIn = C(g, R"({"inList":"Gone.esp|0x1"})");
	CHECK(!missingIn(g.NewItem(ItemKind::kMisc)));
	const auto missingOut = C(g, R"({"notInList":"Gone.esp|0x1"})");
	CHECK(missingOut(g.NewItem(ItemKind::kMisc)));
	g.SetList("Lists.esp", 0x801, {});
	CHECK(!m(g.NewItem(ItemKind::kMisc).Form("Skyrim.esm", 0x11)));
}

TEST_CASE("match: anyOf needs one alternative, nests, and combines with sibling conditions")
{
	FakeGame g;
	g.Keyword("K");
	const auto m = C(g, R"({"formType":"Armor","anyOf":[{"slots":[37]},{"keywords":["K"]},{"anyOf":[{"name":"boot"}]}]})");
	CHECK(m(g.NewItem(ItemKind::kArmor).Slots({ 37 })));
	CHECK(m(g.NewItem(ItemKind::kArmor).Kw({ "K" })));
	CHECK(m(g.NewItem(ItemKind::kArmor).Name("Fur Boots")));
	CHECK(!m(g.NewItem(ItemKind::kArmor).Slots({ 33 })));
	CHECK(!m(g.NewItem(ItemKind::kWeapon).Slots({ 37 })));
	const auto empty = C(g, R"({"anyOf":[]})");
	CHECK(empty(g.NewItem(ItemKind::kMisc)));
	const auto blank = C(g, R"({"anyOf":[{}]})");
	CHECK(blank(g.NewItem(ItemKind::kMisc)));
}

TEST_CASE("match: every condition must hold together")
{
	FakeGame g;
	g.Keyword("K");
	const auto m = C(g, R"({"formType":"Weapon","weaponType":"Sword","keywords":["K"],"value":{"min":10},"enchanted":true,"name":"blade"})");
	auto good = [&] { return g.NewItem(ItemKind::kWeapon).WeaponType(1).Kw({ "K" }).Value(10).Enchanted().Name("Blade"); };
	CHECK(m(good()));
	CHECK(!m(good().WeaponType(2)));
	CHECK(!m(good().Value(9)));
	CHECK(!m(good().Enchanted(false)));
	CHECK(!m(good().Name("Edge")));
	auto noKw = good();
	noKw.kw.clear();
	CHECK(!m(noKw));
}

TEST_CASE("match: dependency flags for caching")
{
	FakeGame g;
	CHECK(!C(g, R"({"formType":"Weapon","value":{"min":1}})").c->InstanceDependent());
	for (const auto j : { R"({"enchanted":true})", R"({"tempered":false})", R"({"stolen":true})" }) {
		const auto c = C(g, j);
		CHECK(c.c->InstanceDependent());
		CHECK(!c.c->NameDependent());
	}
	for (const auto j : { R"({"name":"x"})", R"({"name":{"regex":"x"}})", R"({"anyOf":[{"anyOf":[{"name":"x"}]}]})" }) {
		const auto c = C(g, j);
		CHECK(c.c->NameDependent());
		CHECK(c.c->InstanceDependent());
	}
	CHECK(C(g, R"({"anyOf":[{"stolen":true}]})").c->InstanceDependent());
	CHECK(C(g, R"({"inList":"A.esp|1"})").c->UsesLists());
	CHECK(C(g, R"({"notInList":"A.esp|1"})").c->UsesLists());
	CHECK(C(g, R"({"anyOf":[{"inList":"A.esp|1"}]})").c->UsesLists());
	CHECK(!C(g, R"({"formId":"A.esp|1"})").c->UsesLists());
}
