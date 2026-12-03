// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/FormRef.h"

using namespace Fx;

namespace
{
	std::filesystem::path PresetDir()
	{
		return RepoRoot() / "SKSE/Plugins/BottomlessChest/presets";
	}

	std::vector<std::filesystem::path> PresetFiles()
	{
		std::vector<std::filesystem::path> out;
		for (const auto& e : std::filesystem::directory_iterator(PresetDir())) {
			if (e.path().extension() == ".json") {
				out.push_back(e.path());
			}
		}
		std::ranges::sort(out);
		return out;
	}

	bool IsPluginName(std::string_view a_name)
	{
		const auto lower = ToLower(a_name);
		return lower.size() > 4 && (lower.ends_with(".esp") || lower.ends_with(".esm") || lower.ends_with(".esl"));
	}

	void CheckRefs(const std::string& a_where, const std::vector<std::string>& a_refs)
	{
		for (const auto& r : a_refs) {
			const auto ref = ParseFormRef(r);
			if (!ref || !IsPluginName(ref->plugin)) {
				FAIL_CHECK(a_where << ": bad form ref " << r);
			}
		}
	}

	void CheckMatchRefs(const std::string& a_where, const Match& a_match)
	{
		CheckRefs(a_where, a_match.formIDs);
		CheckRefs(a_where, a_match.inLists);
		CheckRefs(a_where, a_match.notInLists);
		for (const auto& sub : a_match.anyOf) {
			CheckMatchRefs(a_where, sub);
		}
	}

	void CheckSiblings(const std::string& a_file, const std::vector<Node>& a_nodes)
	{
		for (std::size_t i = 0; i < a_nodes.size(); ++i) {
			const auto& n = a_nodes[i];
			if (n.match.Empty() && n.items.empty() && n.requiredPlugins.empty() && i + 1 != a_nodes.size()) {
				FAIL_CHECK(a_file << ": catch-all " << n.id << " hides the siblings after it");
			}
			CheckSiblings(a_file, n.children);
		}
	}

	// a load order with every optional plugin the shipped presets know about
	FakeGame FullGame()
	{
		FakeGame g;
		for (const auto p : { "OCF.esp", "Campfire.esm", "Gourmet.esp", "DBM_RelicNotifications.esp", "Advanced Nudity Detection.esp", "BOOBIES_ImmersiveIcons.esp" }) {
			g.Load(p);
		}
		return g;
	}

	Item Clothes(FakeGame& g, std::initializer_list<int> a_slots)
	{
		auto it = g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing);
		it.Slots(a_slots);
		return it;
	}
}

TEST_CASE("shipped presets: every file parses, compiles with and without optional plugins, and is well formed")
{
	const auto files = PresetFiles();
	CHECK(files.size() >= 2);
	for (const auto& path : files) {
		const auto file = path.filename().string();
		Preset     p;
		try {
			p = ParsePreset(ReadJson(path));
		} catch (const std::exception& e) {
			FAIL_CHECK(file << ": " << e.what());
			continue;
		}
		CHECK(p.id + ".json" == file);
		CHECK(!p.name.empty());
		CHECK(!p.description.empty());
		CHECK(!p.tree.nodes.empty());
		for (const auto& r : p.requiredPlugins) {
			CHECK(IsPluginName(r));
		}
		ForEachNode(p.tree.nodes, [&](const Node& n, const Node*) {
			if (n.name.empty()) {
				FAIL_CHECK(file << ": unnamed node " << n.id);
			}
			for (const auto& r : n.requiredPlugins) {
				if (!IsPluginName(r)) {
					FAIL_CHECK(file << ": " << n.id << " requires " << r);
				}
			}
			CheckMatchRefs(file + " " + n.id, n.match);
		});
		CheckSiblings(file, p.tree.nodes);
		CHECK(!StorageNodeIds(p.tree).empty());
		CHECK_NOTHROW(CompiledTree(p.tree, FakeGame().MakeResolver()));
		CHECK_NOTHROW(CompiledTree(p.tree, FullGame().MakeResolver()));
		CHECK(ToJson(ParseTree(ToJson(p.tree))) == ToJson(p.tree));
	}
}

