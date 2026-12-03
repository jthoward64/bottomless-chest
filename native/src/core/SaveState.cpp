// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/SaveState.h"

#include <algorithm>
#include <format>
#include <iterator>
#include <stdexcept>

namespace BC::Core
{
	using json = nlohmann::json;

	std::string_view ToString(SortPrompt a_prompt)
	{
		switch (a_prompt) {
		case SortPrompt::kAlways:
			return "always";
		case SortPrompt::kNever:
			return "never";
		default:
			return "ask";
		}
	}

	SortPrompt ParseSortPrompt(std::string_view a_text)
	{
		if (a_text == "always") {
			return SortPrompt::kAlways;
		}
		if (a_text == "never") {
			return SortPrompt::kNever;
		}
		return SortPrompt::kAsk;
	}

	ItemRules MergeRules(const ItemRules& a_shared, const ItemRules* a_own)
	{
		ItemRules out = a_shared;
		if (!a_own) {
			return out;
		}
		for (const auto& ref : a_own->neverStore) {
			if (std::ranges::find(out.neverStore, ref) == out.neverStore.end()) {
				out.neverStore.push_back(ref);
			}
		}
		for (const auto& [ref, count] : a_own->keep) {
			auto& slot = out.keep[ref];
			slot = std::max(slot, count);
		}
		return out;
	}

	namespace
	{
		json RulesJson(const ItemRules& a_rules)
		{
			return { { "neverStore", a_rules.neverStore }, { "keep", a_rules.keep } };
		}

		ItemRules ParseRules(const json& a_json)
		{
			ItemRules out;
			for (const auto& ref : a_json.value("neverStore", json::array())) {
				out.neverStore.push_back(ref.get<std::string>());
			}
			for (const auto& [ref, count] : a_json.value("keep", json::object()).items()) {
				const auto n = count.get<std::int32_t>();
				if (n <= 0) {
					throw std::invalid_argument("keep counts must be positive");
				}
				out.keep[ref] = n;
			}
			return out;
		}
	}

	json ToJson(const SaveState& a_state)
	{
		json storages = json::object();
		for (const auto& [id, ref] : a_state.storages) {
			storages[id] = ref;
		}
		json hotkeys = json::object();
		for (const auto& [action, key] : a_state.hotkeys) {
			hotkeys[action] = { { "device", key.device }, { "id", key.id } };
		}
		json own = json::object();
		for (const auto& [ref, rules] : a_state.followerOwn) {
			own[ref] = RulesJson(rules);
		}
		return json{
			{ "hotkeys", hotkeys },
			{ "followers", RulesJson(a_state.followers) },
			{ "followerOwn", own },
			{ "tree", ToJson(a_state.tree) },
			{ "storages", storages },
			{ "sortingChest", a_state.sortingChest },
			{ "depositBox", a_state.depositBox },
			{ "viewBox", a_state.viewBox },
			{ "placedChests", a_state.placedChests },
			{ "keep", a_state.keep },
			{ "sortPrompt", ToString(a_state.sortPrompt) },
			{ "allowCells", a_state.allowCells },
			{ "allowLocations", a_state.allowLocations },
			{ "editorOpen", a_state.editorOpen },
			{ "collapsed", a_state.collapsed },
			{ "chestModel", a_state.chestModel },
			{ "chestsTurned", a_state.chestsTurned },
			{ "confirmStore", a_state.confirmStore },
			{ "neverStore", a_state.neverStore },
		};
	}

