// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

using namespace Fx;

namespace
{
	std::vector<ImportedRule> Import(std::string_view a_rules)
	{
		return ImportInventoryInjector(json::parse(std::string(R"({"rules":)") + std::string(a_rules) + "}"));
	}

	// compiles one imported rule's match, as the imported tree would
	bool Matches(const FakeGame& a_game, const ImportedRule& a_rule, const Item& a_item)
	{
		return CompiledMatch(a_rule.match, a_game.MakeResolver()).Test(a_item.Facts());
	}

	std::string GroupName(std::optional<ItemKind> a_kind)
	{
		return a_kind ? std::string(ToString(*a_kind)) : std::string("Other");
	}

	std::string Utf16(std::u16string_view a_text, bool a_bom = true)
	{
		std::string out = a_bom ? std::string("\xFF\xFE", 2) : std::string{};
		for (const char16_t c : a_text) {
			out.push_back(static_cast<char>(c & 0xFF));
			out.push_back(static_cast<char>(c >> 8));
		}
		return out;
	}
}

TEST_CASE("import: a supported rule keeps its kind, label and conditions")
{
	const auto r = Import(R"([{"match":{"formType":"Armor","keywords":{"anyOf":["A","B"]},"weightClass":"Heavy","formId":"Skyrim.esm|0x1"},"assign":{"subTypeDisplay":"$Plate"}}])");
	REQUIRE(r.size() == 1u);
	CHECK(r[0].kind == ItemKind::kArmor);
	CHECK(r[0].label == "$Plate");
	CHECK(r[0].match.kinds == std::vector{ ItemKind::kArmor });
	CHECK(r[0].match.keywordsAny == std::vector<std::string>{ "A", "B" });
	CHECK(r[0].match.formIDs == std::vector<std::string>{ "Skyrim.esm|0x1" });
	REQUIRE(r[0].match.anyOf.size() == 1u);
	CHECK(r[0].match.anyOf[0].armorKinds == std::vector{ ArmorKind::kHeavy });
}

TEST_CASE("import: subTypeDisplay is preferred over iconLabel, which is the fallback")
{
	auto r = Import(R"([{"match":{"formType":"Book"},"assign":{"subTypeDisplay":"$A","iconLabel":"b"}}])");
	CHECK(r[0].label == "$A");
	r = Import(R"([{"match":{"formType":"Book"},"assign":{"iconLabel":"map"}}])");
	CHECK(r[0].label == "map");
	r = Import(R"([{"match":{"formType":"Book"},"assign":{"subTypeDisplay":5,"iconLabel":"map"}}])");
	CHECK(r[0].label == "map");
}

TEST_CASE("import: in a list, only the last value counts, as each replaces the one before in InventoryInjector")
{
	auto r = Import(R"([{"match":{"formType":"Book","keywords":["A","B"],"formId":["X.esp|1","Y.esp|2"]},"assign":{"iconLabel":"x"}}])");
	REQUIRE(r.size() == 1u);
	CHECK(r[0].match.keywordsAll == std::vector<std::string>{ "B" });
	CHECK(r[0].match.keywordsAny.empty());
	CHECK(r[0].match.formIDs == std::vector<std::string>{ "Y.esp|2" });
	r = Import(R"([{"match":{"formType":["Spell","Book"]},"assign":{"iconLabel":"x"}}])");
	REQUIRE(r.size() == 1u);
	CHECK(r[0].kind == ItemKind::kBook);
	r = Import(R"([{"match":{"formType":"Book","keywords":"A"},"assign":{"iconLabel":"x"}}])");
	CHECK(r[0].match.keywordsAll == std::vector<std::string>{ "A" });
}

TEST_CASE("import: anyOf gives alternatives; an empty list or an object without anyOf sets no condition")
{
	auto r = Import(R"([{"match":{"formType":"Book","keywords":{"anyOf":["A",["B","C"]]},"formId":{"anyOf":["X.esp|1","Y.esp|2"]}},"assign":{"iconLabel":"x"}}])");
	CHECK(r[0].match.keywordsAny == std::vector<std::string>{ "A", "B", "C" });
	CHECK(r[0].match.formIDs == std::vector<std::string>{ "X.esp|1", "Y.esp|2" });
	r = Import(R"([{"match":{"formType":"Book","keywords":[],"formId":{"allOf":["X.esp|1"]},"subType":{"anyOf":"Food"}},"assign":{"iconLabel":"x"}}])");
	REQUIRE(r.size() == 1u);
	CHECK(r[0].match.keywordsAll.empty());
	CHECK(r[0].match.formIDs.empty());
	CHECK(r[0].match.anyOf.empty());
	CHECK(r[0].match.kinds == std::vector{ ItemKind::kBook });
}

