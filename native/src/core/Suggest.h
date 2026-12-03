// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Rules.h"

#include <cstdint>
#include <deque>
#include <functional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace BC::Core
{
	// Base items with the facts rules read; owns what each ItemFacts points into
	class ItemIndex
	{
	public:
		void Add(const ItemFacts& a_facts, std::span<const std::uint32_t> a_keywords, std::string a_name, std::string a_plugin);

		[[nodiscard]] std::size_t      Size() const noexcept { return _items.size(); }
		[[nodiscard]] const ItemFacts& operator[](std::size_t a_index) const { return _items[a_index].facts; }

	private:
		struct Entry
		{
			ItemFacts                  facts;
			std::vector<std::uint32_t> keywords;
			std::string                name;
			std::string                plugin;
		};

		std::deque<Entry> _items;  // a deque, so growing never moves what facts point into
	};

	struct Suggestion
	{
		std::string name;
		std::string context;  // the category it sits under in its source, empty at the top
		std::string source;
		Match       match;  // complete on its own: the category's conditions and all its ancestors'
	};

	// a_match must also satisfy a_also
	void Conjoin(Match& a_match, Match a_also);

	// Every category of a_tree whose required plugins are loaded, in tree order
	[[nodiscard]] std::vector<Suggestion> SuggestionsFromTree(const Tree& a_tree, std::string_view a_source, const std::function<bool(std::string_view)>& a_pluginLoaded);

	class SuggestionIndex
	{
	public:
		struct Ranked
		{
			std::size_t suggestion;
			std::size_t count;  // items it would take at that spot
			std::size_t owned;  // of those, how many are in a_owned
		};

		// compiles every suggestion; earlier suggestions win when two take the same items
		SuggestionIndex(std::vector<Suggestion> a_suggestions, const Resolver& a_resolver);
		SuggestionIndex(const SuggestionIndex&) = delete;
		SuggestionIndex& operator=(const SuggestionIndex&) = delete;

		// tests every suggestion against the items it could match; touches only a_items, so it may run on any thread
		void Build(const ItemIndex& a_items);

		// Suggestions for a new category under a_parentId (empty: the top level) of a_tree: those taking some but
		// not all of the items that reach there and not the same items as a category already there; those taking
		// the most of a_owned (form IDs the player has) first, then the most items
		[[nodiscard]] std::vector<Ranked> Rank(const ItemIndex& a_items, const Tree& a_tree, std::string_view a_parentId, const Resolver& a_resolver, std::size_t a_limit,
			const std::unordered_set<std::uint32_t>& a_owned = {}) const;

		[[nodiscard]] const Suggestion& At(std::size_t a_index) const { return _suggestions[a_index]; }
		[[nodiscard]] std::size_t       Size() const noexcept { return _suggestions.size(); }

	private:
		std::vector<Suggestion>                 _suggestions;  // never resized after construction: _compiled points into it
		std::vector<CompiledMatch>              _compiled;
		std::vector<std::vector<ItemKind>>      _kinds;    // item kinds each could match; empty for any
		std::vector<std::vector<std::uint32_t>> _matches;  // item indices each matches, ascending
	};
}
