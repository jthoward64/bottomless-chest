// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include <catch2/matchers/catch_matchers_string.hpp>

using namespace Fx;

namespace
{
	Match M(std::string_view a_json)
	{
		return ParseMatch(json::parse(a_json));
	}

	json RoundTrip(std::string_view a_json)
	{
		return ToJson(ParseMatch(ToJson(M(a_json))));
	}
}

TEST_CASE("parse: item kinds by name, with Misc as an alias of MiscItem")
{
	CHECK(M(R"({"formType":"Weapon"})").kinds == std::vector{ ItemKind::kWeapon });
	CHECK(M(R"({"formType":["Armor","Ammo","Potion","Ingredient","Book","Scroll","SoulGem","MiscItem","Key","Light"]})").kinds.size() == 10u);
	CHECK(M(R"({"formType":"Misc"})").kinds == std::vector{ ItemKind::kMisc });
	CHECK(ToJson(M(R"({"formType":"Misc"})")).at("formType") == json::array({ "MiscItem" }));
	CHECK(ParseItemKind("Weapon") == ItemKind::kWeapon);
	CHECK(!ParseItemKind("weapon"));
	CHECK(!ParseItemKind(""));
	CHECK(std::string(ToString(ItemKind::kOther)) == "Other");
	CHECK(std::string(ToString(ItemKind::kSoulGem)) == "SoulGem");
}

TEST_CASE("parse: unknown or wrongly cased item kinds are rejected")
{
	CHECK_THROWS(M(R"({"formType":"Spell"})"));
	CHECK_THROWS(M(R"({"formType":"weapon"})"));
	CHECK_THROWS(M(R"({"formType":["Weapon","Nope"]})"));
	CHECK_THROWS(M(R"({"formType":5})"));
}

TEST_CASE("parse: weapon type aliases map to the game's values and serialise canonically")
{
	CHECK(M(R"({"weaponType":["HandToHand","HandToHandMelee"]})").weaponTypes == (std::vector<std::int32_t>{ 0, 0 }));
	CHECK(M(R"({"weaponType":["Sword","OneHandSword","Dagger","OneHandDagger","WarAxe","OneHandAxe","Mace","OneHandMace"]})").weaponTypes == (std::vector<std::int32_t>{ 1, 1, 2, 2, 3, 3, 4, 4 }));
	CHECK(M(R"({"weaponType":["Greatsword","TwoHandSword","Battleaxe","Warhammer","TwoHandAxe","Bow","Staff","Crossbow"]})").weaponTypes == (std::vector<std::int32_t>{ 5, 5, 6, 6, 6, 7, 8, 9 }));
	CHECK(ToJson(M(R"({"weaponType":["Warhammer","OneHandSword","HandToHandMelee"]})")).at("weaponType") == json::array({ "Battleaxe", "Sword", "HandToHand" }));
	CHECK_THROWS(M(R"({"weaponType":"Spear"})"));
	CHECK_THROWS(M(R"({"weaponType":"sword"})"));
}

TEST_CASE("parse: armor, alchemy and book types with their aliases")
{
	CHECK(M(R"({"armorType":["Light","Heavy","Clothing","None"]})").armorKinds == (std::vector{ ArmorKind::kLight, ArmorKind::kHeavy, ArmorKind::kClothing, ArmorKind::kClothing }));
	CHECK(M(R"({"weightClass":"Heavy"})").armorKinds == std::vector{ ArmorKind::kHeavy });
	CHECK(M(R"({"alchemyType":["Potion","Poison","Food","Drink"]})").alchKinds == (std::vector{ AlchKind::kPotion, AlchKind::kPoison, AlchKind::kFood, AlchKind::kDrink }));
	CHECK(M(R"({"bookType":["Book","SpellTome","SkillBook","Note"]})").bookKinds == (std::vector{ BookKind::kBook, BookKind::kSpellTome, BookKind::kSkillBook, BookKind::kNote }));
	CHECK_THROWS(M(R"({"armorType":"Medium"})"));
	CHECK_THROWS(M(R"({"alchemyType":"Drug"})"));
	CHECK_THROWS(M(R"({"bookType":"Journal"})"));
}