TEST_CASE("import: form types are matched case-insensitively by InventoryInjector's names")
{
	auto r = Import(R"([{"match":{"formType":"armor"},"assign":{"iconLabel":"a"}},{"match":{"formType":"MISCITEM"},"assign":{"iconLabel":"b"}},
		{"match":{"formType":"Misc"},"assign":{"iconLabel":"c"}},{"match":{"formType":"Spell"},"assign":{"iconLabel":"d"}},
		{"match":{"formType":{"anyOf":["Potion","Ingredient"]}},"assign":{"iconLabel":"e"}}])");
	REQUIRE(r.size() == 3u);
	CHECK(r[0].kind == ItemKind::kArmor);
	CHECK(r[1].kind == ItemKind::kMisc);
	CHECK(!r[2].kind);
	CHECK(r[2].match.kinds == std::vector{ ItemKind::kPotion, ItemKind::kIngredient });
}

TEST_CASE("import: potion subTypes are SkyUI's food, drink and poison; effect-based ones are dropped")
{
	FakeGame g;
	auto     r = Import(R"([{"match":{"formType":"Potion","subType":"food"},"assign":{"iconLabel":"f"}},
		{"match":{"formType":"Potion","subType":"Drink"},"assign":{"iconLabel":"d"}},
		{"match":{"formType":"Potion","subType":"Poison"},"assign":{"iconLabel":"p"}},
		{"match":{"formType":"Potion","subType":{"anyOf":["Food","Drink"]}},"assign":{"iconLabel":"fd"}}])");
	REQUIRE(r.size() == 4u);
	const auto food = g.NewItem(ItemKind::kPotion).Alch(AlchKind::kFood);
	const auto drink = g.NewItem(ItemKind::kPotion).Alch(AlchKind::kDrink);
	const auto poison = g.NewItem(ItemKind::kPotion).Alch(AlchKind::kPoison);
	CHECK(Matches(g, r[0], food));
	CHECK_FALSE(Matches(g, r[0], drink));
	CHECK(Matches(g, r[1], drink));
	CHECK_FALSE(Matches(g, r[1], food));
	CHECK(Matches(g, r[2], poison));
	CHECK((Matches(g, r[3], food) && Matches(g, r[3], drink)));
	CHECK_FALSE(Matches(g, r[3], poison));
	for (const auto bad : { "Potion", "Health", "MagickaRate", "FireResist", "ElectricResist", "Bogus" }) {
		INFO(bad);
		CHECK(Import(std::string(R"([{"match":{"formType":"Potion","subType":")") + bad + R"("},"assign":{"iconLabel":"x"}}])").empty());
	}
}

