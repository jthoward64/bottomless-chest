// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/Suggest.h"

#include <chrono>

using namespace Fx;

namespace
{
	Match M(std::string_view a_json)
	{
		return ParseMatch(json::parse(a_json));
	}

	struct World
	{
		FakeGame          game;
		std::vector<Item> items;
		ItemIndex         index;

		void Finish()
		{
			for (const auto& it : items) {
				index.Add(it.Facts(), it.kw, it.name, it.plugin);
			}
		}
	};

	std::vector<std::string> Names(const SuggestionIndex& a_index, const std::vector<SuggestionIndex::Ranked>& a_ranked)
	{
		std::vector<std::string> out;
		for (const auto& r : a_ranked) {
			out.push_back(a_index.At(r.suggestion).name);
		}
		return out;
	}

	std::vector<std::size_t> Counts(const std::vector<SuggestionIndex::Ranked>& a_ranked)
	{
		std::vector<std::size_t> out;
		for (const auto& r : a_ranked) {
			out.push_back(r.count);
		}
		return out;
	}

	Suggestion S(std::string a_name, std::string_view a_match, std::string a_source = "test")
	{
		return { std::move(a_name), {}, std::move(a_source), M(a_match) };
	}

	// 3 swords, 2 daggers, 4 light armors (1 with ArmorShield), 2 heavy armors, 1 potion
	World Armory()
	{
		World w;
		auto& g = w.game;
		for (int i = 0; i < 3; ++i) {
			w.items.push_back(g.NewItem(ItemKind::kWeapon).WeaponType(1).Name("Sword"));
		}
		for (int i = 0; i < 2; ++i) {
			w.items.push_back(g.NewItem(ItemKind::kWeapon).WeaponType(2).Name("Dagger"));
		}
		for (int i = 0; i < 3; ++i) {
			w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kLight).Name("Leather"));
		}
		w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kLight).Kw({ "ArmorShield" }).Name("Buckler"));
		for (int i = 0; i < 2; ++i) {
			w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Name("Plate"));
		}
		w.items.push_back(g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPotion).Name("Potion"));
		w.Finish();
		return w;
	}

	const Tree kTree = TreeOf(R"({"nodes":[
		{"name":"Weapons","storage":true,"match":{"formType":"Weapon"}},
		{"name":"Armor","storage":true,"match":{"formType":"Armor"},"children":[
			{"name":"Shields","match":{"keywords":["ArmorShield"]}},
			{"name":"Light armor","match":{"armorType":"Light"}}]},
		{"name":"Gated","requires":"Missing.esp","match":{}}
	]})");
}

TEST_CASE("suggest: Conjoin makes a match also require another, through any alternatives")
{
	FakeGame g;
	g.Keyword("K");
	auto m = M(R"({"formType":"Armor"})");
	Conjoin(m, M(R"({"armorType":"Light"})"));
	const CompiledMatch c(m, g.MakeResolver());
	CHECK(c.Test(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kLight).Facts()));
	CHECK_FALSE(c.Test(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Facts()));
	auto alts = M(R"({"anyOf":[{"slots":[37]},{"keywords":["K"]}]})");
	Conjoin(alts, M(R"({"formType":"Armor"})"));
	Conjoin(alts, M(R"({"armorType":"Clothing"})"));
	const CompiledMatch a(alts, g.MakeResolver());
	CHECK(a.Test(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 37 }).Facts()));
	CHECK(a.Test(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Kw({ "K" }).Facts()));
	CHECK_FALSE(a.Test(g.NewItem(ItemKind::kWeapon).Kw({ "K" }).Facts()));
	CHECK_FALSE(a.Test(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Slots({ 37 }).Facts()));
	CHECK_NOTHROW(ParseMatch(ToJson(alts)));
}

TEST_CASE("suggest: tree categories carry their ancestors' conditions and skip missing mods")
{
	FakeGame   g;
	const auto list = SuggestionsFromTree(kTree, "Mine", [](std::string_view p) { return p != "Missing.esp"; });
	REQUIRE(list.size() == 4u);
	CHECK(list[0].name == "Weapons");
	CHECK(list[0].context.empty());
	CHECK(list[2].name == "Shields");
	CHECK(list[2].context == "Armor");
	CHECK(list[3].context == "Armor");
	CHECK(list[2].source == "Mine");
	const CompiledMatch shields(list[2].match, g.MakeResolver());
	g.Keyword("ArmorShield");
	const CompiledMatch shields2(list[2].match, g.MakeResolver());
	CHECK(shields2.Test(g.NewItem(ItemKind::kArmor).Kw({ "ArmorShield" }).Facts()));
	CHECK_FALSE(shields2.Test(g.NewItem(ItemKind::kWeapon).Kw({ "ArmorShield" }).Facts()));
	CHECK(SuggestionsFromTree(kTree, "x", [](std::string_view) { return true; }).size() == 5u);
	CHECK(SuggestionsFromTree(kTree, "x", nullptr).size() == 4u);
}