TEST_CASE("vanilla preset: weapons by type, with hand-to-hand left at the top")
{
	FakeGame   g;
	const auto t = ShippedPreset("vanilla").tree;
	CHECK(Classify(t, g, g.NewItem(ItemKind::kWeapon).WeaponType(1)) == "weapons/one-handed");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kWeapon).WeaponType(2)) == "weapons/one-handed");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kWeapon).WeaponType(6)) == "weapons/two-handed");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kWeapon).WeaponType(9)) == "weapons/bows-and-crossbows");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kWeapon).WeaponType(8)) == "weapons/staves");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kWeapon).WeaponType(0)) == "weapons");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kAmmo)) == "ammo");
}

TEST_CASE("vanilla preset: armor, shields and jewelry")
{
	FakeGame   g;
	const auto t = ShippedPreset("vanilla").tree;
	CHECK(Classify(t, g, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Slots({ 32 }).Kw({ "ArmorCuirass" })) == "armor/heavy-armor");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kLight).Slots({ 37 }).Kw({ "ArmorBoots" })) == "armor/light-armor");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Slots({ 39 }).Kw({ "ArmorShield" })) == "armor/shields");
	CHECK(Classify(t, g, Clothes(g, { 36 }).Kw({ "ArmorJewelry", "ClothingRing" })) == "jewelry");
	CHECK(Classify(t, g, Clothes(g, { 35 }).Kw({ "ClothingNecklace" })) == "jewelry");
	CHECK(Classify(t, g, Clothes(g, { 42 }).Kw({ "ArmorJewelry", "ClothingCirclet" })) == "jewelry");
}

TEST_CASE("vanilla preset: clothing by slot without A.N.D.")
{
	FakeGame   g;
	const auto t = ShippedPreset("vanilla").tree;
	CHECK(Classify(t, g, Clothes(g, { 32 }).Kw({ "ClothingBody" })) == "clothing/full-outfits");
	CHECK(Classify(t, g, Clothes(g, { 31, 32 })) == "clothing/full-outfits");
	CHECK(Classify(t, g, Clothes(g, { 46, 52 })) == "clothing/full-outfits");
	CHECK(Classify(t, g, Clothes(g, { 46 })) == "clothing/tops");
	CHECK(Classify(t, g, Clothes(g, { 56 })) == "clothing/tops");
	CHECK(Classify(t, g, Clothes(g, { 49 })) == "clothing/bottoms");
	CHECK(Classify(t, g, Clothes(g, { 37 }).Kw({ "ClothingFeet" })) == "clothing/shoes");
	CHECK(Classify(t, g, Clothes(g, { 37, 38 })) == "clothing/shoes");
	CHECK(Classify(t, g, Clothes(g, { 33 }).Kw({ "ClothingHands" })) == "clothing/gloves");
	CHECK(Classify(t, g, Clothes(g, { 31 }).Kw({ "ClothingHead" })) == "clothing/headwear");
	CHECK(Classify(t, g, Clothes(g, { 45 })) == "clothing/accessories");
	CHECK(Classify(t, g, Clothes(g, { 58 })) == "clothing/accessories");
}

TEST_CASE("vanilla preset: A.N.D. coverage keywords override slots")
{
	FakeGame   g;
	const auto t = ShippedPreset("vanilla").tree;
	CHECK(Classify(t, g, Clothes(g, { 32 }).Kw({ "AND_ArmorTop" })) == "clothing/tops");
	CHECK(Classify(t, g, Clothes(g, { 32 }).Kw({ "AND_ArmorBottom" })) == "clothing/bottoms");
	CHECK(Classify(t, g, Clothes(g, { 32 }).Kw({ "AND_ArmorTop", "AND_ArmorBottom" })) == "clothing/full-outfits");
	CHECK(Classify(t, g, Clothes(g, { 46 }).Kw({ "AND_CoversAll" })) == "clothing/full-outfits");
}