TEST_CASE("import: weapon subTypes follow SkyUI, including warhammers, pickaxes and wood axes")
{
	FakeGame g;
	g.Keyword("WeapTypeWarhammer");
	const auto rule = [](std::string_view a_subType) {
		const auto r = Import(std::string(R"([{"match":{"formType":"Weapon","subType":")") + std::string(a_subType) + R"("},"assign":{"iconLabel":"x"}}])");
		REQUIRE(r.size() == 1u);
		return r[0];
	};
	const auto weapon = [&](std::int32_t a_type) { return g.NewItem(ItemKind::kWeapon).WeaponType(a_type); };
	CHECK(Matches(g, rule("Melee"), weapon(0)));
	CHECK(Matches(g, rule("Sword"), weapon(1)));
	CHECK_FALSE(Matches(g, rule("Sword"), weapon(2)));
	CHECK(Matches(g, rule("Crossbow"), weapon(9)));
	const auto hammer = weapon(6).Kw({ "WeapTypeWarhammer" });
	CHECK(Matches(g, rule("Warhammer"), hammer));
	CHECK_FALSE(Matches(g, rule("Battleaxe"), hammer));
	CHECK(Matches(g, rule("Battleaxe"), weapon(6)));
	CHECK_FALSE(Matches(g, rule("Warhammer"), weapon(6)));
	CHECK(Matches(g, rule("Pickaxe"), weapon(3).Form("Skyrim.esm", 0x0E3C16)));
	CHECK_FALSE(Matches(g, rule("Pickaxe"), weapon(3)));
	CHECK(Matches(g, rule("WoodAxe"), weapon(3).Form("Skyrim.esm", 0x02F2F4)));
	for (const auto bad : { "WarAxe", "Spear", "Katana" }) {
		INFO(bad);
		CHECK(Import(std::string(R"([{"match":{"formType":"Weapon","subType":")") + bad + R"("},"assign":{"iconLabel":"x"}}])").empty());
	}
}

TEST_CASE("import: weaponType takes the game's weapon type names, case-insensitively")
{
	auto r = Import(R"([{"match":{"formType":"Weapon","weaponType":"onehandsword"},"assign":{"iconLabel":"x"}},
		{"match":{"formType":"Weapon","weaponType":{"anyOf":["TwoHandAxe","Bow"]}},"assign":{"iconLabel":"y"}},
		{"match":{"formType":"Weapon","weaponType":"Sword"},"assign":{"iconLabel":"z"}}])");
	REQUIRE(r.size() == 2u);
	CHECK(r[0].match.weaponTypes == std::vector<std::int32_t>{ 1 });
	CHECK(r[1].match.weaponTypes == std::vector<std::int32_t>{ 6, 7 });
}

TEST_CASE("import: weightClass follows SkyUI, with clothing and jewelry told apart by vendor keyword")
{
	FakeGame g;
	g.Keyword("VendorItemClothing");
	g.Keyword("VendorItemJewelry");
	const auto r = Import(R"([{"match":{"formType":"Armor","weightClass":"Clothing"},"assign":{"iconLabel":"c"}},
		{"match":{"formType":"Armor","weightClass":"jewelry"},"assign":{"iconLabel":"j"}},
		{"match":{"formType":"Armor","weightClass":{"anyOf":["Light","Heavy"]}},"assign":{"iconLabel":"a"}},
		{"match":{"formType":"Armor","weightClass":"Other"},"assign":{"iconLabel":"o"}}])");
	REQUIRE(r.size() == 3u);
	const auto clothes = [&](std::initializer_list<std::string_view> a_kw) { return g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kClothing).Kw(a_kw); };
	CHECK(Matches(g, r[0], clothes({ "VendorItemClothing" })));
	CHECK(Matches(g, r[0], clothes({ "VendorItemClothing", "VendorItemJewelry" })));
	CHECK_FALSE(Matches(g, r[0], clothes({})));
	CHECK(Matches(g, r[1], clothes({ "VendorItemJewelry" })));
	CHECK_FALSE(Matches(g, r[1], clothes({ "VendorItemClothing", "VendorItemJewelry" })));
	CHECK(Matches(g, r[2], g.NewItem(ItemKind::kArmor).Armor(ArmorKind::kHeavy)));
	CHECK_FALSE(Matches(g, r[2], clothes({ "VendorItemClothing" })));
}

TEST_CASE("import: subType and weightClass together must both hold")
{
	FakeGame g;
	const auto r = Import(R"([{"match":{"formType":"Potion","subType":{"anyOf":["Food","Drink"]},"weightClass":{"anyOf":["Light","Heavy"]}},"assign":{"iconLabel":"x"}}])");
	REQUIRE(r.size() == 1u);
	const auto item = [&](AlchKind a_alch, ArmorKind a_armor) { return g.NewItem(ItemKind::kPotion).Alch(a_alch).Armor(a_armor); };
	CHECK(Matches(g, r[0], item(AlchKind::kFood, ArmorKind::kLight)));
	CHECK(Matches(g, r[0], item(AlchKind::kDrink, ArmorKind::kHeavy)));
	CHECK_FALSE(Matches(g, r[0], item(AlchKind::kFood, ArmorKind::kNone)));
	CHECK_FALSE(Matches(g, r[0], item(AlchKind::kPoison, ArmorKind::kLight)));
}

TEST_CASE("import: $ fields are comments; iconColor and other fields that cannot be checked drop the rule")
{
	CHECK(Import(R"([{"match":{"formType":"Book","$note":{"anything":1}},"assign":{"iconLabel":"x"}}])").size() == 1u);
	for (const auto bad : { R"("iconColor":"#fff")", R"("effectKeywords":["X"])", R"("school":"Alteration")", R"("isEnchanted":true)",
			 R"("subType":"Cuirass")", R"("keywords":5)", R"("keywords":null)", R"("formId":{"anyOf":[1]})" }) {
		INFO(bad);
		CHECK(Import(std::string(R"([{"match":{"formType":"Armor",)") + bad + R"(},"assign":{"iconLabel":"x"}}])").empty());
	}
}

