// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

using namespace Fx;

namespace
{
	constexpr auto kClothing = R"({"nodes":[
		{"name":"Clothes","storage":true,"match":{"formType":"Armor","armorType":"Clothing"},"children":[
			{"name":"Full","storage":true,"match":{"anyOf":[{"slots":[32]},{"slots":{"allOf":[46,49]}}]}},
			{"name":"Tops","match":{"slots":[46,56]}},
			{"name":"Bottoms","storage":true,"match":{"slots":[49,52,53,54]}},
			{"name":"Shoes","storage":true,"match":{"anyOf":[{"slots":[37]},{"keywords":["ClothingFeet"]}]}}
		]},
		{"name":"Food","storage":true,"quickStore":true,"match":{"formType":"Potion","alchemyType":"Food"}},
		{"name":"Gated","storage":true,"requires":["Other.esp"],"match":{"formType":"MiscItem"},"children":[
			{"name":"Inner","storage":true}]},
		{"name":"Misc","storage":true,"match":{"formType":"MiscItem"}}
	]})";
}

TEST_CASE("route: the deepest matching node that owns a storage wins")
{
	FakeGame g;
	g.Keyword("ClothingFeet");
	const CompiledTree ct(TreeOf(kClothing), g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 32 })) == "clothes/full");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 46, 49 })) == "clothes/full");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 52 })) == "clothes/bottoms");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 38 }).Kw({ "ClothingFeet" })) == "clothes/shoes");
}

TEST_CASE("route: a matched node without a storage leaves the item with its nearest storage ancestor")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(kClothing), g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 46 })) == "clothes");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 35 })) == "clothes");
}

TEST_CASE("route: children only see what their parent matched")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(kClothing), g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Slots({ 32 })) == "");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc).Slots({ 37 })) == "misc");
}

TEST_CASE("route: an item no top-level node matches has no storage")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(kClothing), g.MakeResolver());
	const auto         r = ct.Route(g.NewItem(ItemKind::kKey).Facts());
	CHECK(r.storageNode == nullptr);
	CHECK(!r.quickStore);
	const CompiledTree empty(TreeOf(R"({"nodes":[]})"), g.MakeResolver());
	CHECK(empty.Route(g.NewItem(ItemKind::kKey).Facts()).storageNode == nullptr);
}

TEST_CASE("route: the first matching sibling wins, even when a later one is more specific")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"A","storage":true,"match":{"formType":"Weapon"}},
		{"name":"B","storage":true,"match":{"formType":"Weapon","weaponType":"Sword"}}]})"),
		g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon).WeaponType(1)) == "a");
}

TEST_CASE("route: after descending, the item never returns to a later top-level sibling")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"Armor","match":{"formType":"Armor"},"children":[{"name":"Shields","storage":true,"match":{"slots":[39]}}]},
		{"name":"Everything","storage":true}]})"),
		g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Slots({ 39 })) == "armor/shields");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Slots({ 32 })) == "");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon)) == "everything");
}

TEST_CASE("route: a node whose plugin is missing is skipped along with its children")
{
	FakeGame g;
	{
		const CompiledTree ct(TreeOf(kClothing), g.MakeResolver());
		CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc)) == "misc");
	}
	g.Load("Other.esp");
	const CompiledTree ct(TreeOf(kClothing), g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc)) == "gated/inner");
}

TEST_CASE("route: every required plugin must be loaded, and plugin names are case-insensitive")
{
	FakeGame g;
	g.Load("A.esp");
	const auto         tree = TreeOf(R"({"nodes":[
		{"name":"Both","storage":true,"requires":["a.ESP","B.esp"]},
		{"name":"One","storage":true,"requires":"A.ESP"}]})");
	const CompiledTree ct(tree, g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc)) == "one");
	Resolver noPlugins = g.MakeResolver();
	noPlugins.pluginLoaded = nullptr;
	const CompiledTree none(tree, noPlugins);
	CHECK(RouteId(none, g.NewItem(ItemKind::kMisc)) == "");
}

TEST_CASE("route: quick store is set when any node on the matched path is flagged")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"Food","storage":true,"quickStore":true,"match":{"formType":"Potion"},"children":[{"name":"Raw","storage":true,"match":{"alchemyType":"Food"}}]},
		{"name":"Gear","storage":true,"match":{"formType":"Weapon"},"children":[{"name":"Arrows","quickStore":true,"match":{"weaponType":"Bow"}}]},
		{"name":"Misc","storage":true}]})"),
		g.MakeResolver());
	auto r = ct.Route(g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood).Facts());
	CHECK(r.storageNode->id == "food/raw");
	CHECK(r.quickStore);
	r = ct.Route(g.NewItem(ItemKind::kWeapon).WeaponType(7).Facts());
	CHECK(r.storageNode->id == "gear");
	CHECK(r.quickStore);
	r = ct.Route(g.NewItem(ItemKind::kWeapon).WeaponType(1).Facts());
	CHECK(!r.quickStore);
	r = ct.Route(g.NewItem(ItemKind::kMisc).Facts());
	CHECK(!r.quickStore);
}

TEST_CASE("route: the compiled tree owns a copy of the tree it was built from")
{
	FakeGame g;
	auto     tree = TreeOf(R"({"nodes":[{"name":"A","storage":true}]})");
	const CompiledTree ct(tree, g.MakeResolver());
	tree.nodes.clear();
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc)) == "a");
	CHECK(ct.GetTree().nodes.size() == 1u);
}

TEST_CASE("route: UsesLists reports list conditions anywhere in the tree")
{
	FakeGame g;
	CHECK(!CompiledTree(TreeOf(kClothing), g.MakeResolver()).UsesLists());
	CHECK(CompiledTree(TreeOf(R"({"nodes":[{"name":"A","children":[{"name":"B","match":{"notInList":"X.esp|1"}}]}]})"), g.MakeResolver()).UsesLists());
}