TEST_CASE("parse: keyword forms (list, string, object) land in the right sets")
{
	CHECK(M(R"({"keywords":["A","B"]})").keywordsAll == (std::vector<std::string>{ "A", "B" }));
	CHECK(M(R"({"keywords":"A"})").keywordsAll == (std::vector<std::string>{ "A" }));
	const auto m = M(R"({"keywords":{"allOf":["A"],"anyOf":"B","noneOf":["C","D"]}})");
	CHECK(m.keywordsAll == (std::vector<std::string>{ "A" }));
	CHECK(m.keywordsAny == (std::vector<std::string>{ "B" }));
	CHECK(m.keywordsNone == (std::vector<std::string>{ "C", "D" }));
	CHECK(M(R"({"keywords":{}})").Empty());
	CHECK_THROWS(M(R"({"keywords":5})"));
	CHECK_THROWS(M(R"({"keywords":[1,2]})"));
	CHECK_THROWS(M(R"({"keywords":{"anyOf":7}})"));
}

TEST_CASE("parse: slots as one number, a list, or allOf/anyOf/noneOf, limited to 30 to 61")
{
	CHECK(M(R"({"slots":32})").slotsAny == SlotMask({ 32 }));
	CHECK(M(R"({"slots":[30,61]})").slotsAny == SlotMask({ 30, 61 }));
	CHECK(M(R"({"slots":[61]})").slotsAny == 0x80000000u);
	const auto m = M(R"({"slots":{"allOf":[46,49],"anyOf":32,"noneOf":[52]}})");
	CHECK(m.slotsAll == SlotMask({ 46, 49 }));
	CHECK(m.slotsAny == SlotMask({ 32 }));
	CHECK(m.slotsNone == SlotMask({ 52 }));
	CHECK_THROWS(M(R"({"slots":29})"));
	CHECK_THROWS(M(R"({"slots":[62]})"));
	CHECK_THROWS(M(R"({"slots":[-1]})"));
	CHECK_THROWS(M(R"({"slots":["32"]})"));
	CHECK(ToJson(M(R"({"slots":[37,32]})")).at("slots") == json::parse(R"({"anyOf":[32,37]})"));
}

TEST_CASE("parse: ranges take min, max, both or neither")
{
	const auto m = M(R"({"weight":{"min":1},"value":{"max":5.5},"valuePerWeight":{"min":0,"max":2}})");
	CHECK((m.weight && m.weight->min == 1.0 && !m.weight->max));
	CHECK((m.value && !m.value->min && m.value->max == 5.5));
	CHECK((m.valuePerWeight && m.valuePerWeight->min == 0.0 && m.valuePerWeight->max == 2.0));
	const auto open = M(R"({"weight":{}})");
	CHECK((open.weight && !open.weight->min && !open.weight->max));
	CHECK_THROWS(M(R"({"weight":{"min":"heavy"}})"));
}

TEST_CASE("parse: range bounds are inclusive and either side may be open")
{
	const Range both{ 1.0, 3.0 };
	CHECK(both.Contains(1.0));
	CHECK(both.Contains(3.0));
	CHECK(!both.Contains(0.999));
	CHECK(!both.Contains(3.001));
	CHECK(Range{ std::nullopt, 2.0 }.Contains(-1e9));
	CHECK(Range{ 2.0, std::nullopt }.Contains(1e9));
	CHECK(Range{}.Contains(0));
	CHECK(!Range{ 5.0, 1.0 }.Contains(3.0));
}

TEST_CASE("parse: flags, names, plugins, form ids and lists")
{
	const auto m = M(R"({"enchanted":true,"tempered":false,"stolen":true,"name":"Iron","plugin":["Skyrim.esm","Mod.esp"],
		"formId":"Skyrim.esm|0x12EB7","inList":["A.esp|0x1"],"notInList":"B.esp|0x2"})");
	CHECK(m.enchanted == true);
	CHECK(m.tempered == false);
	CHECK(m.stolen == true);
	CHECK(m.nameContains == "Iron");
	CHECK(m.nameRegex.empty());
	CHECK(m.plugins.size() == 2u);
	CHECK(m.formIDs == (std::vector<std::string>{ "Skyrim.esm|0x12EB7" }));
	CHECK(m.inLists == (std::vector<std::string>{ "A.esp|0x1" }));
	CHECK(m.notInLists == (std::vector<std::string>{ "B.esp|0x2" }));
	const auto n = M(R"({"name":{"contains":"a","regex":"^b"}})");
	CHECK(n.nameContains == "a");
	CHECK(n.nameRegex == "^b");
	CHECK(M(R"({"formId":{"anyOf":["X.esp|1","Y.esp|2"]}})").formIDs.size() == 2u);
	CHECK_THROWS(M(R"({"enchanted":"yes"})"));
	CHECK_THROWS(M(R"({"formId":{"allOf":["X.esp|1"]}})"));
	CHECK_THROWS(M(R"({"plugin":3})"));
}