TEST_CASE("vanilla preset: potions, poisons and food, with raw meat by form id")
{
	FakeGame   g;
	const auto t = ShippedPreset("vanilla").tree;
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPotion).Kw({ "VendorItemPotion" })) == "potions");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPoison).Kw({ "VendorItemPoison" })) == "poisons");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood).Kw({ "VendorItemFood" })) == "food");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kDrink).Kw({ "VendorItemFood" })) == "food");
	auto food = [&](const char* a_plugin, std::uint32_t a_id, const char* a_kwd) {
		return g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood).Form(a_plugin, a_id).Kw({ a_kwd });
	};
	CHECK(Classify(t, g, food("Skyrim.esm", 0x065C99, "VendorItemFood")) == "food/raw");
	CHECK(Classify(t, g, food("Skyrim.esm", 0x0669A2, "VendorItemFood")) == "food/raw");
	CHECK(Classify(t, g, food("HearthFires.esm", 0x003540, "VendorItemFood")) == "food/raw");
	CHECK(Classify(t, g, food("Dragonborn.esm", 0x03BD14, "VendorItemFood")) == "food/raw");
	CHECK(Classify(t, g, food("Skyrim.esm", 0x0722C7, "VendorItemFoodRaw")) == "food");
	CHECK(Classify(t, g, food("Skyrim.esm", 0x0722BB, "VendorItemFoodRaw")) == "food");
	CHECK(Classify(t, g, food("Skyrim.esm", 0x0721E8, "VendorItemFood")) == "food");
}

TEST_CASE("vanilla preset: optional Gourmet and Campfire categories switch with their plugins; relics sort like any item")
{
	const auto t = ShippedPreset("vanilla").tree;
	{
		FakeGame g;
		CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood).Kw({ "MAG_FoodTypeAle" })) == "food");
		CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "isCampfireTentItem" })) == "miscellaneous");
		CHECK(Classify(t, g, g.NewItem(ItemKind::kWeapon).WeaponType(1)) == "weapons/one-handed");
	}
	FakeGame g = FullGame();
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood).Kw({ "MAG_FoodTypeAle" })) == "food/gourmet-drinks");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood).Kw({ "MAG_FoodItemRaw" })) == "food/gourmet-raw");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "isCampfireTentItem" })) == "campfire");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Form("Campfire.esm", 0x02564C)) == "campfire");
	const auto relic = g.NewItem(ItemKind::kWeapon).WeaponType(1).Form("Skyrim.esm", 0x0F71DD);
	g.SetList("DBM_RelicNotifications.esp", 0x609634, { relic.f.formID });
	CHECK(Classify(t, g, relic) == "weapons/one-handed");
}

TEST_CASE("vanilla preset: crafting materials, with Hearthfire's building materials first")
{
	FakeGame   g;
	const auto t = ShippedPreset("vanilla").tree;
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemOreIngot" })) == "crafting-materials/ores-and-ingots");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemAnimalHide" })) == "crafting-materials/hides-and-leather");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemGem" })) == "crafting-materials/gems");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemFireword" })) == "crafting-materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Form("HearthFires.esm", 0x00300F).Kw({ "BYOHHouseCraftingCategorySmithing" })) == "crafting-materials/building-materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Form("HearthFires.esm", 0x00306C).Kw({ "VendorItemOreIngot" })) == "crafting-materials/building-materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Form("HearthFires.esm", 0x003035).Kw({ "VendorItemTool" })) == "crafting-materials/building-materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kIngredient).Kw({ "VendorItemAnimalPart" })) == "ingredients");
}

TEST_CASE("vanilla preset: books, scrolls, keys, soul gems and the rest")
{
	FakeGame   g;
	const auto t = ShippedPreset("vanilla").tree;
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Book(BookKind::kSpellTome)) == "books/spell-tomes");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Book(BookKind::kSkillBook)) == "books/skill-books");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Book(BookKind::kBook).Kw({ "VendorItemRecipe" })) == "books/recipes");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Book(BookKind::kNote)) == "books/notes-and-letters");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Book(BookKind::kBook)) == "books");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kScroll)) == "scrolls");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kKey)) == "keys");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kSoulGem)) == "soul-gems");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kLight)) == "miscellaneous");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemTool" })) == "miscellaneous/tools");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemClutter" })) == "miscellaneous/clutter");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kOther)) == "");
}