TEST_CASE("suggest: the item index keeps what each item points into valid as it grows")
{
	FakeGame  g;
	ItemIndex index;
	for (int i = 0; i < 2000; ++i) {
		auto it = g.NewItem(ItemKind::kMisc).Kw({ "K" + std::to_string(i % 7) }).Name("Item " + std::to_string(i));
		index.Add(it.Facts(), it.kw, it.name, it.plugin);
	}
	REQUIRE(index.Size() == 2000u);
	CHECK(index[0].name == "Item 0");
	CHECK(index[1999].name == "Item 1999");
	CHECK(index[1234].keywords.size() == 1u);
	CHECK(index[1234].keywords[0] == g.Keyword("K" + std::to_string(1234 % 7)));
	CHECK(index[5].plugin == "Skyrim.esm");
}

TEST_CASE("suggest: at the top level, suggestions taking some but not all items, most first")
{
	auto w = Armory();
	SuggestionIndex s({ S("Daggers", R"({"weaponType":"Dagger"})"), S("Everything", "{}"), S("Light", R"({"armorType":"Light"})"),
						  S("Staves", R"({"weaponType":"Staff"})"), S("Weapons", R"({"formType":"Weapon"})") },
		w.game.MakeResolver());
	s.Build(w.index);
	const auto r = s.Rank(w.index, TreeOf(R"({"nodes":[]})"), "", w.game.MakeResolver(), 10);
	CHECK(Names(s, r) == std::vector<std::string>{ "Weapons", "Light", "Daggers" });
	CHECK(Counts(r) == std::vector<std::size_t>{ 5, 4, 2 });
}

TEST_CASE("suggest: suggestions taking items the player owns come first, counting how many")
{
	auto w = Armory();
	SuggestionIndex s({ S("Daggers", R"({"weaponType":"Dagger"})"), S("Everything", "{}"), S("Light", R"({"armorType":"Light"})"),
						  S("Staves", R"({"weaponType":"Staff"})"), S("Weapons", R"({"formType":"Weapon"})") },
		w.game.MakeResolver());
	s.Build(w.index);
	const auto top = TreeOf(R"({"nodes":[]})");
	const std::unordered_set<std::uint32_t> dagger{ w.index[3].formID };
	const auto r = s.Rank(w.index, top, "", w.game.MakeResolver(), 10, dagger);
	CHECK(Names(s, r) == std::vector<std::string>{ "Weapons", "Daggers", "Light" });
	CHECK(r[0].owned == 1u);
	CHECK(r[1].owned == 1u);
	CHECK(r[2].owned == 0u);
	const std::unordered_set<std::uint32_t> leather{ w.index[5].formID, w.index[6].formID, 0xDEADu };
	const auto l = s.Rank(w.index, top, "", w.game.MakeResolver(), 10, leather);
	CHECK(Names(s, l) == std::vector<std::string>{ "Light", "Weapons", "Daggers" });
	CHECK(l[0].owned == 2u);
	CHECK(l[0].count == 4u);
}

TEST_CASE("suggest: under a category, only what reaches it counts, after earlier siblings take theirs")
{
	auto w = Armory();
	w.game.Keyword("ArmorShield");
	SuggestionIndex s({ S("Swords", R"({"weaponType":"Sword"})"), S("Heavy", R"({"armorType":"Heavy"})"),
						  S("Any light", R"({"formType":"Armor","armorType":"Light"})"), S("Named leather", R"({"name":"leather"})"),
						  S("Shields", R"({"keywords":["ArmorShield"]})") },
		w.game.MakeResolver());
	s.Build(w.index);
	const auto r = s.Rank(w.index, kTree, "armor/light-armor", w.game.MakeResolver(), 10);
	CHECK(Names(s, r).empty());
	const auto armor = s.Rank(w.index, kTree, "armor", w.game.MakeResolver(), 10);
	CHECK(Names(s, armor) == std::vector<std::string>{ "Named leather", "Heavy" });
	CHECK(Counts(armor) == std::vector<std::size_t>{ 3, 2 });
}

