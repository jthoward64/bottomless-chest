// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <charconv>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace BC::Core
{
	struct Query
	{
		enum class Kind
		{
			kName,
			kBaseId,
			kEditorId,
			kKeyword,
			kDisplay,  // dbg:, relics not yet in the Dragonborn Gallery
		};

		Kind          kind{ Kind::kName };
		std::string   text;    // lowercased search text, or the plugin name for a plugin-qualified base ID
		std::uint32_t id{ 0 };  // kBaseId only
		bool          valid{ true };
	};

	[[nodiscard]] Query ParseQuery(std::string_view a_input);

	// a_formID is the runtime ID; a_localID and a_plugin locate it within its file
	[[nodiscard]] bool MatchesBaseId(const Query& a_query, std::uint32_t a_formID, std::uint32_t a_localID, std::string_view a_plugin);

	// Every word of a_query is within a typo or two of a word of a_text, or of its start: one for words of
	// 4 to 7 letters, two from 8; shorter words must match exactly. Both are lowercase.
	[[nodiscard]] bool FuzzyMatch(std::string_view a_text, std::string_view a_query);

	// Stacks of one item with the same name and flags in one storage
	struct SearchHit
	{
		std::string   storage{};
		std::string   storageName{};
		std::string   form{};
		std::uint32_t formID{ 0 };  // at runtime, so the load order comes first
		std::string   name{};
		std::int32_t  count{ 0 };
		std::int32_t  value{ 0 };     // each
		float         weight{ 0.0f };  // each
		bool          enchanted{ false };
		bool          tempered{ false };
		bool          stolen{ false };
	};

	struct SearchOptions
	{
		enum class Sort
		{
			kName,
			kValue,
			kWeight,
			kMod,  // by form id
		};

		// set flags keep only hits that have them
		bool enchanted{ false };
		bool stolen{ false };
		Sort sort{ Sort::kName };
	};

	[[nodiscard]] bool               PassesFilters(const SearchHit& a_hit, const SearchOptions& a_options);
	[[nodiscard]] SearchOptions::Sort ParseSort(std::string_view a_text);
	// by name, or by value or weight highest first with name breaking ties
	void SortHits(std::vector<SearchHit>& a_hits, SearchOptions::Sort a_sort);
}