TEST_CASE("import: rules without a usable label, match or assign are skipped")
{
	const auto r = Import(R"([
		{"match":{"formType":"Book"}},
		{"assign":{"iconLabel":"x"}},
		{"match":{"formType":"Book"},"assign":{}},
		{"match":{"formType":"Book"},"assign":{"iconLabel":""}},
		{"match":{"formType":"Book"},"assign":"x"},
		{"match":"Book","assign":{"iconLabel":"x"}},
		"not a rule",
		{"match":{"$only":"comment"},"assign":{"iconLabel":"x"}},
		{"match":{},"assign":{"iconLabel":"x"}}
	])");
	CHECK(r.empty());
}

TEST_CASE("import: a file without rules is malformed")
{
	CHECK_THROWS(ImportInventoryInjector(json::parse("{}")));
	CHECK(Import("[]").empty());
}

TEST_CASE("import tree: one storage per item type in first-seen order, the untyped group last without storage")
{
	const auto rules = Import(R"([
		{"match":{"keywords":["K"]},"assign":{"iconLabel":"Misc thing"}},
		{"match":{"formType":"Potion"},"assign":{"subTypeDisplay":"$ItemFoodBread"}},
		{"match":{"formType":"Armor"},"assign":{"subTypeDisplay":"$ArmorEarCuffs"}},
		{"match":{"formType":"Potion"},"assign":{"subTypeDisplay":"$ItemPotionHealth"}}
	])");
	const auto tree = BuildImportedTree(rules, GroupName, nullptr);
	CHECK(tree.preset == "inventory-injector");
	REQUIRE(tree.nodes.size() == 3u);
	CHECK(tree.nodes[0].id == "i4/potion");
	CHECK(tree.nodes[1].id == "i4/armor");
	CHECK(tree.nodes[2].id == "i4/other");
	CHECK((tree.nodes[0].storage && tree.nodes[1].storage && !tree.nodes[2].storage));
	CHECK(tree.nodes[0].match.kinds == std::vector{ ItemKind::kPotion });
	CHECK(tree.nodes[2].match.Empty());
	CHECK(tree.nodes[0].name == "Potion");
	for (const auto& g : tree.nodes) {
		for (const auto& c : g.children) {
			CHECK(!c.storage);
		}
	}
	CHECK_NOTHROW(ParseTree(ToJson(tree)));
}

TEST_CASE("import tree: rules with the same label merge into one category with alternatives")
{
	const auto rules = Import(R"([
		{"match":{"formType":"Armor","keywords":["A"]},"assign":{"subTypeDisplay":"$Horns"}},
		{"match":{"formType":"Armor","keywords":["B"]},"assign":{"subTypeDisplay":"$HornsLight"}},
		{"match":{"formType":"Weapon","keywords":["C"]},"assign":{"subTypeDisplay":"$Horns"}}
	])");
	const std::unordered_map<std::string, std::string> names{ { "$HornsLight", "Horns" } };
	const auto tree = BuildImportedTree(rules, GroupName, [&](std::string_view k) -> std::optional<std::string> {
		const auto it = names.find(std::string(k));
		return it == names.end() ? std::nullopt : std::optional<std::string>(it->second);
	});
	const auto armor = FindNode(tree.nodes, "i4/armor");
	REQUIRE((armor && armor->children.size() == 1));
	CHECK(armor->children[0].id == "i4/armor/horns");
	CHECK(armor->children[0].match.anyOf.size() == 2u);
	const auto weapon = FindNode(tree.nodes, "i4/weapon");
	CHECK((weapon && weapon->children.size() == 1 && weapon->children[0].match.anyOf.size() == 1));
}

TEST_CASE("import tree: a category whose rules come later is tried first, as later rules win in InventoryInjector")
{
	FakeGame g;
	g.Keyword("General");
	g.Keyword("Specific");
	const auto rules = Import(R"([
		{"match":{"formType":"Armor","keywords":["General"]},"assign":{"subTypeDisplay":"$General"}},
		{"match":{"formType":"Armor","keywords":["Specific"]},"assign":{"subTypeDisplay":"$Specific"}},
		{"match":{"formType":"Armor","keywords":["Other"]},"assign":{"subTypeDisplay":"$Other"}},
		{"match":{"formType":"Armor","keywords":["Again"]},"assign":{"subTypeDisplay":"$General"}}
	])");
	const auto tree = BuildImportedTree(rules, GroupName, nullptr);
	std::vector<std::string> order;
	for (const auto& c : FindNode(tree.nodes, "i4/armor")->children) {
		order.push_back(c.name);
	}
	CHECK(order == std::vector<std::string>{ "General", "Other", "Specific" });
	const auto specificOnly = BuildImportedTree(Import(R"([
		{"match":{"formType":"Armor","keywords":["General"]},"assign":{"subTypeDisplay":"$General"}},
		{"match":{"formType":"Armor","keywords":["Specific"]},"assign":{"subTypeDisplay":"$Specific"}}
	])"), GroupName, nullptr);
	CHECK(Classify(specificOnly, g, g.NewItem(ItemKind::kArmor).Kw({ "General", "Specific" })) == "i4/armor/specific");
}