TEST_CASE("suggest: a sibling listed earlier but with a lower priority takes nothing first")
{
	auto w = Armory();
	SuggestionIndex s({ S("Daggers", R"({"weaponType":"Dagger"})") }, w.game.MakeResolver());
	s.Build(w.index);
	const auto plain = TreeOf(R"({"nodes":[{"name":"All"},{"name":"Weapons","match":{"formType":"Weapon"}}]})");
	CHECK(s.Rank(w.index, plain, "weapons", w.game.MakeResolver(), 10).empty());
	const auto first = TreeOf(R"({"nodes":[{"name":"All"},{"name":"Weapons","priority":2,"match":{"formType":"Weapon"}}]})");
	CHECK(Names(s, s.Rank(w.index, first, "weapons", w.game.MakeResolver(), 10)) == std::vector<std::string>{ "Daggers" });
}

TEST_CASE("suggest: suggestions taking the same items as one before them, or as an existing category, are dropped")
{
	auto w = Armory();
	SuggestionIndex s({ S("Weapons", R"({"formType":"Weapon"})", "Vanilla"), S("Arms", R"({"weaponType":["Sword","Dagger"]})", "InventoryInjector"),
						  S("Plate", R"({"armorType":"Heavy"})", "Vanilla"), S("Blades", R"({"name":"sword"})", "InventoryInjector") },
		w.game.MakeResolver());
	s.Build(w.index);
	auto r = s.Rank(w.index, TreeOf(R"({"nodes":[]})"), "", w.game.MakeResolver(), 10);
	CHECK(Names(s, r) == std::vector<std::string>{ "Weapons", "Blades", "Plate" });
	CHECK(s.At(r[0].suggestion).source == "Vanilla");
	r = s.Rank(w.index, TreeOf(R"({"nodes":[{"name":"Mine","match":{"weaponType":["Sword","Dagger"]}}]})"), "", w.game.MakeResolver(), 10);
	CHECK(Names(s, r) == std::vector<std::string>{ "Blades", "Plate" });
}

TEST_CASE("suggest: an unknown or inactive spot has no suggestions, and the limit caps the list")
{
	auto w = Armory();
	SuggestionIndex s({ S("Swords", R"({"weaponType":"Sword"})"), S("Daggers", R"({"weaponType":"Dagger"})"), S("Heavy", R"({"armorType":"Heavy"})") }, w.game.MakeResolver());
	s.Build(w.index);
	CHECK(s.Rank(w.index, kTree, "nope", w.game.MakeResolver(), 10).empty());
	CHECK(s.Rank(w.index, kTree, "gated", w.game.MakeResolver(), 10).empty());
	CHECK(s.Rank(w.index, TreeOf(R"({"nodes":[]})"), "", w.game.MakeResolver(), 2).size() == 2u);
	CHECK(s.Rank(w.index, TreeOf(R"({"nodes":[]})"), "", w.game.MakeResolver(), 0).empty());
}

TEST_CASE("suggest: ranking before Build finds nothing, and an empty index ranks nothing")
{
	auto            w = Armory();
	SuggestionIndex s({ S("Swords", R"({"weaponType":"Sword"})") }, w.game.MakeResolver());
	CHECK(s.Rank(w.index, TreeOf(R"({"nodes":[]})"), "", w.game.MakeResolver(), 10).empty());
	ItemIndex none;
	s.Build(none);
	CHECK(s.Rank(none, TreeOf(R"({"nodes":[]})"), "", w.game.MakeResolver(), 10).empty());
}

TEST_CASE("suggest: shipped presets as suggestions, ranked under a vanilla category", "[presets]")
{
	World w;
	auto& g = w.game;
	for (const auto k : { "ArmorShield", "ClothingFeet", "ClothingHands", "ClothingHead", "AND_ArmorTop", "AND_ArmorBottom", "AND_CoversAll" }) {
		g.Keyword(k);
	}
	w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 37 }).Kw({ "ClothingFeet" }));
	w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 33 }).Kw({ "ClothingHands" }));
	w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 32 }));
	w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 32 }));
	w.items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Slots({ 32 }));
	w.Finish();
	std::vector<Suggestion> list;
	for (const auto id : { "vanilla", "detailed" }) {
		const auto p = ShippedPreset(id);
		std::ranges::move(SuggestionsFromTree(p.tree, p.name, [&](std::string_view a) { return g.Loaded(a); }), std::back_inserter(list));
	}
	SuggestionIndex s(std::move(list), g.MakeResolver());
	s.Build(w.index);
	const auto tree = TreeOf(R"({"nodes":[{"name":"Clothing","storage":true,"match":{"formType":"Armor","armorType":"Clothing"}}]})");
	const auto r = s.Rank(w.index, tree, "clothing", g.MakeResolver(), 20);
	const auto names = Names(s, r);
	CHECK(names == std::vector<std::string>{ "Full outfits", "Gloves", "Shoes" });
	for (const auto& x : r) {
		CHECK(s.At(x.suggestion).source == "Vanilla");
	}
}

