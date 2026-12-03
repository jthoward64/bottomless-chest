// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/Suggest.h"

#include <algorithm>
#include <unordered_map>

namespace BC::Core
{
	namespace
	{
		constexpr std::size_t kKindCount = static_cast<std::size_t>(ItemKind::kLight) + 1;

		std::vector<ItemKind> KindsOf(const Match& a_match)
		{
			if (!a_match.kinds.empty()) {
				return a_match.kinds;
			}
			std::vector<ItemKind> out;
			for (const auto& alt : a_match.anyOf) {
				const auto kinds = KindsOf(alt);
				if (kinds.empty()) {
					return {};
				}
				for (const auto k : kinds) {
					if (std::ranges::find(out, k) == out.end()) {
						out.push_back(k);
					}
				}
			}
			return out;
		}

		bool Present(const Node& a_node, const Resolver& a_resolver)
		{
			return std::ranges::all_of(a_node.requiredPlugins, [&](const std::string& p) { return a_resolver.pluginLoaded && a_resolver.pluginLoaded(p); });
		}

		using Path = std::vector<std::pair<const std::vector<Node>*, std::size_t>>;

		bool FindPath(const std::vector<Node>& a_nodes, std::string_view a_id, Path& a_path)
		{
			for (std::size_t i = 0; i < a_nodes.size(); ++i) {
				a_path.emplace_back(&a_nodes, i);
				if (a_nodes[i].id == a_id || FindPath(a_nodes[i].children, a_id, a_path)) {
					return true;
				}
				a_path.pop_back();
			}
			return false;
		}

		std::uint64_t Hash(const std::vector<std::uint32_t>& a_items)
		{
			std::uint64_t h = 1469598103934665603ull;
			for (const auto i : a_items) {
				h = (h ^ i) * 1099511628211ull;
			}
			return h ^ a_items.size();
		}

		// remembers item sets; Insert is false for one already seen
		class SetRegistry
		{
		public:
			bool Insert(std::vector<std::uint32_t> a_items)
			{
				auto& bucket = _sets[Hash(a_items)];
				if (std::ranges::find(bucket, a_items) != bucket.end()) {
					return false;
				}
				bucket.push_back(std::move(a_items));
				return true;
			}

		private:
			std::unordered_map<std::uint64_t, std::vector<std::vector<std::uint32_t>>> _sets;
		};
	}

	void ItemIndex::Add(const ItemFacts& a_facts, std::span<const std::uint32_t> a_keywords, std::string a_name, std::string a_plugin)
	{
		auto& e = _items.emplace_back(Entry{ a_facts, { a_keywords.begin(), a_keywords.end() }, std::move(a_name), std::move(a_plugin) });
		e.facts.keywords = e.keywords;
		e.facts.name = e.name;
		e.facts.plugin = e.plugin;
	}

	void Conjoin(Match& a_match, Match a_also)
	{
		if (a_match.anyOf.empty()) {
			a_match.anyOf.push_back(std::move(a_also));
			return;
		}
		for (auto& alt : a_match.anyOf) {
			Conjoin(alt, a_also);
		}
	}

	std::vector<Suggestion> SuggestionsFromTree(const Tree& a_tree, std::string_view a_source, const std::function<bool(std::string_view)>& a_pluginLoaded)
	{
		std::vector<Suggestion> out;
		const std::function<void(const std::vector<Node>&, const Node*, const Match*)> walk = [&](const std::vector<Node>& a_nodes, const Node* a_parent, const Match* a_context) {
			for (const auto& n : a_nodes) {
				if (!std::ranges::all_of(n.requiredPlugins, [&](const std::string& p) { return a_pluginLoaded && a_pluginLoaded(p); })) {
					continue;
				}
				Match whole = n.match;
				if (a_context) {
					Conjoin(whole, *a_context);
				}
				out.push_back({ n.name, a_parent ? a_parent->name : std::string{}, std::string(a_source), whole });
				walk(n.children, &n, &whole);
			}
		};
		walk(a_tree.nodes, nullptr, nullptr);
		return out;
	}

	SuggestionIndex::SuggestionIndex(std::vector<Suggestion> a_suggestions, const Resolver& a_resolver) :
		_suggestions(std::move(a_suggestions))
	{
		_compiled.reserve(_suggestions.size());
		for (const auto& s : _suggestions) {
			_compiled.emplace_back(s.match, a_resolver);
			_kinds.push_back(KindsOf(s.match));
		}
	}