TEST_CASE("vanilla preset: storages as shipped, and quick store on consumables and materials only")
{
	FakeGame g;
	for (const auto k : { "VendorItemOreIngot", "VendorItemClutter" }) {
		g.Keyword(k);
	}
	const auto         p = ShippedPreset("vanilla");
	const CompiledTree ct(p.tree, g.MakeResolver());
	for (const auto& n : p.tree.nodes) {
		CHECK(n.storage);
		for (const auto& c : n.children) {
			CHECK(!c.storage);
		}
	}
	CHECK(ct.Route(g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPotion).Facts()).quickStore);
	CHECK(ct.Route(g.NewItem(ItemKind::kIngredient).Facts()).quickStore);
	CHECK(ct.Route(g.NewItem(ItemKind::kMisc).Kw({ "VendorItemOreIngot" }).Facts()).quickStore);
	CHECK(ct.Route(g.NewItem(ItemKind::kSoulGem).Facts()).quickStore);
	CHECK(!ct.Route(g.NewItem(ItemKind::kWeapon).WeaponType(1).Facts()).quickStore);
	CHECK(!ct.Route(g.NewItem(ItemKind::kBook).Facts()).quickStore);
	CHECK(!ct.Route(g.NewItem(ItemKind::kMisc).Kw({ "VendorItemClutter" }).Facts()).quickStore);
	CHECK(p.requiredPlugins.empty());
}

TEST_CASE("ocf preset: needs OCF and uses its finer keywords")
{
	FakeGame   g = FullGame();
	const auto p = ShippedPreset("ocf");
	const auto t = p.tree;
	CHECK(p.requiredPlugins == (std::vector<std::string>{ "OCF.esp" }));
	CHECK(Classify(t, g, g.NewItem(ItemKind::kAmmo).Kw({ "OCF_AmmoTypeArrow" })) == "ammo/arrows");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kAmmo).Kw({ "OCF_AmmoTypeBolt" })) == "ammo/bolts");
	CHECK(Classify(t, g, Clothes(g, { 35 }).Kw({ "OCF_AccessoryJewelry" })) == "jewelry");
	CHECK(Classify(t, g, Clothes(g, { 47 }).Kw({ "OCF_AccessoryBag_Backpack" })) == "clothing/bags-and-backpacks");
	CHECK(Classify(t, g, Clothes(g, { 52 }).Kw({ "OCF_BodyTypeUnderwear" })) == "clothing/underwear");
	CHECK(Classify(t, g, Clothes(g, { 46 }).Kw({ "OCF_BodyTypeCloak" })) == "clothing/cloaks");
	CHECK(Classify(t, g, Clothes(g, { 44 }).Kw({ "OCF_ArmorTypeHead" })) == "clothing/headwear");
	CHECK(Classify(t, g, Clothes(g, { 32 })) == "clothing/full-outfits");
}

TEST_CASE("ocf preset: food uses OCF's raw keywords, so mislabelled cooked meat stays out of raw")
{
	FakeGame   g = FullGame();
	const auto t = ShippedPreset("ocf").tree;
	auto       food = [&] { return g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood); };
	CHECK(Classify(t, g, food().Kw({ "OCF_AlchFood_Meat", "VendorItemFoodRaw", "OCF_AlchFood_MeatRaw" })) == "food/raw");
	CHECK(Classify(t, g, food().Kw({ "OCF_AlchFood_Meat", "VendorItemFoodRaw" })) == "food");
	CHECK(Classify(t, g, food().Kw({ "OCF_AlchDrinkAlcohol" })) == "food/drinks");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kDrink)) == "food/drinks");
	CHECK(Classify(t, g, food().Kw({ "OCF_AlchFood_IngredientDry" })) == "food/cooking");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPotion)) == "potions");
}

