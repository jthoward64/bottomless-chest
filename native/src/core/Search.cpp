// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/Search.h"

#include "core/FormRef.h"
#include "core/Rules.h"

#include <algorithm>

namespace BC::Core
{
	namespace
	{
		std::string_view Trim(std::string_view a_text)
		{
			while (!a_text.empty() && (a_text.front() == ' ' || a_text.front() == '\t')) {
				a_text.remove_prefix(1);
			}
			while (!a_text.empty() && (a_text.back() == ' ' || a_text.back() == '\t')) {
				a_text.remove_suffix(1);
			}
			return a_text;
		}

		std::vector<std::string_view> Words(std::string_view a_text)
		{
			std::vector<std::string_view> out;
			std::size_t                   i = 0;
			while (i < a_text.size()) {
				while (i < a_text.size() && a_text[i] == ' ') {
					++i;
				}
				const auto start = i;
				while (i < a_text.size() && a_text[i] != ' ') {
					++i;
				}
				if (i > start) {
					out.push_back(a_text.substr(start, i - start));
				}
			}
			return out;
		}

		// optimal string alignment distance: insertions, deletions, substitutions and adjacent swaps
		std::size_t Distance(std::string_view a, std::string_view b)
		{
			std::vector<std::vector<std::size_t>> d(a.size() + 1, std::vector<std::size_t>(b.size() + 1));
			for (std::size_t i = 0; i <= a.size(); ++i) {
				d[i][0] = i;
			}
			for (std::size_t j = 0; j <= b.size(); ++j) {
				d[0][j] = j;
			}
			for (std::size_t i = 1; i <= a.size(); ++i) {
				for (std::size_t j = 1; j <= b.size(); ++j) {
					const std::size_t cost = a[i - 1] == b[j - 1] ? 0 : 1;
					d[i][j] = std::min({ d[i - 1][j] + 1, d[i][j - 1] + 1, d[i - 1][j - 1] + cost });
					if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) {
						d[i][j] = std::min(d[i][j], d[i - 2][j - 2] + 1);
					}
				}
			}
			return d[a.size()][b.size()];
		}
	}

	bool FuzzyMatch(std::string_view a_text, std::string_view a_query)
	{
		const auto words = Words(a_text);
		const auto query = Words(a_query);
		if (query.empty()) {
			return false;
		}
		return std::ranges::all_of(query, [&](std::string_view q) {
			const std::size_t allowed = q.size() >= 8 ? 2 : q.size() >= 4 ? 1 : 0;
			return std::ranges::any_of(words, [&](std::string_view w) {
				return Distance(q, w) <= allowed || (w.size() > q.size() && Distance(q, w.substr(0, q.size())) <= allowed);
			});
		});
	}

	bool PassesFilters(const SearchHit& a_hit, const SearchOptions& a_options)
	{
		return (!a_options.enchanted || a_hit.enchanted) && (!a_options.stolen || a_hit.stolen);
	}

	SearchOptions::Sort ParseSort(std::string_view a_text)
	{
		return a_text == "value"  ? SearchOptions::Sort::kValue :
		       a_text == "weight" ? SearchOptions::Sort::kWeight :
		       a_text == "mod"    ? SearchOptions::Sort::kMod :
		                            SearchOptions::Sort::kName;
	}

	void SortHits(std::vector<SearchHit>& a_hits, SearchOptions::Sort a_sort)
	{
		std::ranges::stable_sort(a_hits, [&](const SearchHit& a, const SearchHit& b) {
			if (a_sort == SearchOptions::Sort::kValue && a.value != b.value) {
				return a.value > b.value;
			}
			if (a_sort == SearchOptions::Sort::kWeight && a.weight != b.weight) {
				return a.weight > b.weight;
			}
			if (a_sort == SearchOptions::Sort::kMod && a.formID != b.formID) {
				return a.formID < b.formID;
			}
			return ToLower(a.name) < ToLower(b.name);
		});
	}

	Query ParseQuery(std::string_view a_input)
	{
		Query q;
		const auto input = Trim(a_input);
		const auto colon = input.find(':');
		const auto prefix = colon == std::string_view::npos ? std::string{} : ToLower(input.substr(0, colon));
		const auto rest = colon == std::string_view::npos ? input : Trim(input.substr(colon + 1));

		if (prefix == "baseid") {
			q.kind = Query::Kind::kBaseId;
			auto hex = rest;
			if (const auto bar = rest.find('|'); bar != std::string_view::npos) {
				q.text = ToLower(Trim(rest.substr(0, bar)));
				hex = Trim(rest.substr(bar + 1));
			}
			const auto id = ParseHexId(hex);
			q.valid = id.has_value();
			q.id = id.value_or(0);
		} else if (prefix == "editorid") {
			q.kind = Query::Kind::kEditorId;
			q.text = ToLower(rest);
		} else if (prefix == "kwd") {
			q.kind = Query::Kind::kKeyword;
			q.text = ToLower(rest);
		} else if (prefix == "dbg") {
			q.kind = Query::Kind::kDisplay;
			q.text = ToLower(rest);
		} else {
			q.text = ToLower(input);
		}
		if (q.kind != Query::Kind::kDisplay && q.kind != Query::Kind::kBaseId && q.text.empty()) {
			q.valid = false;
		}
		return q;
	}

	bool MatchesBaseId(const Query& a_query, std::uint32_t a_formID, std::uint32_t a_localID, std::string_view a_plugin)
	{
		if (!a_query.text.empty()) {
			return a_localID == a_query.id && ToLower(a_plugin) == a_query.text;
		}
		return a_formID == a_query.id || a_localID == a_query.id;
	}
}