	void SuggestionIndex::Build(const ItemIndex& a_items)
	{
		std::vector<std::vector<std::uint32_t>> buckets(kKindCount);
		std::vector<std::uint32_t>              everything;
		for (std::uint32_t i = 0; i < a_items.Size(); ++i) {
			const auto k = static_cast<std::size_t>(a_items[i].kind);
			if (k < kKindCount) {
				buckets[k].push_back(i);
			}
			everything.push_back(i);
		}
		_matches.assign(_suggestions.size(), {});
		for (std::size_t s = 0; s < _suggestions.size(); ++s) {
			auto& out = _matches[s];
			auto  scan = [&](const std::vector<std::uint32_t>& a_candidates) {
                for (const auto i : a_candidates) {
                    if (_compiled[s].Test(a_items[i])) {
                        out.push_back(i);
                    }
                }
			};
			if (_kinds[s].empty()) {
				scan(everything);
			} else {
				for (const auto k : _kinds[s]) {
					scan(buckets[static_cast<std::size_t>(k)]);
				}
				std::ranges::sort(out);
			}
		}
	}

	std::vector<SuggestionIndex::Ranked> SuggestionIndex::Rank(const ItemIndex& a_items, const Tree& a_tree, std::string_view a_parentId, const Resolver& a_resolver, std::size_t a_limit,
		const std::unordered_set<std::uint32_t>& a_owned) const
	{
		const auto           n = a_items.Size();
		std::vector<std::uint8_t> reach(n, 1);
		const std::vector<Node>* siblings = &a_tree.nodes;

		if (!a_parentId.empty()) {
			Path path;
			if (!FindPath(a_tree.nodes, a_parentId, path)) {
				return {};
			}
			for (const auto& [level, index] : path) {
				const auto& nodes = *level;
				if (!Present(nodes[index], a_resolver)) {
					return {};
				}
				const NodeTest        self(nodes[index], a_resolver);
				std::vector<NodeTest> earlier;
				for (const auto j : MatchOrder(nodes)) {
					if (j == index) {
						break;
					}
					if (Present(nodes[j], a_resolver)) {
						earlier.emplace_back(nodes[j], a_resolver);
					}
				}
				for (std::size_t i = 0; i < n; ++i) {
					if (reach[i] && (!self.Test(a_items[i]) || std::ranges::any_of(earlier, [&](const NodeTest& c) { return c.Test(a_items[i]); }))) {
						reach[i] = 0;
					}
				}
			}
			siblings = &path.back().first->at(path.back().second).children;
		}
		const auto reached = static_cast<std::size_t>(std::ranges::count(reach, 1));

		SetRegistry seen;
		for (const auto& node : *siblings) {
			if (!Present(node, a_resolver)) {
				continue;
			}
			const NodeTest             c(node, a_resolver);
			std::vector<std::uint32_t> taken;
			for (std::uint32_t i = 0; i < n; ++i) {
				if (reach[i] && c.Test(a_items[i])) {
					taken.push_back(i);
				}
			}
			seen.Insert(std::move(taken));
		}

		std::vector<Ranked> out;
		for (std::size_t s = 0; s < _suggestions.size() && s < _matches.size(); ++s) {
			std::vector<std::uint32_t> taken;
			for (const auto i : _matches[s]) {
				if (reach[i]) {
					taken.push_back(i);
				}
			}
			const auto count = taken.size();
			const auto owned = a_owned.empty() ? 0 : static_cast<std::size_t>(std::ranges::count_if(taken, [&](std::uint32_t i) { return a_owned.contains(a_items[i].formID); }));
			if (count == 0 || count == reached || !seen.Insert(std::move(taken))) {
				continue;
			}
			out.push_back({ s, count, owned });
		}
		std::ranges::stable_sort(out, [&](const Ranked& a, const Ranked& b) {
			if (a.owned != b.owned) {
				return a.owned > b.owned;
			}
			return a.count != b.count ? a.count > b.count : _suggestions[a.suggestion].name < _suggestions[b.suggestion].name;
		});
		if (out.size() > a_limit) {
			out.resize(a_limit);
		}
		return out;
	}
}
