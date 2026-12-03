// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <nlohmann/json.hpp>

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <regex>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace BC::Core
{
	enum class ItemKind : std::uint8_t
	{
		kOther,
		kWeapon,
		kArmor,
		kAmmo,
		kPotion,
		kIngredient,
		kBook,
		kScroll,
		kSoulGem,
		kMisc,
		kKey,
		kLight,
	};

	// as SkyUI types them: a drink is food whose consume sound is ITMPotionUse
	enum class AlchKind : std::uint8_t
	{
		kNone,
		kPotion,
		kPoison,
		kFood,
		kDrink,
	};

	enum class BookKind : std::uint8_t
	{
		kNone,
		kBook,
		kSpellTome,
		kSkillBook,
		kNote,
	};

	enum class ArmorKind : std::uint8_t
	{
		kNone,
		kLight,
		kHeavy,
		kClothing,
	};

	// Everything a rule can look at, filled from the game for one inventory instance
	struct ItemFacts
	{
		std::uint32_t                  formID{ 0 };
		ItemKind                       kind{ ItemKind::kOther };
		std::span<const std::uint32_t> keywords;  // keyword form IDs
		std::int32_t                   weaponType{ -1 };
		ArmorKind                      armorKind{ ArmorKind::kNone };
		std::uint32_t                  slotMask{ 0 };  // bit n is biped slot 30 + n
		AlchKind                       alchKind{ AlchKind::kNone };
		BookKind                       bookKind{ BookKind::kNone };
		float                          weight{ 0.0f };
		std::int32_t                   value{ 0 };
		bool                           enchanted{ false };
		bool                           tempered{ false };
		bool                           stolen{ false };
		bool                           customName{ false };
		std::string_view               name;
		std::string_view               plugin;
	};

	// Resolves editor IDs and plugin-qualified form IDs while compiling; unresolved yields nullopt
	struct Resolver
	{
		std::function<std::optional<std::uint32_t>(std::string_view)>                   keyword;
		std::function<std::optional<std::uint32_t>(std::string_view, std::uint32_t)> form;
		std::function<bool(std::string_view)>                                           pluginLoaded;
		// current members of a form list, snapshotted at compile time
		std::function<std::optional<std::vector<std::uint32_t>>(std::string_view, std::uint32_t)> formList;
	};

	struct Range
	{
		std::optional<double> min;
		std::optional<double> max;

		[[nodiscard]] bool Contains(double a_value) const
		{
			return (!min || a_value >= *min) && (!max || a_value <= *max);
		}
	};

	// One `match` block; every present criterion must hold
	struct Match
	{
		std::vector<ItemKind>     kinds;
		std::vector<std::string>  keywordsAll;
		std::vector<std::string>  keywordsAny;
		std::vector<std::string>  keywordsNone;
		std::vector<std::int32_t> weaponTypes;
		std::vector<ArmorKind>    armorKinds;
		std::uint32_t             slotsAll{ 0 };
		std::uint32_t             slotsAny{ 0 };
		std::uint32_t             slotsNone{ 0 };
		std::vector<AlchKind>     alchKinds;
		std::vector<BookKind>     bookKinds;
		std::optional<Range>      weight;
		std::optional<Range>      value;
		std::optional<Range>      valuePerWeight;
		std::optional<bool>       enchanted;
		std::optional<bool>       tempered;
		std::optional<bool>       stolen;
		std::string               nameContains;
		std::string               nameRegex;
		std::vector<std::string>  plugins;
		std::vector<std::string>  formIDs;     // "Plugin.esp|0x123"
		std::vector<std::string>  inLists;     // member of any of these form lists
		std::vector<std::string>  notInLists;  // member of none of these form lists
		std::vector<Match>        anyOf;

		[[nodiscard]] bool Empty() const;
	};

	struct Node
	{
		std::string       id;
		std::string       name;
		bool              storage{ false };     // owns a storage
		bool              quickStore{ false };  // in scope for Quick Store
		bool              crafting{ false };    // its storages, and those below it, supply crafting stations
		std::int32_t      priority{ 0 };        // siblings with a higher one are tried first; ties keep list order
		std::vector<std::string> requiredPlugins;  // all must be loaded for the node to exist
		std::vector<std::string> items;            // "Plugin|0xID" refs it takes whatever its match says
		Match             match;
		std::vector<Node> children;
	};

	struct Tree
	{
		std::string       preset;
		std::vector<Node> nodes;
	};

	struct Preset
	{
		std::string id;
		std::string name;
		std::string description;
		std::vector<std::string> requiredPlugins;
		Tree        tree;
	};

	[[nodiscard]] std::string_view ToString(ItemKind a_kind);
	[[nodiscard]] std::optional<ItemKind> ParseItemKind(std::string_view a_text);

	// JSON; throws nlohmann::json::exception or std::invalid_argument on malformed input
	[[nodiscard]] Match          ParseMatch(const nlohmann::json& a_json);
	[[nodiscard]] nlohmann::json ToJson(const Match& a_match);
	[[nodiscard]] Node           ParseNode(const nlohmann::json& a_json, std::string_view a_parentId);
	[[nodiscard]] nlohmann::json ToJson(const Node& a_node);
	[[nodiscard]] Tree           ParseTree(const nlohmann::json& a_json);
	[[nodiscard]] nlohmann::json ToJson(const Tree& a_tree);
	[[nodiscard]] Preset         ParsePreset(const nlohmann::json& a_json);
	// A file name for an export called a_name: letters, digits, '-' and '_', spaces as '-', at most 60; empty if none are left
	[[nodiscard]] std::string    ExportFileStem(std::string_view a_name);
	// a_tree as a preset called a_name, so an export can also be used as a preset
	[[nodiscard]] nlohmann::json ExportPreset(const Tree& a_tree, std::string_view a_name);

	// One usable rule from an InventoryInjector file; label is the raw display key, e.g. "$ItemFoodBread"
	struct ImportedRule
	{
		std::optional<ItemKind> kind;
		std::string             label;
		Match                   match;
	};

	// Rules whose conditions cannot all be evaluated here are dropped
	[[nodiscard]] std::vector<ImportedRule> ImportInventoryInjector(const nlohmann::json& a_json);

	// One storage-owning category per item type, each label a child with its storage off;
	// a_translate resolves "$Key" display keys, falling back to a readable form of the key
	[[nodiscard]] Tree BuildImportedTree(const std::vector<ImportedRule>& a_rules,
		const std::function<std::string(std::optional<ItemKind>)>&           a_groupName,
		const std::function<std::optional<std::string>(std::string_view)>&  a_translate);

	// Lines of "$Key<TAB>Value" from an Interface/Translations file, already decoded from UTF-16
	[[nodiscard]] std::unordered_map<std::string, std::string> ParseTranslations(std::string_view a_utf8);
	[[nodiscard]] std::string Utf16LeToUtf8(std::string_view a_bytes);

	void ForEachNode(const std::vector<Node>& a_nodes, const std::function<void(const Node&, const Node*)>& a_fn, const Node* a_parent = nullptr);
	[[nodiscard]] const Node* FindNode(const std::vector<Node>& a_nodes, std::string_view a_id);
	[[nodiscard]] std::vector<std::string> StorageNodeIds(const Tree& a_tree);
	// a_id and every node below it that owns a storage, skipping a_inactive ones and all below them, in tree order
	[[nodiscard]] std::vector<std::string> BranchStorageIds(const Tree& a_tree, std::string_view a_id, const std::vector<std::string>& a_inactive);
	// Indices of a_siblings in the order items are tested against them
	[[nodiscard]] std::vector<std::size_t> MatchOrder(const std::vector<Node>& a_siblings);
	// Storage nodes that are flagged for crafting or sit under a node that is, in tree order
	[[nodiscard]] std::vector<std::string> CraftingStorageIds(const Tree& a_tree);
	// Nodes switched off by a missing required plugin, with all their descendants, in tree order
	[[nodiscard]] std::vector<std::string> InactiveNodeIds(const Tree& a_tree, const std::function<bool(std::string_view)>& a_pluginLoaded);

	class CompiledMatch
	{
	public:
		CompiledMatch(const Match& a_match, const Resolver& a_resolver);

		[[nodiscard]] bool Test(const ItemFacts& a_facts) const;
		[[nodiscard]] bool InstanceDependent() const noexcept { return _instanceDependent; }
		[[nodiscard]] bool NameDependent() const noexcept { return _nameDependent; }
		[[nodiscard]] bool UsesLists() const noexcept { return _usesLists; }

	private:
		const Match*                       _src;
		std::vector<std::uint32_t>         _all;
		std::vector<std::uint32_t>         _any;
		std::vector<std::uint32_t>         _none;
		bool                               _allUnresolved{ false };
		std::unordered_set<std::uint32_t>  _forms;
		std::unordered_set<std::uint32_t>  _inLists;
		std::unordered_set<std::uint32_t>  _notInLists;
		bool                               _usesLists{ false };
		std::string                        _containsLower;
		std::optional<std::regex>          _regex;
		bool                               _regexInvalid{ false };
		std::vector<CompiledMatch>         _anyOf;
		bool                               _instanceDependent{ false };
		bool                               _nameDependent{ false };
	};

	// Whether an item belongs to a node: one of its listed items, or its match; listed items with an otherwise
	// empty match mean only those items
	class NodeTest
	{
	public:
		NodeTest(const Node& a_node, const Resolver& a_resolver);

		[[nodiscard]] bool                 Test(const ItemFacts& a_facts) const;
		[[nodiscard]] const CompiledMatch& Match() const noexcept { return _match; }

	private:
		CompiledMatch                     _match;
		std::unordered_set<std::uint32_t> _items;
		bool                              _listOnly{ false };
	};

	struct RouteResult
	{
		const Node* storageNode{ nullptr };  // deepest matched node that owns a storage
		bool        quickStore{ false };     // some node on the matched path is flagged
	};

	// A tree with its rules resolved against the loaded game data
	class CompiledTree
	{
	public:
		CompiledTree(Tree a_tree, const Resolver& a_resolver);
		CompiledTree(const CompiledTree&) = delete;
		CompiledTree& operator=(const CompiledTree&) = delete;

		[[nodiscard]] const Tree& GetTree() const noexcept { return _tree; }

		[[nodiscard]] RouteResult Route(const ItemFacts& a_facts) const;
		[[nodiscard]] RouteResult RouteCached(const ItemFacts& a_facts) const;
		// list contents change at runtime, so such a tree needs recompiling before each use
		[[nodiscard]] bool UsesLists() const noexcept { return _usesLists; }

	private:
		struct CNode
		{
			const Node*        src;
			bool               present;
			NodeTest           test;
			std::vector<CNode> children;
		};

		void Compile(const std::vector<Node>& a_nodes, std::vector<CNode>& a_out, const Resolver& a_resolver);
		[[nodiscard]] static std::uint64_t CacheKey(const ItemFacts& a_facts);

		Tree                                                 _tree;
		std::vector<CNode>                                   _roots;
		bool                                                 _nameDependent{ false };
		bool                                                 _usesLists{ false };
		mutable std::unordered_map<std::uint64_t, RouteResult> _cache;
	};

	[[nodiscard]] std::string ToLower(std::string_view a_text);
}