TEST_CASE("ocf preset: ingredients, materials, soul gems, books, keys and misc")
{
	FakeGame   g = FullGame();
	const auto t = ShippedPreset("ocf").tree;
	CHECK(Classify(t, g, g.NewItem(ItemKind::kIngredient).Kw({ "OCF_IngrPlant" })) == "ingredients/plants-and-fungi");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kIngredient).Kw({ "OCF_IngrRemains" })) == "ingredients/animal-parts");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "OCF_MiscMaterialGeneral", "OCF_MiscMaterial_Metal" })) == "crafting-materials/building-materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "OCF_MiscMaterialSmithing", "OCF_MiscMaterial_Scrap" })) == "crafting-materials/ores-and-ingots");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "OCF_MiscMaterial_Ingot" })) == "crafting-materials/ores-and-ingots");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Form("HearthFires.esm", 0x00306C).Kw({ "VendorItemOreIngot", "OCF_MiscMaterial_Stone" })) == "crafting-materials/building-materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "OCF_AnimalHideStrip" })) == "crafting-materials/hides-and-leather");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kSoulGem).Kw({ "OCF_SlgmSoulNone" })) == "soul-gems");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Kw({ "OCF_BookTextMap" })) == "books/maps");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Kw({ "OCF_BookTextRecipe_Cooking" })) == "books/recipes");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kKey).Kw({ "OCF_KeyPlayerHome" })) == "keys/home-keys");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "OCF_MiscTreasure" })) == "miscellaneous/treasure");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "OCF_MiscPottery" })) == "miscellaneous/tableware-and-clutter");
}

TEST_CASE("minimal preset: five storages without subcategories, the last catching everything")
{
	FakeGame   g;
	const auto p = ShippedPreset("minimal");
	CHECK(p.requiredPlugins.empty());
	REQUIRE(p.tree.nodes.size() == 5u);
	for (const auto& n : p.tree.nodes) {
		CHECK(n.storage);
		CHECK(n.children.empty());
	}
	CHECK(p.tree.nodes.back().match.Empty());
	const auto& t = p.tree;
	for (const auto k : { ItemKind::kWeapon, ItemKind::kArmor, ItemKind::kAmmo, ItemKind::kLight }) {
		CHECK(Classify(t, g, g.NewItem(k)) == "equipment");
	}
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPoison)) == "consumables");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood)) == "consumables");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kIngredient)) == "consumables");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kScroll)) == "consumables");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kSoulGem)) == "materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemOreIngot" })) == "materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Form("HearthFires.esm", 0x00300F)) == "materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kBook).Book(BookKind::kNote)) == "books-and-notes");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemClutter" })) == "everything-else");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kKey)) == "everything-else");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kOther)) == "everything-else");
}

TEST_CASE("minimal preset: quick store takes consumables and materials only")
{
	FakeGame g;
	g.Keyword("VendorItemOreIngot");
	const auto         p = ShippedPreset("minimal");
	const CompiledTree ct(p.tree, g.MakeResolver());
	CHECK(ct.Route(g.NewItem(ItemKind::kPotion).Facts()).quickStore);
	CHECK(ct.Route(g.NewItem(ItemKind::kMisc).Kw({ "VendorItemOreIngot" }).Facts()).quickStore);
	CHECK_FALSE(ct.Route(g.NewItem(ItemKind::kWeapon).Facts()).quickStore);
	CHECK_FALSE(ct.Route(g.NewItem(ItemKind::kMisc).Facts()).quickStore);
}

TEST_CASE("detailed preset: every category owns a storage, so items go straight to the finest match")
{
	FakeGame g;
	for (const auto k : { "WeapMaterialIron", "ArmorMaterialSteel", "ClothingRing" }) {
		g.Keyword(k);
	}
	const auto p = ShippedPreset("detailed");
	CHECK(p.requiredPlugins.empty());
	ForEachNode(p.tree.nodes, [](const Node& n, const Node*) {
		INFO(n.id);
		CHECK(n.storage);
	});
	const CompiledTree ct(p.tree, g.MakeResolver());
	CHECK(RouteId(ct, g.NewItem(ItemKind::kWeapon).WeaponType(1).Kw({ "WeapMaterialIron" })) == "weapons/iron");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Kw({ "ArmorMaterialSteel" })) == "armor/steel");
	CHECK(RouteId(ct, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Kw({ "ClothingRing" })) == "jewelry/rings");
}