TEST_CASE("parse: nested anyOf, $comment, and the empty match")
{
	const auto m = M(R"({"$comment":"ignored","anyOf":[{"formType":"Weapon"},{"anyOf":[{"keywords":["A"]}]}]})");
	CHECK(m.anyOf.size() == 2u);
	CHECK(m.anyOf[1].anyOf.size() == 1u);
	CHECK(!ToJson(m).contains("$comment"));
	CHECK(M("{}").Empty());
	CHECK(M(R"({"$comment":"x"})").Empty());
	CHECK(!M(R"({"enchanted":false})").Empty());
	CHECK(!M(R"({"anyOf":[{}]})").Empty());
}

TEST_CASE("parse: unknown fields and non-object matches are rejected")
{
	CHECK_THROWS(M(R"({"bogus":1})"));
	CHECK_THROWS(M(R"({"FormType":"Weapon"})"));
	CHECK_THROWS(M("[]"));
	CHECK_THROWS(M(R"("Weapon")"));
	CHECK_THROWS(M(R"({"anyOf":[{"bogus":1}]})"));
	CHECK_THROWS(M(R"({"anyOf":["x"]})"));
}

TEST_CASE("parse: typos inside keywords, slots, name and ranges are rejected, not ignored")
{
	CHECK_THROWS(M(R"({"keywords":{"oneOf":["A"]}})"));
	CHECK_THROWS(M(R"({"keywords":{"anyOf":["A"],"nonOf":["B"]}})"));
	CHECK_THROWS(M(R"({"slots":{"any":[32]}})"));
	CHECK_THROWS(M(R"({"name":{"contain":"x"}})"));
	CHECK_THROWS(M(R"({"weight":{"minimum":1}})"));
	CHECK_THROWS(M(R"({"formId":{"anyOf":["A.esp|1"],"noneOf":["B.esp|2"]}})"));
	CHECK_NOTHROW(M(R"({"formId":{"anyOf":["A.esp|1"]}})"));
}

TEST_CASE("parse: ranges must be objects, slots whole numbers and names text or objects")
{
	for (const auto bad : { R"({"weight":5})", R"({"value":[1,2]})", R"({"valuePerWeight":"cheap"})", R"({"weight":{"max":true}})",
			 R"({"slots":32.5})", R"({"slots":[32.0]})", R"({"slots":true})", R"({"slots":{"anyOf":["32"]}})", R"({"name":5})", R"({"name":["x"]})" }) {
		INFO(bad);
		CHECK_THROWS(M(bad));
	}
}

TEST_CASE("parse: an invalid name regex is rejected with the reason")
{
	CHECK_THROWS_WITH(M(R"({"name":{"regex":"(unclosed"}})"), Catch::Matchers::ContainsSubstring("(unclosed"));
	CHECK_THROWS(M(R"({"anyOf":[{"name":{"regex":"[a-"}}]})"));
	CHECK_NOTHROW(M(R"({"name":{"regex":"^(iron|steel) (sword|dagger)$"}})"));
}

TEST_CASE("parse: categories take only their own fields, plus $comment")
{
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","storgae":true}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","children":[{"name":"B","quickstore":true}]}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":["A"]})"));
	CHECK_NOTHROW(TreeOf(R"({"nodes":[{"name":"A","$comment":"why","id":"a","storage":true,"quickStore":false,"requires":[],"match":{},"children":[]}]})"));
	CHECK_NOTHROW(TreeOf(R"({"preset":"p","id":"p","name":"P","description":"d","requires":[],"nodes":[]})"));
}

