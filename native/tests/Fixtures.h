// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Rules.h"

#include <catch2/catch_message.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace Fx
{
	using namespace BC::Core;
	using json = nlohmann::json;

	inline std::filesystem::path RepoRoot()
	{
		return BC_REPO_ROOT;
	}

	inline Tree TreeOf(std::string_view a_json)
	{
		return ParseTree(json::parse(a_json));
	}

	inline json ReadJson(const std::filesystem::path& a_path)
	{
		std::ifstream in(a_path);
		if (!in) {
			throw std::runtime_error("cannot read " + a_path.string());
		}
		return json::parse(in);
	}

	inline std::uint32_t SlotMask(std::initializer_list<int> a_slots)
	{
		std::uint32_t m = 0;
		for (const int s : a_slots) {
			m |= 1u << (s - 30);
		}
		return m;
	}

	class FakeGame;

	// Owns what an ItemFacts points into; one per test item
	struct Item
	{
		FakeGame*                  game{ nullptr };
		ItemFacts                  f;
		std::vector<std::uint32_t> kw;
		std::string                name;
		std::string                plugin{ "Skyrim.esm" };

		Item& Kw(std::initializer_list<std::string_view> a_names);
		Item& Form(std::string_view a_plugin, std::uint32_t a_local);
		Item& Slots(std::initializer_list<int> a_slots)
		{
			f.slotMask = SlotMask(a_slots);
			return *this;
		}
		Item& Armor(ArmorKind a_kind)
		{
			f.armorKind = a_kind;
			return *this;
		}
		Item& WeaponType(std::int32_t a_type)
		{
			f.weaponType = a_type;
			return *this;
		}
		Item& Alch(AlchKind a_kind)
		{
			f.alchKind = a_kind;
			return *this;
		}
		Item& Book(BookKind a_kind)
		{
			f.bookKind = a_kind;
			return *this;
		}
		Item& Name(std::string a_name)
		{
			name = std::move(a_name);
			return *this;
		}
		Item& Weight(float a_weight)
		{
			f.weight = a_weight;
			return *this;
		}
		Item& Value(std::int32_t a_value)
		{
			f.value = a_value;
			return *this;
		}
		Item& Enchanted(bool a_on = true)
		{
			f.enchanted = a_on;
			return *this;
		}
		Item& Tempered(bool a_on = true)
		{
			f.tempered = a_on;
			return *this;
		}
		Item& Stolen(bool a_on = true)
		{
			f.stolen = a_on;
			return *this;
		}
		Item& Renamed(std::string a_name)
		{
			name = std::move(a_name);
			f.customName = true;
			return *this;
		}
		Item& Plugin(std::string a_plugin)
		{
			plugin = std::move(a_plugin);
			return *this;
		}

		[[nodiscard]] ItemFacts Facts() const
		{
			auto out = f;
			out.keywords = kw;
			out.name = name;
			out.plugin = plugin;
			return out;
		}
	};

	// A load order with keywords by editor ID, form lists and plugin-relative form IDs
	class FakeGame
	{
	public:
		FakeGame() :
			_loadOrder{ "Skyrim.esm", "Update.esm", "Dawnguard.esm", "HearthFires.esm", "Dragonborn.esm" }
		{}

		FakeGame& Load(std::string a_plugin)
		{
			_loadOrder.push_back(std::move(a_plugin));
			return *this;
		}

		[[nodiscard]] bool Loaded(std::string_view a_plugin) const { return Index(a_plugin).has_value(); }

		// defines the keyword on first use, as KID or a plugin would
		std::uint32_t Keyword(std::string_view a_editorID)
		{
			const auto key = ToLower(a_editorID);
			auto [it, inserted] = _keywords.try_emplace(key, 0);
			if (inserted) {
				it->second = 0x00A00000 + static_cast<std::uint32_t>(_keywords.size());
			}
			return it->second;
		}

		[[nodiscard]] std::uint32_t Form(std::string_view a_plugin, std::uint32_t a_local) const
		{
			const auto i = Index(a_plugin);
			if (!i) {
				throw std::runtime_error("plugin not loaded: " + std::string(a_plugin));
			}
			return (static_cast<std::uint32_t>(*i) << 24) | (a_local & 0xFFFFFF);
		}

		void SetList(std::string_view a_plugin, std::uint32_t a_local, std::vector<std::uint32_t> a_members)
		{
			_lists[{ ToLower(a_plugin), a_local }] = std::move(a_members);
		}

		Item NewItem(ItemKind a_kind)
		{
			Item it;
			it.game = this;
			it.f.kind = a_kind;
			it.f.formID = 0x00800000 + ++_nextItem;
			return it;
		}

		[[nodiscard]] Resolver MakeResolver() const
		{
			Resolver r;
			r.keyword = [this](std::string_view a_id) -> std::optional<std::uint32_t> {
				const auto it = _keywords.find(ToLower(a_id));
				return it == _keywords.end() ? std::nullopt : std::optional<std::uint32_t>(it->second);
			};
			r.form = [this](std::string_view a_plugin, std::uint32_t a_local) -> std::optional<std::uint32_t> {
				return Loaded(a_plugin) ? std::optional<std::uint32_t>(Form(a_plugin, a_local)) : std::nullopt;
			};
			r.pluginLoaded = [this](std::string_view a_plugin) { return Loaded(a_plugin); };
			r.formList = [this](std::string_view a_plugin, std::uint32_t a_local) -> std::optional<std::vector<std::uint32_t>> {
				const auto it = _lists.find({ ToLower(a_plugin), a_local });
				return it == _lists.end() ? std::nullopt : std::optional<std::vector<std::uint32_t>>(it->second);
			};
			return r;
		}

	private:
		[[nodiscard]] std::optional<std::size_t> Index(std::string_view a_plugin) const
		{
			const auto lower = ToLower(a_plugin);
			for (std::size_t i = 0; i < _loadOrder.size(); ++i) {
				if (ToLower(_loadOrder[i]) == lower) {
					return i;
				}
			}
			return std::nullopt;
		}

		std::vector<std::string>                                              _loadOrder;
		std::unordered_map<std::string, std::uint32_t>                        _keywords;
		std::map<std::pair<std::string, std::uint32_t>, std::vector<std::uint32_t>> _lists;
		std::uint32_t                                                         _nextItem{ 0 };
	};

	inline Item& Item::Kw(std::initializer_list<std::string_view> a_names)
	{
		for (const auto n : a_names) {
			kw.push_back(game->Keyword(n));
		}
		return *this;
	}

	inline Item& Item::Form(std::string_view a_plugin, std::uint32_t a_local)
	{
		f.formID = game->Form(a_plugin, a_local);
		plugin = std::string(a_plugin);
		return *this;
	}

	inline std::string RouteId(const CompiledTree& a_tree, const Item& a_item)
	{
		const auto r = a_tree.Route(a_item.Facts());
		return r.storageNode ? r.storageNode->id : std::string{};
	}

	inline void AllStorage(std::vector<Node>& a_nodes)
	{
		for (auto& n : a_nodes) {
			n.storage = true;
			AllStorage(n.children);
		}
	}

	// The deepest node an item reaches, as if every category owned a storage
	inline std::string Classify(const Tree& a_tree, const FakeGame& a_game, const Item& a_item)
	{
		Tree t = a_tree;
		AllStorage(t.nodes);
		const CompiledTree ct(std::move(t), a_game.MakeResolver());
		return RouteId(ct, a_item);
	}

	inline Preset ShippedPreset(std::string_view a_id)
	{
		return ParsePreset(ReadJson(RepoRoot() / "SKSE/Plugins/BottomlessChest/presets" / (std::string(a_id) + ".json")));
	}
}
