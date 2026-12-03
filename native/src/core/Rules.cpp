// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/Rules.h"

#include "core/FormRef.h"

#include <algorithm>
#include <numeric>
#include <array>
#include <cctype>
#include <stdexcept>
#include <map>
#include <utility>

namespace BC::Core
{
	using json = nlohmann::json;
	using namespace std::literals;

	namespace
	{
		struct KindName
		{
			std::string_view name;
			ItemKind         kind;
		};

		constexpr std::array kKindNames{
			KindName{ "Weapon", ItemKind::kWeapon },
			KindName{ "Armor", ItemKind::kArmor },
			KindName{ "Ammo", ItemKind::kAmmo },
			KindName{ "Potion", ItemKind::kPotion },
			KindName{ "Ingredient", ItemKind::kIngredient },
			KindName{ "Book", ItemKind::kBook },
			KindName{ "Scroll", ItemKind::kScroll },
			KindName{ "SoulGem", ItemKind::kSoulGem },
			KindName{ "MiscItem", ItemKind::kMisc },
			KindName{ "Misc", ItemKind::kMisc },
			KindName{ "Key", ItemKind::kKey },
			KindName{ "Light", ItemKind::kLight },
		};

		struct WeaponName
		{
			std::string_view name;
			std::int32_t     type;
		};

		// RE::WEAPON_TYPE values; Warhammer shares TwoHandAxe with Battleaxe
		constexpr std::array kWeaponNames{
			WeaponName{ "HandToHand", 0 },
			WeaponName{ "HandToHandMelee", 0 },
			WeaponName{ "Sword", 1 },
			WeaponName{ "OneHandSword", 1 },
			WeaponName{ "Dagger", 2 },
			WeaponName{ "OneHandDagger", 2 },
			WeaponName{ "WarAxe", 3 },
			WeaponName{ "OneHandAxe", 3 },
			WeaponName{ "Mace", 4 },
			WeaponName{ "OneHandMace", 4 },
			WeaponName{ "Greatsword", 5 },
			WeaponName{ "TwoHandSword", 5 },
			WeaponName{ "Battleaxe", 6 },
			WeaponName{ "Warhammer", 6 },
			WeaponName{ "TwoHandAxe", 6 },
			WeaponName{ "Bow", 7 },
			WeaponName{ "Staff", 8 },
			WeaponName{ "Crossbow", 9 },
		};

		void RequireOnly(const json& a_object, std::initializer_list<std::string_view> a_keys, std::string_view a_what)
		{
			for (const auto& [key, v] : a_object.items()) {
				if (std::ranges::find(a_keys, std::string_view(key)) == a_keys.end()) {
					throw std::invalid_argument("unknown field " + key + " in " + std::string(a_what));
				}
			}
		}

		std::vector<std::string> StringList(const json& a_json)
		{
			std::vector<std::string> out;
			if (a_json.is_string()) {
				out.push_back(a_json.get<std::string>());
			} else if (a_json.is_array()) {
				for (const auto& v : a_json) {
					out.push_back(v.get<std::string>());
				}
			} else if (a_json.is_object() && a_json.contains("anyOf")) {
				RequireOnly(a_json, { "anyOf" }, "a list");
				return StringList(a_json.at("anyOf"));
			} else {
				throw std::invalid_argument("expected a string or a list of strings");
			}
			return out;
		}

		template <class T, class F>
		std::vector<T> MapList(const json& a_json, F&& a_fn)
		{
			std::vector<T> out;
			for (const auto& s : StringList(a_json)) {
				out.push_back(a_fn(s));
			}
			return out;
		}

		std::int32_t ParseWeaponType(std::string_view a_text)
		{
			for (const auto& w : kWeaponNames) {
				if (w.name == a_text) {
					return w.type;
				}
			}
			throw std::invalid_argument("unknown weapon type " + std::string(a_text));
		}

		ArmorKind ParseArmorKind(std::string_view a_text)
		{
			if (a_text == "Light") {
				return ArmorKind::kLight;
			}
			if (a_text == "Heavy") {
				return ArmorKind::kHeavy;
			}
			if (a_text == "Clothing" || a_text == "None") {
				return ArmorKind::kClothing;
			}
			throw std::invalid_argument("unknown armor type " + std::string(a_text));
		}

		AlchKind ParseAlchKind(std::string_view a_text)
		{
			if (a_text == "Potion") {
				return AlchKind::kPotion;
			}
			if (a_text == "Poison") {
				return AlchKind::kPoison;
			}
			if (a_text == "Food") {
				return AlchKind::kFood;
			}
			if (a_text == "Drink") {
				return AlchKind::kDrink;
			}
			throw std::invalid_argument("unknown alchemy type " + std::string(a_text));
		}

		BookKind ParseBookKind(std::string_view a_text)
		{
			if (a_text == "Book") {
				return BookKind::kBook;
			}
			if (a_text == "SpellTome") {
				return BookKind::kSpellTome;
			}
			if (a_text == "SkillBook") {
				return BookKind::kSkillBook;
			}
			if (a_text == "Note") {
				return BookKind::kNote;
			}
			throw std::invalid_argument("unknown book type " + std::string(a_text));
		}

		std::string_view ToString(ArmorKind a_kind)
		{
			switch (a_kind) {
			case ArmorKind::kLight:
				return "Light";
			case ArmorKind::kHeavy:
				return "Heavy";
			case ArmorKind::kClothing:
				return "Clothing";
			default:
				return "";
			}
		}

		std::string_view ToString(AlchKind a_kind)
		{
			switch (a_kind) {
			case AlchKind::kPotion:
				return "Potion";
			case AlchKind::kPoison:
				return "Poison";
			case AlchKind::kFood:
				return "Food";
			case AlchKind::kDrink:
				return "Drink";
			default:
				return "";
			}
		}

		std::string_view ToString(BookKind a_kind)
		{
			switch (a_kind) {
			case BookKind::kBook:
				return "Book";
			case BookKind::kSpellTome:
				return "SpellTome";
			case BookKind::kSkillBook:
				return "SkillBook";
			case BookKind::kNote:
				return "Note";
			default:
				return "";
			}
		}