TEST_CASE("parse: every field survives a round trip unchanged")
{
	const auto full = R"({
		"formType":["Armor","Weapon"],
		"keywords":{"allOf":["A"],"anyOf":["B","C"],"noneOf":["D"]},
		"weaponType":["Sword","Bow"],
		"armorType":["Light","Clothing"],
		"slots":{"allOf":[46,49],"anyOf":[32],"noneOf":[52,61]},
		"alchemyType":["Poison"],
		"bookType":["Note"],
		"weight":{"min":0.5},"value":{"max":100},"valuePerWeight":{"min":1,"max":2},
		"enchanted":true,"tempered":false,"stolen":false,
		"name":{"contains":"Iron","regex":"^I"},
		"plugin":["Skyrim.esm"],"formId":["Skyrim.esm|0x1"],"inList":["A.esp|0x2"],"notInList":["B.esp|0x3"],
		"anyOf":[{"formType":["Key"]},{"keywords":{"allOf":["E"]}}]
	})";
	const auto once = ToJson(M(full));
	CHECK(RoundTrip(full) == once);
	CHECK(once.at("slots").at("noneOf") == json::array({ 52, 61 }));
	CHECK(once.at("anyOf").size() == 2u);
	CHECK(ToJson(M("{}")) == json::object());
}

TEST_CASE("parse: node ids derive from names and parents unless given")
{
	const auto t = TreeOf(R"j({"nodes":[
		{"name":"Raw food (Gourmet)","children":[{"name":"Fish & Chips!"},{"name":"x","id":"custom"}]},
		{"name":"!!!"},
		{"name":"  Two   Words  "}
	]})j");
	CHECK(t.nodes[0].id == "raw-food-gourmet");
	CHECK(t.nodes[0].children[0].id == "raw-food-gourmet/fish-chips");
	CHECK(t.nodes[0].children[1].id == "custom");
	CHECK(t.nodes[1].id == "node");
	CHECK(t.nodes[2].id == "two-words");
}

TEST_CASE("parse: node defaults and fields")
{
	const auto t = TreeOf(R"({"preset":"p","nodes":[{"name":"A"},{"name":"B","storage":true,"quickStore":true,"requires":"X.esp","match":{"formType":"Key"}}]})");
	CHECK(t.preset == "p");
	CHECK(!t.nodes[0].storage);
	CHECK(!t.nodes[0].quickStore);
	CHECK(t.nodes[0].match.Empty());
	CHECK(t.nodes[0].requiredPlugins.empty());
	CHECK((t.nodes[1].storage && t.nodes[1].quickStore));
	CHECK(t.nodes[1].requiredPlugins == (std::vector<std::string>{ "X.esp" }));
	CHECK(TreeOf(R"({"nodes":[]})").nodes.size() == 0u);
	CHECK(TreeOf(R"({"nodes":[]})").preset == "");
}

TEST_CASE("parse: malformed trees are rejected")
{
	CHECK_THROWS(TreeOf(R"({})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"storage":true}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":5}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","storage":"yes"}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","match":{"bogus":1}}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","children":[{"name":"B","match":{"slots":[99]}}]}]})"));
}

TEST_CASE("parse: duplicate ids anywhere in the tree are rejected")
{
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"X"},{"name":"x"}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","id":"same"},{"name":"B","children":[{"name":"C","id":"same"}]}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","children":[{"name":"B"},{"name":"b"}]}]})"));
	CHECK_NOTHROW(TreeOf(R"({"nodes":[{"name":"A","children":[{"name":"B"}]},{"name":"B"}]})"));
}

TEST_CASE("parse: a tree round trip keeps ids, flags, requires and order")
{
	const auto t = TreeOf(R"({"preset":"x","nodes":[
		{"name":"A","storage":true,"quickStore":true,"crafting":true,"requires":["M.esp"],"match":{"formType":"Key"},
		 "children":[{"name":"B","id":"bee"},{"name":"C","storage":true}]},
		{"name":"D"}]})");
	const auto j = ToJson(t);
	const auto again = ParseTree(j);
	CHECK(ToJson(again) == j);
	CHECK(j.at("preset") == "x");
	CHECK(j.at("nodes")[0].at("children")[0].at("id") == "bee");
	CHECK(j.at("nodes")[0].at("requires") == json::array({ "M.esp" }));
	CHECK(j.at("nodes")[0].at("crafting") == true);
	CHECK(j.at("nodes")[1].at("crafting") == false);
	CHECK(j.at("nodes")[1].at("priority") == 0);
	CHECK(TreeOf(R"({"nodes":[{"name":"x","priority":-3}]})").nodes[0].priority == -3);
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"x","priority":"high"}]})"));
	CHECK(!j.at("nodes")[1].contains("requires"));
	CHECK(j.at("nodes")[1].at("children") == json::array());
}