TEST_CASE("suggest: a category's listed items count as reaching it, and as taken by it")
{
	auto            w = Armory();
	SuggestionIndex s({ S("Daggers", R"({"weaponType":"Dagger"})"), S("Swords", R"({"weaponType":"Sword"})"), S("Pinned again", R"({"formId":["Skyrim.esm|0x800004","Skyrim.esm|0x800006"]})") },
		w.game.MakeResolver());
	s.Build(w.index);
	REQUIRE(w.index[3].formID == 0x800004u);
	REQUIRE(w.index[3].weaponType == 2);
	REQUIRE(w.index[5].armorKind == ArmorKind::kLight);
	const auto tree = TreeOf(R"({"nodes":[{"name":"Pinned","items":["Skyrim.esm|0x800004","Skyrim.esm|0x800006"]}]})");
	auto       r = s.Rank(w.index, tree, "pinned", w.game.MakeResolver(), 10);
	CHECK(Names(s, r) == std::vector<std::string>{ "Daggers" });
	CHECK(Counts(r) == std::vector<std::size_t>{ 1 });
	r = s.Rank(w.index, tree, "", w.game.MakeResolver(), 10);
	CHECK(Names(s, r) == std::vector<std::string>{ "Swords", "Daggers" });
}

TEST_CASE("suggest: speed with a large load order", "[.benchmark]")
{
	World w;
	auto& g = w.game;
	std::vector<std::string> kw;
	for (int i = 0; i < 400; ++i) {
		kw.push_back("Kwd" + std::to_string(i));
		g.Keyword(kw.back());
	}
	const ItemKind kinds[]{ ItemKind::kWeapon, ItemKind::kArmor, ItemKind::kPotion, ItemKind::kMisc, ItemKind::kBook, ItemKind::kIngredient };
	for (int i = 0; i < 150000; ++i) {
		auto it = g.NewItem(kinds[i % 6]).Armor(i % 3 ? ArmorKind::kLight : ArmorKind::kHeavy).Slots({ 30 + i % 30 }).Value(i % 500).Weight(static_cast<float>(i % 40));
		it.Kw({ kw[i % 400], kw[(i * 7) % 400], kw[(i * 13) % 400] });
		w.items.push_back(std::move(it));
	}
	w.Finish();
	std::vector<Suggestion> list;
	for (int i = 0; i < 1500; ++i) {
		const auto type = std::string(ToString(kinds[i % 6]));
		list.push_back(S("S" + std::to_string(i), i % 5 ? R"({"formType":")" + type + R"(","keywords":{"anyOf":[")" + kw[i % 400] + R"(",")" + kw[(i * 3) % 400] + R"("]}})"
		                                               : R"({"slots":[)" + std::to_string(30 + i % 30) + "]}"));
	}
	const auto      t0 = std::chrono::steady_clock::now();
	SuggestionIndex s(std::move(list), g.MakeResolver());
	s.Build(w.index);
	const auto t1 = std::chrono::steady_clock::now();
	const auto tree = TreeOf(R"({"nodes":[{"name":"Armor","match":{"formType":"Armor"},"children":[{"name":"Light","match":{"armorType":"Light"}}]}]})");
	const auto top = s.Rank(w.index, tree, "", g.MakeResolver(), 200);
	const auto t2 = std::chrono::steady_clock::now();
	const auto deep = s.Rank(w.index, tree, "armor/light", g.MakeResolver(), 200);
	const auto t3 = std::chrono::steady_clock::now();
	const auto ms = [](auto a, auto b) { return std::chrono::duration<double, std::milli>(b - a).count(); };
	WARN("150000 items, 1500 suggestions: build " << ms(t0, t1) << " ms, top-level rank " << ms(t1, t2) << " ms (" << top.size()
										 << "), light armor rank " << ms(t2, t3) << " ms (" << deep.size() << ")");
	CHECK(!deep.empty());
}