		std::string_view WeaponTypeName(std::int32_t a_type)
		{
			// first alias per type is the canonical name
			for (const auto& w : kWeaponNames) {
				if (w.type == a_type) {
					return w.name;
				}
			}
			return "";
		}

		std::uint32_t ParseSlots(const json& a_json)
		{
			std::uint32_t mask = 0;
			auto          add = [&](std::int64_t a_slot) {
                if (a_slot < 30 || a_slot > 61) {
                    throw std::invalid_argument("biped slots are 30 to 61");
                }
                mask |= 1u << (a_slot - 30);
			};
			auto slot = [](const json& a_value) {
				if (!a_value.is_number_integer()) {
					throw std::invalid_argument("a biped slot is a whole number, not " + a_value.dump());
				}
				return a_value.get<std::int64_t>();
			};
			if (a_json.is_array()) {
				for (const auto& v : a_json) {
					add(slot(v));
				}
			} else {
				add(slot(a_json));
			}
			return mask;
		}

		json SlotsToJson(std::uint32_t a_mask)
		{
			json out = json::array();
			for (int i = 0; i < 32; ++i) {
				if (a_mask & (1u << i)) {
					out.push_back(30 + i);
				}
			}
			return out;
		}

		Range ParseRange(const json& a_json)
		{
			if (!a_json.is_object()) {
				throw std::invalid_argument("a range is an object with min and/or max");
			}
			RequireOnly(a_json, { "min", "max" }, "a range");
			Range r;
			if (a_json.contains("min")) {
				r.min = a_json.at("min").get<double>();
			}
			if (a_json.contains("max")) {
				r.max = a_json.at("max").get<double>();
			}
			return r;
		}

		json RangeToJson(const Range& a_range)
		{
			json out = json::object();
			if (a_range.min) {
				out["min"] = *a_range.min;
			}
			if (a_range.max) {
				out["max"] = *a_range.max;
			}
			return out;
		}

		void ParseKeywords(const json& a_json, Match& a_match)
		{
			if (a_json.is_object()) {
				RequireOnly(a_json, { "allOf", "anyOf", "noneOf" }, "keywords");
				if (a_json.contains("allOf")) {
					a_match.keywordsAll = StringList(a_json.at("allOf"));
				}
				if (a_json.contains("anyOf")) {
					a_match.keywordsAny = StringList(a_json.at("anyOf"));
				}
				if (a_json.contains("noneOf")) {
					a_match.keywordsNone = StringList(a_json.at("noneOf"));
				}
			} else {
				a_match.keywordsAll = StringList(a_json);
			}
		}

		// plugin-qualified only
		std::optional<FormRef> SplitFormRef(std::string_view a_text)
		{
			const auto ref = ParseFormRef(a_text);
			return ref && !ref->plugin.empty() ? ref : std::nullopt;
		}

		std::string Slug(std::string_view a_text)
		{
			std::string out;
			for (const char c : a_text) {
				if (std::isalnum(static_cast<unsigned char>(c))) {
					out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
				} else if (!out.empty() && out.back() != '-') {
					out.push_back('-');
				}
			}
			while (!out.empty() && out.back() == '-') {
				out.pop_back();
			}
			return out.empty() ? "node" : out;
		}
	}