TEST_CASE("tree helpers: FindNode, ForEachNode order and StorageNodeIds")
{
	const auto t = TreeOf(R"({"nodes":[
		{"name":"A","storage":true,"children":[{"name":"B"},{"name":"C","storage":true,"children":[{"name":"D","storage":true}]}]},
		{"name":"E"}]})");
	CHECK(FindNode(t.nodes, "a/c/d") != nullptr);
	CHECK(FindNode(t.nodes, "a/c/d")->name == "D");
	CHECK(FindNode(t.nodes, "a/x") == nullptr);
	CHECK(FindNode(t.nodes, "") == nullptr);
	CHECK(FindNode({}, "a") == nullptr);
	std::vector<std::string> seen;
	std::vector<std::string> parents;
	ForEachNode(t.nodes, [&](const Node& n, const Node* p) {
		seen.push_back(n.id);
		parents.push_back(p ? p->id : "-");
	});
	CHECK(seen == (std::vector<std::string>{ "a", "a/b", "a/c", "a/c/d", "e" }));
	CHECK(parents == (std::vector<std::string>{ "-", "a", "a", "a/c", "-" }));
	CHECK(StorageNodeIds(t) == (std::vector<std::string>{ "a", "a/c", "a/c/d" }));
	CHECK(StorageNodeIds(TreeOf(R"({"nodes":[{"name":"x"}]})")).empty());
}

TEST_CASE("tree helpers: crafting storages are flagged ones and every storage below a flagged node")
{
	const auto t = TreeOf(R"({"nodes":[
		{"name":"Mats","storage":true,"crafting":true,"children":[{"name":"Ore","storage":true},{"name":"Plain"}]},
		{"name":"Food","crafting":true,"children":[{"name":"Raw","storage":true,"children":[{"name":"Meat","storage":true}]}]},
		{"name":"Books","storage":true,"children":[{"name":"Recipes","storage":true,"crafting":true},{"name":"Notes","storage":true}]},
		{"name":"Keys","storage":true}]})");
	CHECK(CraftingStorageIds(t) == (std::vector<std::string>{ "mats", "mats/ore", "food/raw", "food/raw/meat", "books/recipes" }));
	CHECK(CraftingStorageIds(TreeOf(R"({"nodes":[{"name":"x","storage":true}]})")).empty());
	CHECK(!TreeOf(R"({"nodes":[{"name":"x"}]})").nodes[0].crafting);
}

TEST_CASE("tree helpers: a branch's storages are its own and every active one below it")
{
	const auto t = TreeOf(R"({"nodes":[
		{"name":"Weapons","storage":true,"children":[{"name":"Bows","storage":true},{"name":"Swords"},
			{"name":"Modded","storage":true,"children":[{"name":"Deep","storage":true}]}]},
		{"name":"Food","children":[{"name":"Raw","storage":true}]},
		{"name":"Keys","storage":true}]})");
	CHECK(BranchStorageIds(t, "weapons", {}) == (std::vector<std::string>{ "weapons", "weapons/bows", "weapons/modded", "weapons/modded/deep" }));
	CHECK(BranchStorageIds(t, "weapons", { "weapons/modded" }) == (std::vector<std::string>{ "weapons", "weapons/bows" }));
	CHECK(BranchStorageIds(t, "food", {}) == (std::vector<std::string>{ "food/raw" }));
	CHECK(BranchStorageIds(t, "keys", {}) == (std::vector<std::string>{ "keys" }));
	CHECK(BranchStorageIds(t, "weapons/swords", {}).empty());
	CHECK(BranchStorageIds(t, "gone", {}).empty());
	CHECK(BranchStorageIds(t, "food", { "food" }).empty());
}