TEST_CASE("cache: cached routing agrees with uncached routing")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(kClothing), g.MakeResolver());
	std::vector<Item>  items;
	items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 32 }));
	items.push_back(g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Slots({ 46 }));
	items.push_back(g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood));
	items.push_back(g.NewItem(ItemKind::kKey));
	for (int pass = 0; pass < 2; ++pass) {
		for (const auto& it : items) {
			const auto a = ct.Route(it.Facts());
			const auto b = ct.RouteCached(it.Facts());
			CHECK(a.storageNode == b.storageNode);
			CHECK(a.quickStore == b.quickStore);
		}
	}
}

TEST_CASE("cache: enchanted, tempered and stolen copies of one base form are cached apart")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"Ench","storage":true,"match":{"enchanted":true}},
		{"name":"Temp","storage":true,"match":{"tempered":true}},
		{"name":"Stolen","storage":true,"match":{"stolen":true}},
		{"name":"Plain","storage":true}]})"),
		g.MakeResolver());
	auto base = g.NewItem(ItemKind::kWeapon);
	auto id = [&](const Item& a_it) {
		const auto r = ct.RouteCached(a_it.Facts());
		return r.storageNode ? r.storageNode->id : std::string{};
	};
	CHECK(id(base) == "plain");
	auto e = base;
	CHECK(id(e.Enchanted()) == "ench");
	auto t = base;
	CHECK(id(t.Tempered()) == "temp");
	auto s = base;
	CHECK(id(s.Stolen()) == "stolen");
	CHECK(id(base) == "plain");
}

TEST_CASE("cache: renamed items bypass the cache when a rule reads names")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[{"name":"Daedric","storage":true,"match":{"name":{"regex":"^daedric"}}},{"name":"Rest","storage":true}]})"), g.MakeResolver());
	auto sword = g.NewItem(ItemKind::kWeapon).Name("Daedric Sword");
	CHECK(ct.RouteCached(sword.Facts()).storageNode->id == "daedric");
	auto renamed = sword;
	renamed.Renamed("My Blade");
	CHECK(ct.RouteCached(renamed.Facts()).storageNode->id == "rest");
	auto renamedBack = sword;
	renamedBack.Renamed("Daedric Pal");
	CHECK(ct.RouteCached(renamedBack.Facts()).storageNode->id == "daedric");
	CHECK(ct.RouteCached(sword.Facts()).storageNode->id == "daedric");
}

TEST_CASE("cache: without name rules, the cache keys on the base form only")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[{"name":"Cheap","storage":true,"match":{"value":{"max":10}}},{"name":"Rest","storage":true}]})"), g.MakeResolver());
	auto item = g.NewItem(ItemKind::kMisc).Value(5);
	CHECK(ct.RouteCached(item.Facts()).storageNode->id == "cheap");
	auto renamed = item;
	renamed.Renamed("Anything");
	CHECK(ct.RouteCached(renamed.Facts()).storageNode->id == "cheap");
}

TEST_CASE("items: a listed item is taken even when the match would not take it")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"Mine","storage":true,"items":["Skyrim.esm|0x12EB7"],"match":{"formType":"Armor"}},
		{"name":"Rest","storage":true}]})"),
		g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon).Form("Skyrim.esm", 0x12EB7)) == "mine");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor)) == "mine");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon)) == "rest");
}

TEST_CASE("items: listed items with no other conditions mean only those items")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"Favourites","storage":true,"items":["Skyrim.esm|0x12EB7","Skyrim.esm|0x13982"]},
		{"name":"Rest","storage":true}]})"),
		g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon).Form("Skyrim.esm", 0x13982)) == "favourites");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon)) == "rest");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc).Form("Update.esm", 0x12EB7)) == "rest");
}

TEST_CASE("items: unresolvable references take nothing, and a child's items only see what its parent took")
{
	FakeGame           g;
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"Weapons","storage":true,"match":{"formType":"Weapon"},"children":[
			{"name":"Pinned","storage":true,"items":["Gone.esp|0x1","Skyrim.esm|0x12EB7","Skyrim.esm|0x10"]}]},
		{"name":"Rest","storage":true}]})"),
		g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon).Form("Skyrim.esm", 0x12EB7)) == "weapons/pinned");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Form("Skyrim.esm", 0x10)) == "rest");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon)) == "weapons");
}

TEST_CASE("route: a higher priority sibling is tried first; ties keep list order and lower ones go last")
{
	FakeGame g;
	g.Keyword("VendorItemGem");
	g.Keyword("VendorItemOreIngot");
	const CompiledTree ct(TreeOf(R"({"nodes":[
		{"name":"Misc","storage":true,"match":{"formType":"MiscItem"}},
		{"name":"Gems","storage":true,"priority":1,"match":{"keywords":["VendorItemGem"]}},
		{"name":"Ores","storage":true,"priority":1,"match":{"keywords":["VendorItemOreIngot"]}},
		{"name":"Also ores","storage":true,"priority":1,"match":{"keywords":["VendorItemOreIngot"]}},
		{"name":"Keys first","storage":true,"priority":-1,"match":{"formType":"Key"}},
		{"name":"Keys","storage":true,"match":{"formType":"Key"}}]})"),
		g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemGem" })) == "gems");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemOreIngot" })) == "ores");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kMisc)) == "misc");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kKey)) == "keys");
	CHECK(MatchOrder(ct.GetTree().nodes) == std::vector<std::size_t>{ 1, 2, 3, 0, 5, 4 });
}