	std::string ToLower(std::string_view a_text)
	{
		std::string out(a_text);
		std::ranges::transform(out, out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return out;
	}

	std::string_view ToString(ItemKind a_kind)
	{
		for (const auto& k : kKindNames) {
			if (k.kind == a_kind) {
				return k.name;
			}
		}
		return "Other";
	}

	std::optional<ItemKind> ParseItemKind(std::string_view a_text)
	{
		for (const auto& k : kKindNames) {
			if (k.name == a_text) {
				return k.kind;
			}
		}
		return std::nullopt;
	}

	bool Match::Empty() const
	{
		return kinds.empty() && keywordsAll.empty() && keywordsAny.empty() && keywordsNone.empty() &&
		       weaponTypes.empty() && armorKinds.empty() && !slotsAll && !slotsAny && !slotsNone &&
		       alchKinds.empty() && bookKinds.empty() && !weight && !value && !valuePerWeight &&
		       !enchanted && !tempered && !stolen && nameContains.empty() && nameRegex.empty() &&
		       plugins.empty() && formIDs.empty() && inLists.empty() && notInLists.empty() && anyOf.empty();
	}

	Match ParseMatch(const json& a_json)
	{
		Match m;
		if (!a_json.is_object()) {
			throw std::invalid_argument("match must be an object");
		}
		for (const auto& [key, v] : a_json.items()) {
			if (key == "formType") {
				m.kinds = MapList<ItemKind>(v, [](const std::string& s) {
					auto k = ParseItemKind(s);
					if (!k) {
						throw std::invalid_argument("unknown formType " + s);
					}
					return *k;
				});
			} else if (key == "keywords") {
				ParseKeywords(v, m);
			} else if (key == "weaponType") {
				m.weaponTypes = MapList<std::int32_t>(v, ParseWeaponType);
			} else if (key == "armorType" || key == "weightClass") {
				m.armorKinds = MapList<ArmorKind>(v, ParseArmorKind);
			} else if (key == "slots") {
				if (v.is_object()) {
					RequireOnly(v, { "allOf", "anyOf", "noneOf" }, "slots");
					if (v.contains("allOf")) {
						m.slotsAll = ParseSlots(v.at("allOf"));
					}
					if (v.contains("anyOf")) {
						m.slotsAny = ParseSlots(v.at("anyOf"));
					}
					if (v.contains("noneOf")) {
						m.slotsNone = ParseSlots(v.at("noneOf"));
					}
				} else {
					m.slotsAny = ParseSlots(v);
				}
			} else if (key == "alchemyType") {
				m.alchKinds = MapList<AlchKind>(v, ParseAlchKind);
			} else if (key == "bookType") {
				m.bookKinds = MapList<BookKind>(v, ParseBookKind);
			} else if (key == "weight") {
				m.weight = ParseRange(v);
			} else if (key == "value") {
				m.value = ParseRange(v);
			} else if (key == "valuePerWeight") {
				m.valuePerWeight = ParseRange(v);
			} else if (key == "enchanted") {
				m.enchanted = v.get<bool>();
			} else if (key == "tempered") {
				m.tempered = v.get<bool>();
			} else if (key == "stolen") {
				m.stolen = v.get<bool>();
			} else if (key == "name") {
				if (v.is_string()) {
					m.nameContains = v.get<std::string>();
				} else {
					if (!v.is_object()) {
						throw std::invalid_argument("name is text, or an object with contains and/or regex");
					}
					RequireOnly(v, { "contains", "regex" }, "name");
					if (v.contains("contains")) {
						m.nameContains = v.at("contains").get<std::string>();
					}
					if (v.contains("regex")) {
						m.nameRegex = v.at("regex").get<std::string>();
						try {
							std::regex check(m.nameRegex, std::regex::ECMAScript | std::regex::icase);
						} catch (const std::regex_error& e) {
							throw std::invalid_argument("name regex " + m.nameRegex + " is invalid: " + e.what());
						}
					}
				}
			} else if (key == "plugin") {
				m.plugins = StringList(v);
			} else if (key == "formId") {
				m.formIDs = StringList(v);
			} else if (key == "inList") {
				m.inLists = StringList(v);
			} else if (key == "notInList") {
				m.notInLists = StringList(v);
			} else if (key == "anyOf") {
				for (const auto& sub : v) {
					m.anyOf.push_back(ParseMatch(sub));
				}
			} else if (key == "$comment") {
			} else {
				throw std::invalid_argument("unknown match field " + key);
			}
		}
		return m;
	}

	json ToJson(const Match& a_match)
	{
		json out = json::object();
		const auto& m = a_match;
		if (!m.kinds.empty()) {
			auto& a = out["formType"] = json::array();
			for (const auto k : m.kinds) {
				a.push_back(ToString(k));
			}
		}
		if (!m.keywordsAll.empty() || !m.keywordsAny.empty() || !m.keywordsNone.empty()) {
			auto& k = out["keywords"] = json::object();
			if (!m.keywordsAll.empty()) {
				k["allOf"] = m.keywordsAll;
			}
			if (!m.keywordsAny.empty()) {
				k["anyOf"] = m.keywordsAny;
			}
			if (!m.keywordsNone.empty()) {
				k["noneOf"] = m.keywordsNone;
			}
		}
		if (!m.weaponTypes.empty()) {
			auto& a = out["weaponType"] = json::array();
			for (const auto t : m.weaponTypes) {
				a.push_back(WeaponTypeName(t));
			}
		}
		if (!m.armorKinds.empty()) {
			auto& a = out["armorType"] = json::array();
			for (const auto k : m.armorKinds) {
				a.push_back(ToString(k));
			}
		}
		if (m.slotsAll || m.slotsAny || m.slotsNone) {
			auto& s = out["slots"] = json::object();
			if (m.slotsAll) {
				s["allOf"] = SlotsToJson(m.slotsAll);
			}
			if (m.slotsAny) {
				s["anyOf"] = SlotsToJson(m.slotsAny);
			}
			if (m.slotsNone) {
				s["noneOf"] = SlotsToJson(m.slotsNone);
			}
		}
		if (!m.alchKinds.empty()) {
			auto& a = out["alchemyType"] = json::array();
			for (const auto k : m.alchKinds) {
				a.push_back(ToString(k));
			}
		}
		if (!m.bookKinds.empty()) {
			auto& a = out["bookType"] = json::array();
			for (const auto k : m.bookKinds) {
				a.push_back(ToString(k));
			}
		}
		if (m.weight) {
			out["weight"] = RangeToJson(*m.weight);
		}
		if (m.value) {
			out["value"] = RangeToJson(*m.value);
		}
		if (m.valuePerWeight) {
			out["valuePerWeight"] = RangeToJson(*m.valuePerWeight);
		}
		if (m.enchanted) {
			out["enchanted"] = *m.enchanted;
		}
		if (m.tempered) {
			out["tempered"] = *m.tempered;
		}
		if (m.stolen) {
			out["stolen"] = *m.stolen;
		}
		if (!m.nameContains.empty() || !m.nameRegex.empty()) {
			auto& n = out["name"] = json::object();
			if (!m.nameContains.empty()) {
				n["contains"] = m.nameContains;
			}
			if (!m.nameRegex.empty()) {
				n["regex"] = m.nameRegex;
			}
		}
		if (!m.plugins.empty()) {
			out["plugin"] = m.plugins;
		}
		if (!m.formIDs.empty()) {
			out["formId"] = m.formIDs;
		}
		if (!m.inLists.empty()) {
			out["inList"] = m.inLists;
		}
		if (!m.notInLists.empty()) {
			out["notInList"] = m.notInLists;
		}
		if (!m.anyOf.empty()) {
			auto& a = out["anyOf"] = json::array();
			for (const auto& sub : m.anyOf) {
				a.push_back(ToJson(sub));
			}
		}
		return out;
	}

	Node ParseNode(const json& a_json, std::string_view a_parentId)
	{
		if (!a_json.is_object()) {
			throw std::invalid_argument("a category must be an object");
		}
		Node n;
		n.name = a_json.at("name").get<std::string>();
		RequireOnly(a_json, { "id", "name", "storage", "quickStore", "crafting", "priority", "requires", "items", "match", "children", "$comment" }, "category " + n.name);
		if (a_json.contains("id")) {
			n.id = a_json.at("id").get<std::string>();
		} else {
			n.id = a_parentId.empty() ? Slug(n.name) : std::string(a_parentId) + "/" + Slug(n.name);
		}
		n.storage = a_json.value("storage", false);
		n.quickStore = a_json.value("quickStore", false);
		n.crafting = a_json.value("crafting", false);
		n.priority = a_json.value("priority", 0);
		if (a_json.contains("requires")) {
			n.requiredPlugins = StringList(a_json.at("requires"));
		}
		if (a_json.contains("items")) {
			n.items = StringList(a_json.at("items"));
		}
		if (a_json.contains("match")) {
			n.match = ParseMatch(a_json.at("match"));
		}
		if (a_json.contains("children")) {
			for (const auto& c : a_json.at("children")) {
				n.children.push_back(ParseNode(c, n.id));
			}
		}
		return n;
	}

	json ToJson(const Node& a_node)
	{
		json out{
			{ "id", a_node.id },
			{ "name", a_node.name },
			{ "storage", a_node.storage },
			{ "quickStore", a_node.quickStore },
			{ "crafting", a_node.crafting },
			{ "priority", a_node.priority },
			{ "match", ToJson(a_node.match) },
		};
		if (!a_node.requiredPlugins.empty()) {
			out["requires"] = a_node.requiredPlugins;
		}
		if (!a_node.items.empty()) {
			out["items"] = a_node.items;
		}
		auto& children = out["children"] = json::array();
		for (const auto& c : a_node.children) {
			children.push_back(ToJson(c));
		}
		return out;
	}

	Tree ParseTree(const json& a_json)
	{
		Tree t;
		t.preset = a_json.value("preset", "");
		for (const auto& n : a_json.at("nodes")) {
			t.nodes.push_back(ParseNode(n, ""));
		}
		std::unordered_set<std::string> seen;
		ForEachNode(t.nodes, [&](const Node& a_node, const Node*) {
			if (!seen.insert(a_node.id).second) {
				throw std::invalid_argument("duplicate node id " + a_node.id);
			}
		});
		return t;
	}

	json ToJson(const Tree& a_tree)
	{
		json out{ { "preset", a_tree.preset }, { "nodes", json::array() } };
		for (const auto& n : a_tree.nodes) {
			out["nodes"].push_back(ToJson(n));
		}
		return out;
	}

	std::string ExportFileStem(std::string_view a_name)
	{
		std::string out;
		for (const char c : a_name) {
			const auto u = static_cast<unsigned char>(c);
			if (std::isalnum(u) || c == '-' || c == '_') {
				out += c;
			} else if (c == ' ' && !out.empty() && out.back() != '-') {
				out += '-';
			}
			if (out.size() == 60) {
				break;
			}
		}
		while (!out.empty() && out.back() == '-') {
			out.pop_back();
		}
		return out;
	}

	json ExportPreset(const Tree& a_tree, std::string_view a_name)
	{
		return { { "id", ExportFileStem(a_name) }, { "name", std::string(a_name) }, { "description", "" }, { "nodes", ToJson(a_tree).at("nodes") } };
	}

	Preset ParsePreset(const json& a_json)
	{
		Preset p;
		p.id = a_json.at("id").get<std::string>();
		p.name = a_json.at("name").get<std::string>();
		p.description = a_json.value("description", "");
		if (a_json.contains("requires")) {
			p.requiredPlugins = StringList(a_json.at("requires"));
		}
		p.tree = ParseTree(a_json);
		p.tree.preset = p.id;
		return p;
	}

	namespace
	{
		// InventoryInjector's view of one match field: one value, or alternatives from {"anyOf": [...]}
		struct I4Values
		{
			std::vector<std::string> values;
			bool                     anyOf{ false };
		};

		void CollectStrings(const json& a_value, std::vector<std::string>& a_out)
		{
			if (a_value.is_string()) {
				a_out.push_back(a_value.get<std::string>());
			} else if (a_value.is_array()) {
				for (const auto& v : a_value) {
					CollectStrings(v, a_out);
				}
			} else {
				throw std::invalid_argument("unsupported value " + a_value.dump());
			}
		}

		// nullopt when the field sets no condition; throws when it sets one this importer cannot check
		std::optional<I4Values> ReadI4Values(const json& a_value)
		{
			// one property per field: each list entry replaces the one before
			const json& v = a_value.is_array() && !a_value.empty() ? a_value.back() : a_value;
			if (v.is_string()) {
				return I4Values{ { v.get<std::string>() }, false };
			}
			if (v.is_array()) {
				return std::nullopt;
			}
			if (v.is_object()) {
				const auto it = v.find("anyOf");
				if (it == v.end() || !it->is_array()) {
					return std::nullopt;
				}
				I4Values out{ {}, true };
				CollectStrings(*it, out.values);
				return out;
			}
			throw std::invalid_argument("unsupported value " + v.dump());
		}

		bool IEquals(std::string_view a, std::string_view b)
		{
			return a.size() == b.size() && ToLower(a) == ToLower(b);
		}

		std::optional<ItemKind> I4FormType(std::string_view a_text)
		{
			for (const auto& k : kKindNames) {
				if (k.name != "Misc" && IEquals(k.name, a_text)) {
					return k.kind;
				}
			}
			return std::nullopt;
		}

		// RE::WEAPON_TYPE names, as InventoryInjector's weaponType takes them
		std::int32_t I4WeaponType(std::string_view a_text)
		{
			static constexpr std::array<std::string_view, 10> kNames{ "HandToHandMelee", "OneHandSword", "OneHandDagger", "OneHandAxe", "OneHandMace",
				"TwoHandSword", "TwoHandAxe", "Bow", "Staff", "Crossbow" };
			for (std::size_t i = 0; i < kNames.size(); ++i) {
				if (IEquals(kNames[i], a_text)) {
					return static_cast<std::int32_t>(i);
				}
			}
			throw std::invalid_argument("unsupported weaponType " + std::string(a_text));
		}

		// SkyUI's weightClass: Light and Heavy by armor type, otherwise Clothing or Jewelry by vendor keyword
		Match I4WeightClass(std::string_view a_text)
		{
			Match m;
			if (IEquals(a_text, "Light")) {
				m.armorKinds = { ArmorKind::kLight };
			} else if (IEquals(a_text, "Heavy")) {
				m.armorKinds = { ArmorKind::kHeavy };
			} else if (IEquals(a_text, "Clothing")) {
				m.armorKinds = { ArmorKind::kClothing };
				m.keywordsAll = { "VendorItemClothing" };
			} else if (IEquals(a_text, "Jewelry")) {
				m.armorKinds = { ArmorKind::kClothing };
				m.keywordsAll = { "VendorItemJewelry" };
				m.keywordsNone = { "VendorItemClothing" };
			} else {
				throw std::invalid_argument("unsupported weightClass " + std::string(a_text));
			}
			return m;
		}

		// SkyUI's subType, for the item types and values that can be checked here
		Match I4SubType(std::optional<ItemKind> a_kind, std::string_view a_text)
		{
			Match m;
			if (a_kind == ItemKind::kPotion) {
				if (IEquals(a_text, "Food")) {
					m.alchKinds = { AlchKind::kFood };
				} else if (IEquals(a_text, "Drink")) {
					m.alchKinds = { AlchKind::kDrink };
				} else if (IEquals(a_text, "Poison")) {
					m.alchKinds = { AlchKind::kPoison };
				} else {
					throw std::invalid_argument("potion subType " + std::string(a_text) + " depends on the potion's effect");
				}
				return m;
			}
			if (a_kind == ItemKind::kWeapon) {
				static constexpr std::array<std::pair<std::string_view, std::int32_t>, 8> kPlain{ { { "Melee", 0 }, { "Sword", 1 }, { "Dagger", 2 },
					{ "Mace", 4 }, { "Greatsword", 5 }, { "Bow", 7 }, { "Staff", 8 }, { "Crossbow", 9 } } };
				for (const auto& [name, type] : kPlain) {
					if (IEquals(name, a_text)) {
						m.weaponTypes = { type };
						return m;
					}
				}
				if (IEquals(a_text, "Battleaxe")) {
					m.weaponTypes = { 6 };
					m.keywordsNone = { "WeapTypeWarhammer" };
				} else if (IEquals(a_text, "Warhammer")) {
					m.weaponTypes = { 6 };
					m.keywordsAll = { "WeapTypeWarhammer" };
				} else if (IEquals(a_text, "Pickaxe")) {
					m.formIDs = { "Skyrim.esm|0x0E3C16", "Skyrim.esm|0x06A707", "Skyrim.esm|0x1019D4" };
				} else if (IEquals(a_text, "WoodAxe")) {
					m.formIDs = { "Skyrim.esm|0x02F2F4", "Skyrim.esm|0x0AE086" };
				} else {
					// WarAxe excludes SkyUI's pickaxes and wood axes, which a match cannot express
					throw std::invalid_argument("unsupported weapon subType " + std::string(a_text));
				}
				return m;
			}
			throw std::invalid_argument("unsupported subType " + std::string(a_text));
		}

		// a_matches gains the condition that one of a_alternatives holds
		void AndAnyOf(std::vector<Match>& a_matches, const std::vector<Match>& a_alternatives)
		{
			for (auto& m : a_matches) {
				if (m.anyOf.empty()) {
					m.anyOf = a_alternatives;
				} else {
					AndAnyOf(m.anyOf, a_alternatives);
				}
			}
		}

		void RequireAnyOf(Match& a_match, std::vector<Match> a_alternatives)
		{
			if (a_match.anyOf.empty()) {
				a_match.anyOf = std::move(a_alternatives);
			} else {
				AndAnyOf(a_match.anyOf, a_alternatives);
			}
		}
	}

	std::vector<ImportedRule> ImportInventoryInjector(const json& a_json)
	{
		std::vector<ImportedRule> out;
		for (const auto& rule : a_json.at("rules")) {
			if (!rule.is_object() || !rule.contains("match") || !rule.contains("assign")) {
				continue;
			}
			const auto& in = rule.at("match");
			const auto& assign = rule.at("assign");
			ImportedRule imported;
			if (assign.is_object() && assign.contains("subTypeDisplay") && assign.at("subTypeDisplay").is_string()) {
				imported.label = assign.at("subTypeDisplay").get<std::string>();
			} else if (assign.is_object() && assign.contains("iconLabel") && assign.at("iconLabel").is_string()) {
				imported.label = assign.at("iconLabel").get<std::string>();
			}
			if (imported.label.empty() || !in.is_object()) {
				continue;
			}

			auto& m = imported.match;
			try {
				if (const auto it = in.find("formType"); it != in.end()) {
					if (const auto values = ReadI4Values(*it)) {
						for (const auto& v : values->values) {
							if (const auto kind = I4FormType(v); kind && std::ranges::find(m.kinds, *kind) == m.kinds.end()) {
								m.kinds.push_back(*kind);
							}
						}
						if (m.kinds.empty()) {
							continue;
						}
						if (m.kinds.size() == 1) {
							imported.kind = m.kinds.front();
						}
					}
				}
				for (const auto& [key, v] : in.items()) {
					if (key.empty() || key.front() == '$' || key == "formType") {
						continue;
					}
					const auto values = ReadI4Values(v);
					if (!values) {
						continue;
					}
					if (key == "keywords") {
						(values->anyOf ? m.keywordsAny : m.keywordsAll) = values->values;
					} else if (key == "formId") {
						m.formIDs = values->values;
					} else if (key == "weaponType") {
						for (const auto& t : values->values) {
							m.weaponTypes.push_back(I4WeaponType(t));
						}
					} else if (key == "weightClass" || key == "subType") {
						std::vector<Match> alternatives;
						for (const auto& t : values->values) {
							alternatives.push_back(key == "subType" ? I4SubType(imported.kind, t) : I4WeightClass(t));
						}
						RequireAnyOf(m, std::move(alternatives));
					} else {
						throw std::invalid_argument("unsupported field " + key);
					}
				}
			} catch (const std::exception&) {
				continue;
			}
			if (!m.Empty()) {
				out.push_back(std::move(imported));
			}
		}
		return out;
	}

	namespace
	{
		std::string Readable(std::string_view a_key, std::optional<ItemKind> a_kind)
		{
			std::string_view key = a_key;
			for (std::string_view prefix : { "$Item"sv, "$"sv }) {
				if (key.starts_with(prefix)) {
					key.remove_prefix(prefix.size());
					break;
				}
			}
			static const std::unordered_map<ItemKind, std::vector<std::string_view>> redundant{
				{ ItemKind::kArmor, { "Armor" } },
				{ ItemKind::kWeapon, { "Weapon", "Weap" } },
				{ ItemKind::kAmmo, { "Ammo" } },
				{ ItemKind::kPotion, { "Potion", "Food" } },
				{ ItemKind::kIngredient, { "Ingredient", "Ingr" } },
				{ ItemKind::kBook, { "Book" } },
				{ ItemKind::kMisc, { "Misc" } },
				{ ItemKind::kSoulGem, { "SoulGem" } },
			};
			if (a_kind) {
				if (const auto it = redundant.find(*a_kind); it != redundant.end()) {
					for (const auto p : it->second) {
						if (key.size() > p.size() && key.starts_with(p) && std::isupper(static_cast<unsigned char>(key[p.size()]))) {
							key.remove_prefix(p.size());
							break;
						}
					}
				}
			}
			std::string out;
			for (std::size_t i = 0; i < key.size(); ++i) {
				const auto c = static_cast<unsigned char>(key[i]);
				const bool boundary = i > 0 && std::isupper(c) && !std::isupper(static_cast<unsigned char>(key[i - 1]));
				if (key[i] == '_') {
					if (!out.empty() && out.back() != ' ') {
						out.push_back(' ');
					}
					continue;
				}
				if (boundary && !out.empty() && out.back() != ' ') {
					out.push_back(' ');
				}
				out.push_back(out.empty() ? static_cast<char>(std::toupper(c)) : boundary ? static_cast<char>(std::tolower(c)) : static_cast<char>(c));
			}
			return out.empty() ? std::string(a_key) : out;
		}
	}

	Tree BuildImportedTree(const std::vector<ImportedRule>& a_rules,
		const std::function<std::string(std::optional<ItemKind>)>&          a_groupName,
		const std::function<std::optional<std::string>(std::string_view)>& a_translate)
	{
		Tree tree;
		tree.preset = "inventory-injector";
		std::vector<std::optional<ItemKind>> order;
		std::map<std::optional<ItemKind>, Node> groups;
		std::unordered_map<std::string, std::size_t> latest;  // child id to the index of its last rule
		for (std::size_t index = 0; index < a_rules.size(); ++index) {
			const auto& rule = a_rules[index];
			auto [git, inserted] = groups.try_emplace(rule.kind);
			auto& group = git->second;
			if (inserted) {
				order.push_back(rule.kind);
				group.name = a_groupName(rule.kind);
				group.id = "i4/" + (rule.kind ? Slug(ToString(*rule.kind)) : std::string("other"));
				group.storage = rule.kind.has_value();
				if (rule.kind) {
					group.match.kinds = { *rule.kind };
				}
			}
			std::string name;
			if (const auto translated = a_translate ? a_translate(rule.label) : std::nullopt; translated && !translated->empty()) {
				name = *translated;
			} else {
				name = Readable(rule.label, rule.kind);
			}
			const auto id = group.id + "/" + Slug(name);
			auto       it = std::ranges::find(group.children, id, &Node::id);
			if (it == group.children.end()) {
				Node n;
				n.name = name;
				n.id = id;
				group.children.push_back(std::move(n));
				it = std::prev(group.children.end());
			}
			it->match.anyOf.push_back(rule.match);
			latest[id] = index;
		}
		// InventoryInjector lets the last matching rule name an item; here the first matching sibling wins
		for (auto& [kind, group] : groups) {
			std::ranges::stable_sort(group.children, std::greater{}, [&](const Node& a_node) { return latest.at(a_node.id); });
		}
		// the catch-all without a type would swallow every other group, so it goes last
		std::ranges::stable_partition(order, [](const std::optional<ItemKind>& k) { return k.has_value(); });
		for (const auto& k : order) {
			tree.nodes.push_back(std::move(groups.at(k)));
		}
		return tree;
	}

	std::string Utf16LeToUtf8(std::string_view a_bytes)
	{
		std::string out;
		std::size_t i = 0;
		if (a_bytes.size() >= 2 && static_cast<unsigned char>(a_bytes[0]) == 0xFF && static_cast<unsigned char>(a_bytes[1]) == 0xFE) {
			i = 2;
		}
		auto unit = [&](std::size_t a_at) {
			return static_cast<std::uint32_t>(static_cast<unsigned char>(a_bytes[a_at])) |
			       (static_cast<std::uint32_t>(static_cast<unsigned char>(a_bytes[a_at + 1])) << 8);
		};
		while (i + 1 < a_bytes.size()) {
			std::uint32_t cp = unit(i);
			i += 2;
			if (cp >= 0xD800 && cp <= 0xDBFF && i + 1 < a_bytes.size()) {
				const auto lo = unit(i);
				if (lo >= 0xDC00 && lo <= 0xDFFF) {
					cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
					i += 2;
				}
			}
			if (cp < 0x80) {
				out.push_back(static_cast<char>(cp));
			} else if (cp < 0x800) {
				out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
				out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
			} else if (cp < 0x10000) {
				out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
				out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
			} else {
				out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
				out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
				out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
			}
		}
		return out;
	}

	std::unordered_map<std::string, std::string> ParseTranslations(std::string_view a_utf8)
	{
		std::unordered_map<std::string, std::string> out;
		std::size_t                                  pos = 0;
		while (pos < a_utf8.size()) {
			auto end = a_utf8.find('\n', pos);
			if (end == std::string_view::npos) {
				end = a_utf8.size();
			}
			auto line = a_utf8.substr(pos, end - pos);
			pos = end + 1;
			if (!line.empty() && line.back() == '\r') {
				line.remove_suffix(1);
			}
			const auto tab = line.find('\t');
			if (tab == std::string_view::npos || !line.starts_with("$")) {
				continue;
			}
			out.emplace(std::string(line.substr(0, tab)), std::string(line.substr(tab + 1)));
		}
		return out;
	}

	void ForEachNode(const std::vector<Node>& a_nodes, const std::function<void(const Node&, const Node*)>& a_fn, const Node* a_parent)
	{
		for (const auto& n : a_nodes) {
			a_fn(n, a_parent);
			ForEachNode(n.children, a_fn, &n);
		}
	}

	const Node* FindNode(const std::vector<Node>& a_nodes, std::string_view a_id)
	{
		for (const auto& n : a_nodes) {
			if (n.id == a_id) {
				return &n;
			}
			if (const auto found = FindNode(n.children, a_id)) {
				return found;
			}
		}
		return nullptr;
	}

	std::vector<std::string> StorageNodeIds(const Tree& a_tree)
	{
		std::vector<std::string> out;
		ForEachNode(a_tree.nodes, [&](const Node& a_node, const Node*) {
			if (a_node.storage) {
				out.push_back(a_node.id);
			}
		});
		return out;
	}

	std::vector<std::string> BranchStorageIds(const Tree& a_tree, std::string_view a_id, const std::vector<std::string>& a_inactive)
	{
		std::vector<std::string> out;
		const auto               root = FindNode(a_tree.nodes, a_id);
		const auto               off = [&](const Node& n) { return std::ranges::find(a_inactive, n.id) != a_inactive.end(); };
		if (!root || off(*root)) {
			return out;
		}
		const std::function<void(const Node&)> walk = [&](const Node& n) {
			if (off(n)) {
				return;
			}
			if (n.storage) {
				out.push_back(n.id);
			}
			for (const auto& c : n.children) {
				walk(c);
			}
		};
		walk(*root);
		return out;
	}

	std::vector<std::size_t> MatchOrder(const std::vector<Node>& a_siblings)
	{
		std::vector<std::size_t> out(a_siblings.size());
		std::iota(out.begin(), out.end(), std::size_t{ 0 });
		std::ranges::stable_sort(out, [&](std::size_t a, std::size_t b) { return a_siblings[a].priority > a_siblings[b].priority; });
		return out;
	}

	std::vector<std::string> CraftingStorageIds(const Tree& a_tree)
	{
		std::vector<std::string>        out;
		std::unordered_set<std::string> flagged;
		ForEachNode(a_tree.nodes, [&](const Node& a_node, const Node* a_parent) {
			if (a_node.crafting || (a_parent && flagged.contains(a_parent->id))) {
				flagged.insert(a_node.id);
				if (a_node.storage) {
					out.push_back(a_node.id);
				}
			}
		});
		return out;
	}

	std::vector<std::string> InactiveNodeIds(const Tree& a_tree, const std::function<bool(std::string_view)>& a_pluginLoaded)
	{
		std::vector<std::string>        out;
		std::unordered_set<std::string> off;
		ForEachNode(a_tree.nodes, [&](const Node& a_node, const Node* a_parent) {
			const bool parentOff = a_parent && off.contains(a_parent->id);
			const bool missing = std::ranges::any_of(a_node.requiredPlugins, [&](const std::string& p) { return !a_pluginLoaded || !a_pluginLoaded(p); });
			if (parentOff || missing) {
				off.insert(a_node.id);
				out.push_back(a_node.id);
			}
		});
		return out;
	}

	CompiledMatch::CompiledMatch(const Match& a_match, const Resolver& a_resolver) :
		_src(&a_match)
	{
		auto resolveAll = [&](const std::vector<std::string>& a_ids, std::vector<std::uint32_t>& a_out, bool& a_unresolved) {
			for (const auto& id : a_ids) {
				if (const auto fid = a_resolver.keyword ? a_resolver.keyword(id) : std::nullopt) {
					a_out.push_back(*fid);
				} else {
					a_unresolved = true;
				}
			}
		};
		bool ignored = false;
		resolveAll(a_match.keywordsAll, _all, _allUnresolved);
		resolveAll(a_match.keywordsAny, _any, ignored);
		resolveAll(a_match.keywordsNone, _none, ignored);

		for (const auto& ref : a_match.formIDs) {
			if (const auto split = SplitFormRef(ref); split && a_resolver.form) {
				if (const auto fid = a_resolver.form(split->plugin, split->id)) {
					_forms.insert(*fid);
				}
			}
		}

		auto snapshot = [&](const std::vector<std::string>& a_refs, std::unordered_set<std::uint32_t>& a_out) {
			for (const auto& ref : a_refs) {
				if (const auto split = SplitFormRef(ref); split && a_resolver.formList) {
					if (const auto members = a_resolver.formList(split->plugin, split->id)) {
						a_out.insert(members->begin(), members->end());
					}
				}
			}
		};
		snapshot(a_match.inLists, _inLists);
		snapshot(a_match.notInLists, _notInLists);
		_usesLists = !a_match.inLists.empty() || !a_match.notInLists.empty();

		_containsLower = ToLower(a_match.nameContains);
		if (!a_match.nameRegex.empty()) {
			try {
				_regex.emplace(a_match.nameRegex, std::regex::ECMAScript | std::regex::icase | std::regex::optimize);
			} catch (const std::regex_error&) {
				_regexInvalid = true;
			}
		}

		_nameDependent = !a_match.nameContains.empty() || !a_match.nameRegex.empty();
		_instanceDependent = _nameDependent || a_match.enchanted || a_match.tempered || a_match.stolen;
		for (const auto& sub : a_match.anyOf) {
			auto& c = _anyOf.emplace_back(sub, a_resolver);
			_instanceDependent = _instanceDependent || c.InstanceDependent();
			_nameDependent = _nameDependent || c.NameDependent();
			_usesLists = _usesLists || c.UsesLists();
		}
	}

	bool CompiledMatch::Test(const ItemFacts& a_facts) const
	{
		const auto& m = *_src;
		auto        has = [&](std::uint32_t a_kwd) { return std::ranges::find(a_facts.keywords, a_kwd) != a_facts.keywords.end(); };

		if (!m.kinds.empty() && std::ranges::find(m.kinds, a_facts.kind) == m.kinds.end()) {
			return false;
		}
		if (_allUnresolved || !std::ranges::all_of(_all, has)) {
			return false;
		}
		if (!m.keywordsAny.empty() && !std::ranges::any_of(_any, has)) {
			return false;
		}
		if (std::ranges::any_of(_none, has)) {
			return false;
		}
		if (!m.weaponTypes.empty() && std::ranges::find(m.weaponTypes, a_facts.weaponType) == m.weaponTypes.end()) {
			return false;
		}
		if (!m.armorKinds.empty() && std::ranges::find(m.armorKinds, a_facts.armorKind) == m.armorKinds.end()) {
			return false;
		}
		if ((a_facts.slotMask & m.slotsAll) != m.slotsAll) {
			return false;
		}
		if (m.slotsAny && !(a_facts.slotMask & m.slotsAny)) {
			return false;
		}
		if (a_facts.slotMask & m.slotsNone) {
			return false;
		}
		if (!m.alchKinds.empty() && std::ranges::find(m.alchKinds, a_facts.alchKind) == m.alchKinds.end()) {
			return false;
		}
		if (!m.bookKinds.empty() && std::ranges::find(m.bookKinds, a_facts.bookKind) == m.bookKinds.end()) {
			return false;
		}
		if (m.weight && !m.weight->Contains(a_facts.weight)) {
			return false;
		}
		if (m.value && !m.value->Contains(a_facts.value)) {
			return false;
		}
		if (m.valuePerWeight) {
			const double ratio = a_facts.weight > 0.0f ? a_facts.value / static_cast<double>(a_facts.weight) : 1e12;
			if (!m.valuePerWeight->Contains(ratio)) {
				return false;
			}
		}
		if (m.enchanted && *m.enchanted != a_facts.enchanted) {
			return false;
		}
		if (m.tempered && *m.tempered != a_facts.tempered) {
			return false;
		}
		if (m.stolen && *m.stolen != a_facts.stolen) {
			return false;
		}
		if (!_containsLower.empty() && ToLower(a_facts.name).find(_containsLower) == std::string::npos) {
			return false;
		}
		if (_regexInvalid) {
			return false;
		}
		if (_regex && !std::regex_search(a_facts.name.begin(), a_facts.name.end(), *_regex)) {
			return false;
		}
		if (!m.plugins.empty()) {
			const auto plugin = ToLower(a_facts.plugin);
			if (std::ranges::none_of(m.plugins, [&](const std::string& p) { return ToLower(p) == plugin; })) {
				return false;
			}
		}
		if (!m.formIDs.empty() && !_forms.contains(a_facts.formID)) {
			return false;
		}
		if (!m.inLists.empty() && !_inLists.contains(a_facts.formID)) {
			return false;
		}
		if (_notInLists.contains(a_facts.formID)) {
			return false;
		}
		if (!_anyOf.empty() && std::ranges::none_of(_anyOf, [&](const CompiledMatch& c) { return c.Test(a_facts); })) {
			return false;
		}
		return true;
	}

	NodeTest::NodeTest(const Node& a_node, const Resolver& a_resolver) :
		_match(a_node.match, a_resolver),
		_listOnly(!a_node.items.empty() && a_node.match.Empty())
	{
		for (const auto& ref : a_node.items) {
			if (const auto split = SplitFormRef(ref); split && a_resolver.form) {
				if (const auto fid = a_resolver.form(split->plugin, split->id)) {
					_items.insert(*fid);
				}
			}
		}
	}

	bool NodeTest::Test(const ItemFacts& a_facts) const
	{
		if (_items.contains(a_facts.formID)) {
			return true;
		}
		return !_listOnly && _match.Test(a_facts);
	}

	CompiledTree::CompiledTree(Tree a_tree, const Resolver& a_resolver) :
		_tree(std::move(a_tree))
	{
		Compile(_tree.nodes, _roots, a_resolver);
	}

	void CompiledTree::Compile(const std::vector<Node>& a_nodes, std::vector<CNode>& a_out, const Resolver& a_resolver)
	{
		a_out.reserve(a_nodes.size());
		for (const auto i : MatchOrder(a_nodes)) {
			const auto& n = a_nodes[i];
			bool present = true;
			for (const auto& p : n.requiredPlugins) {
				if (!a_resolver.pluginLoaded || !a_resolver.pluginLoaded(p)) {
					present = false;
				}
			}
			auto& c = a_out.emplace_back(CNode{ &n, present, NodeTest(n, a_resolver), {} });
			_nameDependent = _nameDependent || c.test.Match().NameDependent();
			_usesLists = _usesLists || c.test.Match().UsesLists();
			Compile(n.children, c.children, a_resolver);
		}
	}

	RouteResult CompiledTree::Route(const ItemFacts& a_facts) const
	{
		RouteResult              result;
		const std::vector<CNode>* level = &_roots;
		while (level) {
			const std::vector<CNode>* next = nullptr;
			for (const auto& c : *level) {
				if (!c.present || !c.test.Test(a_facts)) {
					continue;
				}
				if (c.src->storage) {
					result.storageNode = c.src;
				}
				result.quickStore = result.quickStore || c.src->quickStore;
				next = &c.children;
				break;
			}
			level = next;
		}
		return result;
	}

	std::uint64_t CompiledTree::CacheKey(const ItemFacts& a_facts)
	{
		const std::uint64_t bits = (a_facts.enchanted ? 1u : 0u) | (a_facts.tempered ? 2u : 0u) | (a_facts.stolen ? 4u : 0u);
		return (static_cast<std::uint64_t>(a_facts.formID) << 3) | bits;
	}

	RouteResult CompiledTree::RouteCached(const ItemFacts& a_facts) const
	{
		if (_nameDependent && a_facts.customName) {
			return Route(a_facts);
		}
		const auto key = CacheKey(a_facts);
		if (const auto it = _cache.find(key); it != _cache.end()) {
			return it->second;
		}
		const auto result = Route(a_facts);
		_cache.emplace(key, result);
		return result;
	}
}