TEST_CASE("detailed preset: weapons by material, staves and artifacts apart")
{
	FakeGame   g;
	const auto t = ShippedPreset("detailed").tree;
	auto       w = [&](std::int32_t a_type, std::initializer_list<std::string_view> a_kw) { return g.NewItem(ItemKind::kWeapon).WeaponType(a_type).Kw(a_kw); };
	CHECK(Classify(t, g, w(4, { "WeapMaterialDaedric", "DaedricArtifact" })) == "daedric-artifacts");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy).Kw({ "DaedricArtifact" })) == "daedric-artifacts");
	CHECK(Classify(t, g, w(8, { "WeapMaterialWood" })) == "weapons/staves");
	CHECK(Classify(t, g, w(7, { "WeapMaterialDaedric" })) == "weapons/daedric");
	CHECK(Classify(t, g, w(1, { "WeapMaterialDraugrHoned" })) == "weapons/ancient-nord");
	CHECK(Classify(t, g, w(5, { "DLC1WeapMaterialDragonbone" })) == "weapons/dragonbone");
	CHECK(Classify(t, g, w(2, { "DLC2WeaponMaterialStalhrim" })) == "weapons/stalhrim");
	CHECK(Classify(t, g, w(7, { "WeapMaterialWood" })) == "weapons/wood");
	CHECK(Classify(t, g, w(1, { "SomeModMaterial" })) == "weapons");
}

TEST_CASE("detailed preset: armor by material, with shields first and faction armor grouped")
{
	FakeGame   g;
	const auto t = ShippedPreset("detailed").tree;
	auto       a = [&](ArmorKind a_kind, std::initializer_list<std::string_view> a_kw) { return g.NewItem(ItemKind::kArmor).Armor(a_kind).Kw(a_kw); };
	CHECK(Classify(t, g, a(ArmorKind::kHeavy, { "ArmorShield", "ArmorMaterialSteel" })) == "armor/shields");
	CHECK(Classify(t, g, a(ArmorKind::kHeavy, { "ArmorMaterialIronBanded" })) == "armor/iron");
	CHECK(Classify(t, g, a(ArmorKind::kLight, { "ArmorMaterialElvenGilded" })) == "armor/elven");
	CHECK(Classify(t, g, a(ArmorKind::kLight, { "DLC2ArmorMaterialChitinLight" })) == "armor/chitin");
	CHECK(Classify(t, g, a(ArmorKind::kLight, { "ArmorNightingale" })) == "armor/guild-and-faction");
	CHECK(Classify(t, g, a(ArmorKind::kHeavy, { "DLC1ArmorMaterialDawnguard" })) == "armor/guild-and-faction");
	CHECK(Classify(t, g, a(ArmorKind::kLight, { "ArmorMaterialHide" })) == "armor/hide-and-fur");
	CHECK(Classify(t, g, a(ArmorKind::kLight, {})) == "armor");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { "ClothingCirclet" })) == "jewelry/circlets");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { "ClothingNecklace" })) == "jewelry/necklaces");
}

TEST_CASE("detailed preset: drinks by SkyUI's drink type, raw meat by form id, the other food stays together")
{
	FakeGame   g;
	const auto t = ShippedPreset("detailed").tree;
	auto       food = [&](const char* a_plugin, std::uint32_t a_id) { return g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood).Form(a_plugin, a_id); };
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kDrink).Form("Skyrim.esm", 0x034C5E)) == "food/drinks");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kDrink).Plugin("SomeMod.esp")) == "food/drinks");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPotion)) == "potions");
	CHECK(Classify(t, g, food("Skyrim.esm", 0x065C99)) == "food/raw");
	CHECK(Classify(t, g, food("Skyrim.esm", 0x065C97)) == "food");
	CHECK(Classify(t, g, food("HearthFires.esm", 0x003534)) == "food");
}

TEST_CASE("detailed preset: crafting materials split further")
{
	FakeGame   g;
	const auto t = ShippedPreset("detailed").tree;
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemAnimalPart" })) == "crafting-materials/animal-parts");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemFireword" })) == "crafting-materials/firewood");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Form("HearthFires.esm", 0x00300E).Kw({ "VendorItemFireword" })) == "crafting-materials/building-materials");
	CHECK(Classify(t, g, g.NewItem(ItemKind::kMisc).Kw({ "VendorItemOreIngot" })) == "crafting-materials/ores-and-ingots");
}

