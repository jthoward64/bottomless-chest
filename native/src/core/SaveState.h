// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Rules.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace BC::Core
{
	enum class SortPrompt
	{
		kAsk,
		kAlways,
		kNever,
	};

	[[nodiscard]] std::string_view ToString(SortPrompt a_prompt);
	// anything unrecognised reads as kAsk
	[[nodiscard]] SortPrompt ParseSortPrompt(std::string_view a_text);

	// A button on one input device, as the game numbers them (INPUT_DEVICE, and the key scan code or button mask)
	struct Hotkey
	{
		std::uint32_t device{ 0 };
		std::uint32_t id{ 0 };

		friend bool operator==(const Hotkey&, const Hotkey&) = default;
	};

	inline constexpr std::string_view kHotkeyActions[]{ "quickStore", "storeAll", "open" };

	// What storing from someone leaves with them; items are form refs
	struct ItemRules
	{
		std::vector<std::string>            neverStore;
		std::map<std::string, std::int32_t> keep;  // how many to leave

		friend bool operator==(const ItemRules&, const ItemRules&) = default;
	};

	// a_shared and a_own together: never-store lists combined, the higher keep count of the two
	[[nodiscard]] ItemRules MergeRules(const ItemRules& a_shared, const ItemRules* a_own);

	// Per-save state, kept in the SKSE co-save; refs are runtime form IDs
	struct SaveState
	{
		Tree                                           tree;
		std::unordered_map<std::string, std::uint32_t> storages;  // node id to storage ref
		std::uint32_t                                  sortingChest{ 0 };
		std::uint32_t                                  depositBox{ 0 };
		std::uint32_t                                  viewBox{ 0 };  // holds a category's whole branch while it is open
		std::vector<std::uint32_t>                     placedChests;  // oldest first
		std::map<std::string, std::int32_t>            keep;  // form ref to the count kept on the player
		SortPrompt                                     sortPrompt{ SortPrompt::kAsk };
		std::vector<std::string>                       allowCells;
		std::vector<std::string>                       allowLocations;
		bool                                           editorOpen{ false };  // the category editor flyout
		std::vector<std::string>                       collapsed;  // node ids of Storages tab rows folded shut
		std::string                                    chestModel;  // an id from Chest::Models(); empty for the first
		bool                                           chestsTurned{ false };  // placed chests are turned half round for a reversed model
		bool                                           confirmStore{ true };  // show what storing would move, and ask, first
		std::vector<std::string>                       neverStore{ "Skyrim.esm|0xF", "Skyrim.esm|0xA" };  // septims, lockpicks
		std::map<std::string, Hotkey>                  hotkeys;  // by action, one of kHotkeyActions; unbound ones are absent
		ItemRules                                      followers;    // for every follower
		std::map<std::string, ItemRules>               followerOwn;  // added for one follower, by their reference
	};

	[[nodiscard]] nlohmann::json ToJson(const SaveState& a_state);
	// Reads what it can: a field, or one entry of a map or list, that does not parse is left at its
	// default and described in the result; a_state is reset first
	[[nodiscard]] std::vector<std::string> FromJson(const nlohmann::json& a_json, SaveState& a_state);

	// Maps every saved ref through a_resolve (0 when it no longer exists); 0xFF runtime refs are kept as they are
	void RemapRefs(SaveState& a_state, const std::function<std::uint32_t(std::uint32_t)>& a_resolve);
}
