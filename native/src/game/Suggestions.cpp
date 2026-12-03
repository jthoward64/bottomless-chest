// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Suggestions.h"

#include "core/Suggest.h"
#include "game/Items.h"
#include "game/State.h"
#include "game/Storage.h"

namespace BC::Suggestions
{
	using json = nlohmann::json;

	namespace
	{
		constexpr std::size_t kLimit = 300;

		struct PendingRequest
		{
			std::string                             parent;
			json                                    tree;
			std::function<void(const json&)>        send;
		};

		std::unique_ptr<Core::ItemIndex>       items;
		std::unique_ptr<Core::SuggestionIndex> index;
		bool                                   started = false;
		bool                                   ready = false;
		std::optional<PendingRequest>          pending;

		bool PluginLoaded(std::string_view a_plugin)
		{
			return RE::TESDataHandler::GetSingleton()->LookupModByName(a_plugin) != nullptr;
		}

		std::unique_ptr<Core::ItemIndex> IndexItems()
		{
			auto       out = std::make_unique<Core::ItemIndex>();
			const auto dh = RE::TESDataHandler::GetSingleton();
			Items::Facts facts;
			for (const auto type : { RE::FormType::Weapon, RE::FormType::Armor, RE::FormType::Ammo, RE::FormType::AlchemyItem, RE::FormType::Ingredient,
					 RE::FormType::Book, RE::FormType::Scroll, RE::FormType::SoulGem, RE::FormType::Misc, RE::FormType::KeyMaster, RE::FormType::Light }) {
				for (const auto form : dh->GetFormArray(type)) {
					const auto object = form ? form->As<RE::TESBoundObject>() : nullptr;
					if (!object || Items::IsExcludedFromAutoStore(object)) {
						continue;
					}
					if (const auto light = object->As<RE::TESObjectLIGH>(); light && !light->CanBeCarried()) {
						continue;
					}
					facts.Fill(object, nullptr);
					out->Add(facts.facts, facts.facts.keywords, facts.name, facts.plugin);
				}
			}
			return out;
		}

		std::vector<Core::Suggestion> Candidates()
		{
			std::vector<Core::Suggestion> out;
			std::vector<const Core::Preset*> presets;
			if (const auto first = Library::DefaultPreset()) {
				presets.push_back(first);
			}
			for (const auto& p : Library::Presets()) {
				if (std::ranges::find(presets, &p) == presets.end()) {
					presets.push_back(&p);
				}
			}
			for (const auto p : presets) {
				std::ranges::move(Core::SuggestionsFromTree(p->tree, p->name, PluginLoaded), std::back_inserter(out));
			}
			std::ranges::move(Core::SuggestionsFromTree(Library::ImportedCategories(), Library::Str("suggestSourceImport"), PluginLoaded), std::back_inserter(out));
			return out;
		}

		// form IDs in the player's inventory and in the storages a_parent covers: all of them at the top level
		std::unordered_set<std::uint32_t> Owned(const Core::Tree& a_tree, const std::string& a_parent)
		{
			std::unordered_set<std::uint32_t> out;
			const auto add = [&](RE::TESObjectREFR* a_ref) {
				if (!a_ref) {
					return;
				}
				for (const auto& [object, data] : a_ref->GetInventory()) {
					if (object && data.first > 0) {
						out.insert(object->GetFormID());
					}
				}
			};
			add(RE::PlayerCharacter::GetSingleton());
			if (a_parent.empty()) {
				for (const auto& [id, formID] : GetState().storages) {
					add(Storage::Get(id, false));
				}
				add(Storage::Get(Storage::kSortingId, false));
			} else {
				for (const auto& id : Core::BranchStorageIds(a_tree, a_parent, {})) {
					add(Storage::Get(id, false));
				}
			}
			return out;
		}

		json Answer(const std::string& a_parent, const json& a_tree)
		{
			json out{ { "type", "suggestions" }, { "parent", a_parent } };
			try {
				const auto tree = Core::ParseTree(a_tree);
				json       list = json::array();
				for (const auto& r : index->Rank(*items, tree, a_parent, Items::MakeResolver(), kLimit, Owned(tree, a_parent))) {
					const auto& s = index->At(r.suggestion);
					list.push_back({ { "name", s.name }, { "context", s.context }, { "source", s.source }, { "count", r.count }, { "owned", r.owned },
						{ "match", Core::ToJson(s.match) } });
				}
				out["items"] = std::move(list);
			} catch (const std::exception& e) {
				out["error"] = e.what();
			}
			return out;
		}

		void Start()
		{
			started = true;
			const auto t0 = std::chrono::steady_clock::now();
			items = IndexItems();
			index = std::make_unique<Core::SuggestionIndex>(Candidates(), Items::MakeResolver());
			SKSE::log::info("indexed {} items and {} suggestions in {} ms; matching them in the background", items->Size(), index->Size(),
				std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
			std::thread([] {
				const auto t1 = std::chrono::steady_clock::now();
				index->Build(*items);
				const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t1).count();
				SKSE::GetTaskInterface()->AddTask([ms] {
					SKSE::log::info("suggestions ready after {} ms", ms);
					ready = true;
					if (auto p = std::exchange(pending, std::nullopt)) {
						p->send(Answer(p->parent, p->tree));
					}
				});
			}).detach();
		}
	}

	void Request(std::string a_parent, const json& a_tree, std::function<void(const json&)> a_send)
	{
		if (ready) {
			a_send(Answer(a_parent, a_tree));
			return;
		}
		pending = PendingRequest{ a_parent, a_tree, a_send };
		if (!started) {
			Start();
		}
		a_send(json{ { "type", "suggestions" }, { "parent", a_parent }, { "pending", true } });
	}
}