TEST_CASE("import tree: labels read as words when no translation exists")
{
	const auto rules = Import(R"([
		{"match":{"formType":"Potion"},"assign":{"subTypeDisplay":"$ItemFoodBread"}},
		{"match":{"formType":"Armor"},"assign":{"subTypeDisplay":"$ArmorEarCuffs"}},
		{"match":{"formType":"Weapon"},"assign":{"subTypeDisplay":"$WeapTypeHalberd"}},
		{"match":{"formType":"Armor"},"assign":{"subTypeDisplay":"$Armor"}},
		{"match":{"formType":"Armor"},"assign":{"subTypeDisplay":"$Armored_Plate"}},
		{"match":{"formType":"Book"},"assign":{"subTypeDisplay":"$DLCBook"}},
		{"match":{"formType":"Book"},"assign":{"iconLabel":"map"}},
		{"match":{"formType":"MiscItem"},"assign":{"iconLabel":"$"}}
	])");
	const auto tree = BuildImportedTree(rules, GroupName, [](std::string_view) { return std::optional<std::string>(""); });
	std::vector<std::string> names;
	ForEachNode(tree.nodes, [&](const Node& n, const Node* p) {
		if (p) {
			names.push_back(n.name);
		}
	});
	CHECK(names == std::vector<std::string>{ "Bread", "Armored plate", "Armor", "Ear cuffs", "Type halberd", "Map", "DLCBook", "$" });
}

TEST_CASE("translations: tab-separated $keys, either line ending, first definition wins")
{
	const auto t = ParseTranslations("$A\tAlpha\r\n$B\tBeta\n$A\tAgain\nnot a key\tx\n$NoTab\n$Tabs\ta\tb\n$Empty\t\n$Last\tz");
	CHECK(t.size() == 5u);
	CHECK(t.at("$A") == "Alpha");
	CHECK(t.at("$B") == "Beta");
	CHECK(t.at("$Tabs") == "a\tb");
	CHECK(t.at("$Empty") == "");
	CHECK(t.at("$Last") == "z");
	CHECK(!t.contains("$NoTab"));
	CHECK(ParseTranslations("").empty());
}

TEST_CASE("utf-16: BOM optional; ASCII, two-, three- and four-byte characters")
{
	CHECK(Utf16LeToUtf8(Utf16(u"$A\tB")) == "$A\tB");
	CHECK(Utf16LeToUtf8(Utf16(u"plain", false)) == "plain");
	CHECK(Utf16LeToUtf8(Utf16(u"é")) == "\xC3\xA9");
	CHECK(Utf16LeToUtf8(Utf16(u"€")) == "\xE2\x82\xAC");
	CHECK(Utf16LeToUtf8(Utf16(u"\U0001F600")) == "\xF0\x9F\x98\x80");
	CHECK(Utf16LeToUtf8("") == "");
	CHECK(Utf16LeToUtf8(std::string("\xFF\xFE", 2)) == "");
}

TEST_CASE("utf-16: a trailing odd byte is dropped and lone surrogates do not swallow the next character")
{
	auto odd = Utf16(u"ab");
	odd.push_back('c');
	CHECK(Utf16LeToUtf8(odd) == "ab");
	const auto lone = Utf16LeToUtf8(Utf16(u"\xD800x"));
	CHECK((lone.size() >= 1 && lone.back() == 'x'));
	const auto end = Utf16LeToUtf8(Utf16(u"x\xD800"));
	CHECK((!end.empty() && end.front() == 'x'));
}

TEST_CASE("utf-16 to translations: a real file shape decodes and parses")
{
	const auto t = ParseTranslations(Utf16LeToUtf8(Utf16(u"$HornsLight\tHorns\r\n$Café\tCafé\r\n")));
	CHECK(t.at("$HornsLight") == "Horns");
	CHECK(t.at("$Caf\xC3\xA9") == "Caf\xC3\xA9");
}