	std::vector<std::string> FromJson(const json& a_json, SaveState& a_state)
	{
		a_state = {};
		std::vector<std::string> problems;
		if (!a_json.is_object()) {
			problems.push_back("the saved state is not a JSON object");
			return problems;
		}
		auto field = [&](std::string_view a_key, auto&& a_read) {
			const auto it = a_json.find(a_key);
			if (it == a_json.end()) {
				return;
			}
			try {
				a_read(*it);
			} catch (const std::exception& e) {
				problems.push_back(std::format("{}: {}", a_key, e.what()));
			}
		};
		auto ref = [](const json& a_value) {
			if (!a_value.is_number_unsigned() || a_value.get<std::uint64_t>() > 0xFFFFFFFF) {
				throw std::invalid_argument("not a form ID: " + a_value.dump());
			}
			return a_value.get<std::uint32_t>();
		};
		auto entries = [&](std::string_view a_key, const json& a_object, auto&& a_add) {
			if (!a_object.is_object() && !a_object.is_array()) {
				throw std::invalid_argument("expected an object or a list");
			}
			for (const auto& [k, v] : a_object.items()) {
				try {
					a_add(k, v);
				} catch (const std::exception& e) {
					problems.push_back(std::format("{} {}: {}", a_key, k, e.what()));
				}
			}
		};

		field("tree", [&](const json& v) { a_state.tree = ParseTree(v); });
		field("storages", [&](const json& v) {
			entries("storages", v, [&](const std::string& k, const json& e) { a_state.storages[k] = ref(e); });
		});
		field("sortingChest", [&](const json& v) { a_state.sortingChest = ref(v); });
		field("depositBox", [&](const json& v) { a_state.depositBox = ref(v); });
		field("viewBox", [&](const json& v) { a_state.viewBox = ref(v); });
		field("placedChest", [&](const json& v) {
			if (const auto r = ref(v); r && a_state.placedChests.empty()) {
				a_state.placedChests.push_back(r);
			}
		});
		field("placedChests", [&](const json& v) {
			std::vector<std::uint32_t> list;
			for (const auto& e : v.get_ref<const json::array_t&>()) {
				list.push_back(ref(e));
			}
			a_state.placedChests = std::move(list);
		});
		field("keep", [&](const json& v) {
			entries("keep", v, [&](const std::string& k, const json& e) {
				const auto count = e.get<std::int32_t>();
				if (count <= 0) {
					throw std::invalid_argument("count must be positive");
				}
				a_state.keep[k] = count;
			});
		});
		field("sortPrompt", [&](const json& v) { a_state.sortPrompt = ParseSortPrompt(v.get<std::string>()); });
		field("allowCells", [&](const json& v) {
			entries("allowCells", v, [&](const std::string&, const json& e) { a_state.allowCells.push_back(e.get<std::string>()); });
		});
		field("allowLocations", [&](const json& v) {
			entries("allowLocations", v, [&](const std::string&, const json& e) { a_state.allowLocations.push_back(e.get<std::string>()); });
		});
		field("editorOpen", [&](const json& v) { a_state.editorOpen = v.get<bool>(); });
		field("chestModel", [&](const json& v) { a_state.chestModel = v.get<std::string>(); });
		field("chestsTurned", [&](const json& v) { a_state.chestsTurned = v.get<bool>(); });
		field("collapsed", [&](const json& v) {
			entries("collapsed", v, [&](const std::string&, const json& e) { a_state.collapsed.push_back(e.get<std::string>()); });
		});
		field("confirmStore", [&](const json& v) { a_state.confirmStore = v.get<bool>(); });
		field("followers", [&](const json& v) { a_state.followers = ParseRules(v); });
		field("followerOwn", [&](const json& v) {
			entries("followerOwn", v, [&](const std::string& k, const json& e) {
				auto rules = ParseRules(e);
				a_state.followerOwn[k] = std::move(rules);
			});
		});
		field("hotkeys", [&](const json& v) {
			entries("hotkeys", v, [&](const std::string& k, const json& e) {
				if (std::ranges::find(kHotkeyActions, k) == std::end(kHotkeyActions)) {
					throw std::invalid_argument("unknown action");
				}
				const Hotkey key{ e.at("device").get<std::uint32_t>(), e.at("id").get<std::uint32_t>() };
				a_state.hotkeys[k] = key;
			});
		});
		field("neverStore", [&](const json& v) {
			std::vector<std::string> list;
			entries("neverStore", v, [&](const std::string&, const json& e) { list.push_back(e.get<std::string>()); });
			a_state.neverStore = std::move(list);
		});
		return problems;
	}

	void RemapRefs(SaveState& a_state, const std::function<std::uint32_t(std::uint32_t)>& a_resolve)
	{
		auto remap = [&](std::uint32_t& a_ref) {
			if (a_ref && (a_ref >> 24) != 0xFF) {
				a_ref = a_resolve(a_ref);
			}
		};
		for (auto& [id, ref] : a_state.storages) {
			remap(ref);
		}
		remap(a_state.sortingChest);
		remap(a_state.depositBox);
		remap(a_state.viewBox);
		for (auto& ref : a_state.placedChests) {
			remap(ref);
		}
		std::erase(a_state.placedChests, 0u);
	}
}