TEST_CASE("boobies preset: needs B.O.O.B.I.E.S. and sorts unusual weapons before the usual types")
{
	FakeGame   g = FullGame();
	const auto p = ShippedPreset("boobies");
	CHECK(p.requiredPlugins == std::vector<std::string>{ "BOOBIES_ImmersiveIcons.esp" });
	const auto& t = p.tree;
	auto        w = [&](std::int32_t a_type, std::initializer_list<std::string_view> a_kw) { return g.NewItem(ItemKind::kWeapon).WeaponType(a_type).Kw(a_kw); };
	CHECK(Classify(t, g, w(1, { "BoobiesWeapTypeKatana" })) == "weapons/eastern-blades");
	CHECK(Classify(t, g, w(6, { "BoobiesWeapTypeHalberd" })) == "weapons/polearms");
	CHECK(Classify(t, g, w(1, { "BoobiesWeapTypeRapier" })) == "weapons/rapiers-and-sabres");
	CHECK(Classify(t, g, w(0, {})) == "weapons/fist-weapons");
	CHECK(Classify(t, g, w(1, { "BoobiesWeapTypeClaws" })) == "weapons/fist-weapons");
	CHECK(Classify(t, g, w(1, {})) == "weapons/one-handed");
	CHECK(Classify(t, g, w(7, {})) == "weapons/bows-and-crossbows");
}

TEST_CASE("boobies preset: armor parts, garments and jewelry by B.O.O.B.I.E.S. keywords")
{
	FakeGame   g = FullGame();
	const auto t = ShippedPreset("boobies").tree;
	auto       a = [&](ArmorKind a_kind, std::initializer_list<int> a_slots, std::initializer_list<std::string_view> a_kw) {
        auto it = g.NewItem(ItemKind::kArmor).Armor(a_kind).Kw(a_kw);
        it.Slots(a_slots);
        return it;
	};
	CHECK(Classify(t, g, a(ArmorKind::kHeavy, { 57 }, { "BoobiesArmorPauldronHeavy" })) == "armor/armor-parts");
	CHECK(Classify(t, g, a(ArmorKind::kHeavy, { 32 }, { "ArmorCuirass" })) == "armor/heavy-armor");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 36 }, { "BoobiesArmorRing" })) == "jewelry");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 45 }, { "BoobiesArmorChoker" })) == "jewelry");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 56 }, { "BoobiesArmorBra" })) == "clothing/underwear");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 52 }, { "BoobiesArmorPantiesLight" })) == "clothing/underwear");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 46 }, { "BoobiesArmorCloak" })) == "clothing/cloaks");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 48 }, { "BoobiesArmorPouch" })) == "clothing/bags-and-pouches");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 44 }, { "BoobiesArmorFacemask" })) == "clothing/masks");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 49 }, { "BoobiesArmorSkirt" })) == "clothing/skirts");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 31 }, { "BoobiesArmorHat" })) == "clothing/hats-and-headgear");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 32 }, {})) == "clothing/full-outfits");
	CHECK(Classify(t, g, a(ArmorKind::kClothing, { 46 }, {})) == "clothing/tops");
}

TEST_CASE("boobies preset: spell tomes by school, and the other book kinds")
{
	FakeGame   g = FullGame();
	const auto t = ShippedPreset("boobies").tree;
	auto       b = [&](BookKind a_kind, std::initializer_list<std::string_view> a_kw) { return g.NewItem(ItemKind::kBook).Book(a_kind).Kw(a_kw); };
	for (const auto school : { "Alteration", "Conjuration", "Destruction", "Illusion", "Restoration" }) {
		INFO(school);
		CHECK(Classify(t, g, b(BookKind::kSpellTome, { std::string("BoobiesBookTypeSpell") + school })) == "books/spell-tomes/" + ToLower(school));
	}
	CHECK(Classify(t, g, b(BookKind::kSpellTome, {})) == "books/spell-tomes");
	CHECK(Classify(t, g, b(BookKind::kBook, { "BookTypeCrafting" })) == "books/crafting-manuals");
	CHECK(Classify(t, g, b(BookKind::kBook, { "BoobiesBookTypeJournal" })) == "books/journals");
	CHECK(Classify(t, g, b(BookKind::kBook, { "BookTypeMissive" })) == "books/notes-and-letters");
	CHECK(Classify(t, g, b(BookKind::kNote, {})) == "books/notes-and-letters");
	CHECK(Classify(t, g, b(BookKind::kBook, { "BoobiesBookTypeRecipe" })) == "books/recipes");
	CHECK(Classify(t, g, b(BookKind::kBook, {})) == "books");
}