TEST_CASE("tree helpers: inactive nodes are those missing a plugin, with all their descendants")
{
	const auto t = TreeOf(R"({"nodes":[
		{"name":"A","requires":"Gone.esp","children":[{"name":"B","children":[{"name":"C"}]}]},
		{"name":"D","requires":["Here.esp","Gone.esp"]},
		{"name":"E","requires":"here.ESP","children":[{"name":"F","requires":"Gone.esp"},{"name":"G"}]},
		{"name":"H"}]})");
	const auto loaded = [](std::string_view p) { return ToLower(p) == "here.esp"; };
	CHECK(InactiveNodeIds(t, loaded) == (std::vector<std::string>{ "a", "a/b", "a/b/c", "d", "e/f" }));
	CHECK(InactiveNodeIds(t, [](std::string_view) { return true; }) == std::vector<std::string>{});
	CHECK(InactiveNodeIds(t, nullptr) == (std::vector<std::string>{ "a", "a/b", "a/b/c", "d", "e", "e/f", "e/g" }));
}

TEST_CASE("presets: id and name are required; description and requires are optional")
{
	const auto p = ParsePreset(json::parse(R"({"id":"p","name":"P","requires":"X.esp","nodes":[{"name":"A"}]})"));
	CHECK(p.id == "p");
	CHECK(p.name == "P");
	CHECK(p.description == "");
	CHECK(p.requiredPlugins == (std::vector<std::string>{ "X.esp" }));
	CHECK(p.tree.preset == "p");
	CHECK(p.tree.nodes.size() == 1u);
	CHECK_THROWS(ParsePreset(json::parse(R"({"name":"P","nodes":[]})")));
	CHECK_THROWS(ParsePreset(json::parse(R"({"id":"p","nodes":[]})")));
	CHECK_THROWS(ParsePreset(json::parse(R"({"id":"p","name":"P"})")));
	CHECK(ParsePreset(json::parse(R"({"id":"q","name":"Q","preset":"ignored","nodes":[]})")).tree.preset == "q");
}

TEST_CASE("text: ToLower is ASCII-only and leaves other bytes alone")
{
	CHECK(ToLower("AbC-123_XYZ") == "abc-123_xyz");
	CHECK(ToLower("") == "");
	CHECK(ToLower("\xC3\x84") == "\xC3\x84");
}

TEST_CASE("parse: a category's items are a string or a list, kept through a round trip")
{
	const auto t = TreeOf(R"({"nodes":[{"name":"A","items":["Skyrim.esm|0x12EB7","Mod.esp|0x801"]},{"name":"B","items":"X.esp|0x1"},{"name":"C"}]})");
	CHECK(t.nodes[0].items == std::vector<std::string>{ "Skyrim.esm|0x12EB7", "Mod.esp|0x801" });
	CHECK(t.nodes[1].items == std::vector<std::string>{ "X.esp|0x1" });
	const auto j = ToJson(t);
	CHECK(j.at("nodes")[0].at("items").size() == 2u);
	CHECK(!j.at("nodes")[2].contains("items"));
	CHECK(ToJson(ParseTree(j)) == j);
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","items":5}]})"));
	CHECK_THROWS(TreeOf(R"({"nodes":[{"name":"A","item":["X.esp|0x1"]}]})"));
}

TEST_CASE("exports: file names keep letters, digits, - and _, turn spaces into -, and stop at 60")
{
	CHECK(ExportFileStem("My Setup") == "My-Setup");
	CHECK(ExportFileStem("  lots   of  space ") == "lots-of-space");
	CHECK(ExportFileStem("../../evil\\path:name*?") == "evilpathname");
	CHECK(ExportFileStem("keep_this-one") == "keep_this-one");
	CHECK(ExportFileStem("???").empty());
	CHECK(ExportFileStem("").empty());
	CHECK(ExportFileStem(std::string(100, 'a')).size() == 60u);
	CHECK(ExportFileStem("ends with dash -") == "ends-with-dash");
}

TEST_CASE("exports: an export reads back as a preset with the same categories")
{
	const auto t = TreeOf(R"({"nodes":[
		{"name":"Mats","storage":true,"crafting":true,"priority":2,"children":[{"name":"Ore","storage":true,"items":["Skyrim.esm|0x5ACE4"]}]},
		{"name":"Keys","storage":true,"quickStore":true,"requires":["Mod.esp"],"match":{"formType":"Key"}}]})");
	const auto j = ExportPreset(t, "My Setup");
	CHECK(j.at("id") == "My-Setup");
	CHECK(j.at("name") == "My Setup");
	const auto p = ParsePreset(j);
	CHECK(p.id == "My-Setup");
	CHECK(p.name == "My Setup");
	CHECK(ToJson(p.tree).at("nodes") == ToJson(t).at("nodes"));
}
