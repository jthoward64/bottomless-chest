// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Storage.h"

#include "core/Plan.h"
#include "core/Search.h"
#include "game/Forms.h"
#include "game/Items.h"
#include "game/State.h"

namespace BC::Storage
{
	using json = nlohmann::json;

	namespace
	{
		constexpr std::size_t kMaxSearchResults = 200;

		RE::TESObjectREFR* Resolve(RE::FormID a_id)
		{
			if (!a_id) {
				return nullptr;
			}
			const auto ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(a_id);
			return ref && !ref->IsDeleted() ? ref : nullptr;
		}

		RE::TESObjectREFR* Create(std::string_view a_name)
		{
			const auto& forms = Forms::Get();
			auto        ref = forms.anchor->PlaceObjectAtMe(forms.storage, true);
			if (!ref) {
				SKSE::log::warn("could not place a storage at the anchor; placing it at the player and moving it");
				ref = RE::PlayerCharacter::GetSingleton()->PlaceObjectAtMe(forms.storage, true);
				if (ref) {
					ref->MoveTo(forms.anchor);
				}
			}
			if (!ref) {
				SKSE::log::error("could not create a storage ref");
				return nullptr;
			}
			ref->SetDisplayName(RE::BSFixedString(std::string(a_name)), true);
			SKSE::log::info("created storage {:08X} for {}", ref->GetFormID(), a_name);
			return ref.get();
		}

		void Destroy(RE::TESObjectREFR* a_ref)
		{
			a_ref->Disable();
			a_ref->SetDelete(true);
		}

		struct Plan
		{
			RE::TESBoundObject* object;
			RE::ExtraDataList*  xList;
			std::int32_t        count;
			RE::TESObjectREFR*  target;
		};

		Moved Execute(RE::TESObjectREFR* a_from, std::vector<Plan>& a_plan)
		{
			// extra-data stacks first; a null-list removal could otherwise take one of them
			std::ranges::stable_partition(a_plan, [](const Plan& p) { return p.xList != nullptr; });
			Moved moved;
			for (const auto& p : a_plan) {
				if (p.count <= 0 || !p.target) {
					continue;
				}
				a_from->RemoveItem(p.object, p.count, RE::ITEM_REMOVE_REASON::kStoreInContainer, p.xList, p.target);
				moved.items += p.count;
				++moved.stacks;
			}
			return moved;
		}

		Moved MoveAll(RE::TESObjectREFR* a_from, RE::TESObjectREFR* a_to)
		{
			std::vector<Plan> plan;
			for (const auto& inst : Items::Instances(a_from)) {
				plan.push_back({ inst.object, inst.xList, inst.count, a_to });
			}
			return Execute(a_from, plan);
		}

		std::int64_t MsSince(std::chrono::steady_clock::time_point a_start)
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - a_start).count();
		}

		// Auto-store from a_from: a_quick limits it to Quick Store nodes, a_only (when set) to items bound for those
		// nodes' storages; a_never and a_keep say what stays with a_from
		struct StorePlan
		{
			std::vector<Plan>        moves;
			std::vector<std::string> nodes;  // the node each move goes to
		};

		using NodeSet = std::unordered_set<std::string>;

		StorePlan PlanStoreFrom(RE::TESObjectREFR* a_from, bool a_quick, const NodeSet* a_only, const std::vector<std::string>& a_never,
			const std::map<std::string, std::int32_t>& a_keep)
		{
			const auto&  tree = CompiledFresh();
			const auto   instances = Items::Instances(a_from);
			Items::Facts facts;

			std::unordered_set<std::string> never(a_never.begin(), a_never.end());
			std::vector<Core::StoreStack>   stacks;
			stacks.reserve(instances.size());
			for (const auto& inst : instances) {
				Core::StoreStack s;
				s.object = inst.object->GetFormID();
				s.hasExtra = inst.xList != nullptr;
				s.count = inst.count;
				s.excluded = Items::IsExcludedFromAutoStore(inst.object) || never.contains(Forms::ToRef(inst.object));
				s.isProtected = Items::IsProtected(inst);
				s.equippable = Items::IsEquippable(inst.object);
				stacks.push_back(s);
			}
			const auto moves = Core::PlanStore(
				stacks, a_quick,
				[&](std::uint32_t a_object) {
					const auto it = a_keep.find(Forms::ToRef(RE::TESForm::LookupByID(a_object)));
					return it == a_keep.end() ? 0 : it->second;
				},
				[&](std::size_t a_index) {
					facts.Fill(instances[a_index].object, instances[a_index].xList);
					const auto route = tree.RouteCached(facts.facts);
					return !a_only || (route.storageNode && a_only->contains(route.storageNode->id)) ? route : Core::RouteResult{};
				});

			StorePlan out;
			for (const auto& m : moves) {
				const auto& inst = instances[m.stack];
				out.moves.push_back({ inst.object, inst.xList, m.count, Get(m.storage->id) });
				out.nodes.push_back(m.storage->id);
			}
			return out;
		}

		Moved StoreFrom(RE::TESObjectREFR* a_from, bool a_quick, const NodeSet* a_only, const std::vector<std::string>& a_never,
			const std::map<std::string, std::int32_t>& a_keep)
		{
			auto plan = PlanStoreFrom(a_from, a_quick, a_only, a_never, a_keep);
			auto moved = Execute(a_from, plan.moves);
			for (const auto& id : plan.nodes) {
				moved.Touch(id);
			}
			return moved;
		}

		// a_fn(follower, the rules that apply to them) for each follower
		void ForEachFollowerRules(const std::function<void(RE::Actor*, const Core::ItemRules&)>& a_fn)
		{
			const auto& state = GetState();
			for (const auto actor : Followers()) {
				const auto own = state.followerOwn.find(Forms::ToRef(actor));
				a_fn(actor, Core::MergeRules(state.followers, own == state.followerOwn.end() ? nullptr : &own->second));
			}
		}
	}

	std::string NameOf(std::string_view a_nodeId)
	{
		if (a_nodeId == kSortingId || a_nodeId == kDepositId || a_nodeId == kViewId) {
			return Library::Str("sortingChestName");
		}
		const auto node = Core::FindNode(GetState().tree.nodes, a_nodeId);
		return node ? node->name : std::string(a_nodeId);
	}

	RE::TESObjectREFR* SortingChest()
	{
		return Get(kSortingId);
	}

	RE::TESObjectREFR* Get(std::string_view a_nodeId, bool a_create)
	{
		auto& state = GetState();
		if (a_nodeId == kSortingId || a_nodeId == kDepositId || a_nodeId == kViewId) {
			auto& slot = a_nodeId == kSortingId ? state.sortingChest : a_nodeId == kDepositId ? state.depositBox : state.viewBox;
			if (auto ref = Resolve(slot)) {
				return ref;
			}
			if (!a_create) {
				return nullptr;
			}
			const auto ref = Create(NameOf(a_nodeId));
			slot = ref ? ref->GetFormID() : 0;
			return ref;
		}
		const std::string id(a_nodeId);
		if (const auto it = state.storages.find(id); it != state.storages.end()) {
			if (auto ref = Resolve(it->second)) {
				return ref;
			}
		}
		if (!a_create) {
			return nullptr;
		}
		const auto ref = Create(NameOf(a_nodeId));
		if (ref) {
			state.storages[id] = ref->GetFormID();
		}
		return ref;
	}

	Moved StoreFromPlayer(bool a_quick)
	{
		const auto& state = GetState();
		const auto  moved = StoreFrom(RE::PlayerCharacter::GetSingleton(), a_quick, nullptr, state.neverStore, state.keep);
		SKSE::log::info("{} stored {} items in {} stacks", a_quick ? "quick store" : "store all", moved.items, moved.stacks);
		return moved;
	}

	Moved StoreInto(std::string_view a_nodeId, bool a_branch)
	{
		const auto& state = GetState();
		NodeSet     only{ std::string(a_nodeId) };
		if (const auto node = Core::FindNode(state.tree.nodes, a_nodeId); node && a_branch) {
			const std::function<void(const Core::Node&)> add = [&](const Core::Node& a_node) {
				for (const auto& c : a_node.children) {
					only.insert(c.id);
					add(c);
				}
			};
			add(*node);
		}
		const auto moved = StoreFrom(RE::PlayerCharacter::GetSingleton(), false, &only, state.neverStore, state.keep);
		SKSE::log::info("store into {}{} stored {} items in {} stacks", a_nodeId, a_branch ? " and below" : "", moved.items, moved.stacks);
		return moved;
	}

	std::vector<RE::Actor*> Followers()
	{
		constexpr RE::FormID kCurrentFollowerFaction = 0x05C84E;
		const auto           faction = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESFaction>(kCurrentFollowerFaction, "Skyrim.esm"sv);
		std::vector<RE::Actor*> out;
		const auto add = [&](RE::Actor* a_actor) {
			if (a_actor && !a_actor->IsDead() && std::ranges::find(out, a_actor) == out.end()) {
				out.push_back(a_actor);
			}
		};
		if (const auto lists = RE::ProcessLists::GetSingleton()) {
			lists->ForEachHighActor([&](RE::Actor* a_actor) {
				if (!a_actor || a_actor->IsCommandedActor() || a_actor->IsSummoned()) {
					return RE::BSContainer::ForEachResult::kContinue;
				}
				// waiting followers can lose the teammate flag but keep the follower faction
				if (a_actor->IsPlayerTeammate() || (faction && a_actor->IsInFaction(faction) && a_actor->GetFactionRank(faction, false) >= 0)) {
					add(a_actor);
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
		}
		if (const auto horse = RE::PlayerCharacter::GetSingleton()->QLastRiddenMount().get(); horse && horse->Is3DLoaded()) {
			add(horse.get());
		}
		return out;
	}

	StoredFromFollowers StoreFromFollowers()
	{
		StoredFromFollowers out;
		ForEachFollowerRules([&](RE::Actor* a_actor, const Core::ItemRules& a_rules) {
			const auto moved = StoreFrom(a_actor, false, nullptr, a_rules.neverStore, a_rules.keep);
			SKSE::log::info("stored {} items in {} stacks from {}", moved.items, moved.stacks, a_actor->GetDisplayFullName());
			out.moved += moved;
			out.followers.emplace_back(a_actor->GetDisplayFullName());
		});
		return out;
	}

	StorePreview PreviewStore(std::string_view a_kind)
	{
		std::map<std::string, std::int32_t> byNode;
		StorePreview                        out;
		const auto add = [&](const StorePlan& a_plan) {
			for (std::size_t i = 0; i < a_plan.moves.size(); ++i) {
				byNode[a_plan.nodes[i]] += a_plan.moves[i].count;
				out.items += a_plan.moves[i].count;
			}
		};
		if (a_kind == "storeFollowers") {
			ForEachFollowerRules([&](RE::Actor* a_actor, const Core::ItemRules& a_rules) {
				add(PlanStoreFrom(a_actor, false, nullptr, a_rules.neverStore, a_rules.keep));
				out.followers.emplace_back(a_actor->GetDisplayFullName());
			});
		} else {
			const auto& state = GetState();
			add(PlanStoreFrom(RE::PlayerCharacter::GetSingleton(), a_kind == "quickStore", nullptr, state.neverStore, state.keep));
		}
		for (const auto& [id, count] : byNode) {
			out.storages.emplace_back(NameOf(id), count);
		}
		std::ranges::stable_sort(out.storages, [](const auto& a, const auto& b) { return a.second > b.second; });
		return out;
	}

	namespace
	{
		std::vector<std::string> LostIds()
		{
			const auto&              state = GetState();
			std::vector<std::string> existing;
			for (const auto& [id, ref] : state.storages) {
				existing.push_back(id);
			}
			return Core::StoragesToRetire(state.tree, existing);
		}

		// Moves a_from's items to the storages their categories own, except those already in a_ownId's storage;
		// what matches nothing goes to a_unmatched, or stays when that is null
		Moved Reroute(RE::TESObjectREFR* a_from, std::string_view a_ownId, RE::TESObjectREFR* a_unmatched)
		{
			if (!a_from) {
				return {};
			}
			const auto&       tree = CompiledFresh();
			Items::Facts      facts;
			std::vector<Plan> plan;
			for (const auto& inst : Items::Instances(a_from)) {
				facts.Fill(inst.object, inst.xList);
				const auto route = tree.RouteCached(facts.facts);
				if (route.storageNode && route.storageNode->id != a_ownId) {
					plan.push_back({ inst.object, inst.xList, inst.count, Get(route.storageNode->id) });
				} else if (!route.storageNode && a_unmatched && a_unmatched != a_from) {
					plan.push_back({ inst.object, inst.xList, inst.count, a_unmatched });
				}
			}
			return Execute(a_from, plan);
		}
	}

	Moved Sort(RE::TESObjectREFR* a_from)
	{
		const auto moved = Reroute(a_from, {}, nullptr);
		SKSE::log::info("sorted {} items in {} stacks", moved.items, moved.stacks);
		return moved;
	}

	Moved ResortAll()
	{
		const auto  t0 = std::chrono::steady_clock::now();
		const auto& state = GetState();
		const auto  dh = RE::TESDataHandler::GetSingleton();
		const auto  inactive = Core::InactiveNodeIds(state.tree, [&](std::string_view a_plugin) { return dh->LookupModByName(a_plugin) != nullptr; });
		const auto  lost = LostIds();
		std::vector<std::string> ids;
		for (const auto& [id, ref] : state.storages) {
			if (!std::ranges::contains(inactive, id) && !std::ranges::contains(lost, id)) {
				ids.push_back(id);
			}
		}
		const auto sorting = SortingChest();
		Moved      total;
		for (const auto& id : ids) {
			total += Reroute(Get(id, false), id, sorting);
		}
		total += Reroute(sorting, kSortingId, nullptr);
		SKSE::log::info("resorted {} items in {} stacks from {} storages in {} ms", total.items, total.stacks, ids.size(), MsSince(t0));
		return total;
	}

	Moved EmptyDepositBox(bool a_sort)
	{
		const auto box = Get(kDepositId, false);
		if (!box) {
			return {};
		}
		const auto moved = a_sort ? Sort(box) : Moved{};
		if (const auto sorting = SortingChest()) {
			MoveAll(box, sorting);
		}
		return moved;
	}

	Moved ReturnAll()
	{
		const auto player = RE::PlayerCharacter::GetSingleton();
		auto&      state = GetState();
		Moved      total;
		auto       drain = [&](RE::TESObjectREFR* a_ref, std::string_view a_id) {
			if (!a_ref) {
				return;
			}
			std::vector<Plan> plan;
			for (const auto& inst : Items::Instances(a_ref)) {
				plan.push_back({ inst.object, inst.xList, inst.count, player });
			}
			total += Execute(a_ref, plan);
			total.Touch(a_id);
		};
		for (const auto& [id, ref] : state.storages) {
			drain(Resolve(ref), id);
		}
		drain(Resolve(state.sortingChest), kSortingId);
		drain(Resolve(state.depositBox), kDepositId);
		drain(Resolve(state.viewBox), kViewId);
		return total;
	}

	void Reconcile()
	{
		auto&                    state = GetState();
		std::vector<std::string> existing;
		for (const auto& [id, ref] : state.storages) {
			const auto node = Core::FindNode(state.tree.nodes, id);
			if (const auto r = Resolve(ref); r && node) {
				r->SetDisplayName(RE::BSFixedString(node->name), true);
			}
			existing.push_back(id);
		}
		for (const auto& id : Core::StoragesToRetire(state.tree, existing)) {
			if (const auto ref = Resolve(state.storages.at(id))) {
				const auto sorting = SortingChest();
				if (sorting) {
					MoveAll(ref, sorting);
				}
				if (!sorting || !Items::Instances(ref).empty()) {
					SKSE::log::error("could not empty the storage for {}; keeping it", id);
					continue;
				}
				Destroy(ref);
				SKSE::log::info("retired storage for {}", id);
			}
			state.storages.erase(id);
		}
	}

	Moved Restock()
	{
		const auto player = RE::PlayerCharacter::GetSingleton();
		auto&      state = GetState();
		std::vector<Core::Want> wants;
		for (const auto& [ref, count] : state.keep) {
			const auto form = Forms::FromRef(ref);
			const auto object = form ? form->As<RE::TESBoundObject>() : nullptr;
			if (object) {
				wants.push_back({ object->GetFormID(), count - Items::CountOf(player, object) });
			}
		}
		std::vector<std::string>                  ids;
		std::vector<RE::TESObjectREFR*>          refs;
		std::vector<std::vector<Items::Instance>> instances;
		std::vector<std::vector<Core::Stack>>     stacks;
		for (const auto& id : Core::StorageNodeIds(state.tree)) {
			if (const auto ref = Get(id, false)) {
				ids.push_back(id);
				refs.push_back(ref);
				auto& inst = instances.emplace_back(Items::Instances(ref));
				auto& st = stacks.emplace_back();
				for (const auto& i : inst) {
					st.push_back({ i.object->GetFormID(), i.xList != nullptr, i.count });
				}
			}
		}
		std::vector<std::vector<Plan>> plans(refs.size());
		for (const auto& m : Core::PlanRestock(wants, stacks)) {
			const auto& inst = instances[m.container][m.stack];
			plans[m.container].push_back({ inst.object, inst.xList, m.count, player });
		}
		Moved total;
		for (std::size_t c = 0; c < refs.size(); ++c) {
			if (!plans[c].empty()) {
				total += Execute(refs[c], plans[c]);
				total.Touch(ids[c]);
			}
		}
		SKSE::log::info("restocked {} items in {} stacks", total.items, total.stacks);
		return total;
	}

	std::vector<Lost> LostStorages()
	{
		const auto&       state = GetState();
		std::vector<Lost> out;
		for (const auto& id : LostIds()) {
			const auto ref = Resolve(state.storages.at(id));
			const auto instances = ref ? Items::Instances(ref) : std::vector<Items::Instance>{};
			if (instances.empty()) {
				continue;
			}
			auto name = Library::Str("lostName");
			if (const auto pos = name.find("{name}"); pos != std::string::npos) {
				name.replace(pos, 6, ref->GetDisplayFullName());
			}
			const auto count = std::accumulate(instances.begin(), instances.end(), 0, [](std::int32_t a, const Items::Instance& i) { return a + i.count; });
			out.push_back({ id, std::move(name), count });
		}
		std::ranges::sort(out, {}, &Lost::name);
		return out;
	}

	bool IsLost(std::string_view a_id)
	{
		return std::ranges::contains(LostIds(), a_id);
	}

	void PruneLost()
	{
		auto& state = GetState();
		for (const auto& id : LostIds()) {
			const auto ref = Resolve(state.storages.at(id));
			if (ref && !Items::Instances(ref).empty()) {
				continue;
			}
			if (ref) {
				Destroy(ref);
			}
			state.storages.erase(id);
			SKSE::log::info("removed empty lost storage {}", id);
		}
	}

	bool Rehome(std::string_view a_id)
	{
		auto&      state = GetState();
		const auto lost = LostStorages();
		if (std::ranges::find(lost, a_id, &Lost::id) == lost.end()) {
			return false;
		}
		const std::string id(a_id);
		const auto        ref = Resolve(state.storages.at(id));
		if (const auto sorting = SortingChest(); sorting && ref) {
			MoveAll(ref, sorting);
		}
		if (ref && !Items::Instances(ref).empty()) {
			SKSE::log::error("could not empty the lost storage {}", id);
			return false;
		}
		if (ref) {
			Destroy(ref);
		}
		state.storages.erase(id);
		SKSE::log::info("emptied and removed lost storage {}", id);
		return true;
	}

	Moved Take(std::string_view a_nodeId, RE::TESBoundObject* a_object, std::int32_t a_count, const StackMatch* a_match)
	{
		const auto from = Get(a_nodeId, false);
		if (!from || !a_object || a_count <= 0) {
			return {};
		}
		const auto               player = RE::PlayerCharacter::GetSingleton();
		std::vector<Items::Instance> instances = Items::Instances(from);
		if (a_match) {
			Items::Facts facts;
			std::erase_if(instances, [&](const Items::Instance& inst) {
				if (inst.object != a_object) {
					return false;
				}
				facts.Fill(inst.object, inst.xList);
				return facts.name != a_match->name || facts.facts.enchanted != a_match->enchanted || facts.facts.tempered != a_match->tempered ||
				       facts.facts.stolen != a_match->stolen;
			});
		}
		std::vector<Core::Stack> stacks;
		for (const auto& inst : instances) {
			stacks.push_back({ inst.object->GetFormID(), inst.xList != nullptr, inst.count });
		}
		std::vector<Plan> plan;
		for (const auto& m : Core::PlanTake(stacks, a_object->GetFormID(), a_count)) {
			plan.push_back({ instances[m.stack].object, instances[m.stack].xList, m.count, player });
		}
		auto moved = Execute(from, plan);
		moved.Touch(a_nodeId);
		return moved;
	}

	bool Open(std::string_view a_nodeId)
	{
		const auto ref = Get(a_nodeId);
		if (!ref) {
			return false;
		}
		RE::ContainerMenu::OpenMenu(ref, RE::ContainerMenu::ContainerMode::kLoot);
		return true;
	}

	bool OpenBranch(std::string_view a_nodeId)
	{
		const auto t0 = std::chrono::steady_clock::now();
		const auto dh = RE::TESDataHandler::GetSingleton();
		const auto& tree = GetState().tree;
		const auto ids = Core::BranchStorageIds(tree, a_nodeId, Core::InactiveNodeIds(tree, [&](std::string_view a_plugin) { return dh->LookupModByName(a_plugin) != nullptr; }));
		const auto box = ids.empty() ? nullptr : Get(kViewId);
		if (!box) {
			return false;
		}
		EmptyViewBox();
		Moved moved;
		for (const auto& id : ids) {
			if (const auto ref = Get(id, false)) {
				const auto m = MoveAll(ref, box);
				moved.items += m.items;
				moved.stacks += m.stacks;
			}
		}
		box->SetDisplayName(RE::BSFixedString(NameOf(a_nodeId)), true);
		SKSE::log::info("view: {} items in {} stacks from {} storages of {} in {} ms", moved.items, moved.stacks, ids.size(), a_nodeId, MsSince(t0));
		RE::ContainerMenu::OpenMenu(box, RE::ContainerMenu::ContainerMode::kLoot);
		return true;
	}

	Moved EmptyViewBox()
	{
		const auto box = Get(kViewId, false);
		if (!box || Items::Instances(box).empty()) {
			return {};
		}
		const auto t0 = std::chrono::steady_clock::now();
		auto       moved = Sort(box);
		if (const auto sorting = SortingChest(); sorting && !Items::Instances(box).empty()) {
			const auto rest = MoveAll(box, sorting);
			SKSE::log::info("view: {} items matching no category went to the sorting chest", rest.items);
			moved.items += rest.items;
			moved.stacks += rest.stacks;
		}
		SKSE::log::info("view: emptied in {} ms", MsSince(t0));
		return moved;
	}

	namespace
	{
		struct Found
		{
			std::vector<Core::SearchHit> hits;
			bool                         fuzzy{ false };
		};

		// every hit of a search request, filtered and sorted, uncapped
		Found FindHits(const json& a_request)
		{
			Found      out;
			const auto query = Core::ParseQuery(a_request.value("query", ""));
			if (!query.valid) {
				return out;
			}
			Core::SearchOptions options;
			options.enchanted = a_request.value("enchanted", false);
			options.stolen = a_request.value("stolen", false);
			options.sort = Core::ParseSort(a_request.value("sort", "name"));

			std::unordered_set<RE::FormID> relics;
			std::unordered_set<RE::FormID> displayed;
			if (query.kind == Core::Query::Kind::kDisplay) {
				const auto dh = RE::TESDataHandler::GetSingleton();
				const auto master = dh->LookupForm<RE::BGSListForm>(0x609634, "DBM_RelicNotifications.esp"sv);
				const auto disp = dh->LookupForm<RE::BGSListForm>(0x558287, "DBM_RelicNotifications.esp"sv);
				if (!master || !disp) {
					return out;
				}
				master->ForEachForm([&](RE::TESForm* a_form) {
					relics.insert(a_form->GetFormID());
					return RE::BSContainer::ForEachResult::kContinue;
				});
				disp->ForEachForm([&](RE::TESForm* a_form) {
					displayed.insert(a_form->GetFormID());
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}

			const auto matches = [&](RE::TESBoundObject* a_object, const std::string& a_name, bool a_fuzzy) {
				switch (query.kind) {
				case Core::Query::Kind::kName:
					return a_fuzzy ? Core::FuzzyMatch(Core::ToLower(a_name), query.text) : Core::ToLower(a_name).find(query.text) != std::string::npos;
				case Core::Query::Kind::kBaseId:
					return Core::MatchesBaseId(query, a_object->GetFormID(), Forms::LocalID(a_object), Forms::PluginOf(a_object));
				case Core::Query::Kind::kEditorId:
					return Core::ToLower(a_object->GetFormEditorID()).find(query.text) != std::string::npos;
				case Core::Query::Kind::kKeyword:
					if (const auto kf = a_object->As<RE::BGSKeywordForm>()) {
						for (const auto kwd : kf->GetKeywords()) {
							if (kwd && Core::ToLower(kwd->GetFormEditorID()) == query.text) {
								return true;
							}
						}
					}
					return false;
				case Core::Query::Kind::kDisplay:
					return relics.contains(a_object->GetFormID()) && !displayed.contains(a_object->GetFormID()) &&
					       (query.text.empty() || Core::ToLower(a_name).find(query.text) != std::string::npos);
				}
				return false;
			};

			auto& state = GetState();
			std::vector<std::pair<std::string, std::string>> places;  // node id, shown name
			const auto category = a_request.value("category", "");
			if (!category.empty()) {
				const auto dh = RE::TESDataHandler::GetSingleton();
				for (const auto& id : Core::BranchStorageIds(state.tree, category, Core::InactiveNodeIds(state.tree, [&](std::string_view a_plugin) { return dh->LookupModByName(a_plugin) != nullptr; }))) {
					places.emplace_back(id, NameOf(id));
				}
			} else {
				for (const auto& id : Core::StorageNodeIds(state.tree)) {
					places.emplace_back(id, NameOf(id));
				}
				places.emplace_back(std::string(kSortingId), NameOf(kSortingId));
				for (const auto& lost : LostStorages()) {
					places.emplace_back(lost.id, lost.name);
				}
			}

			const auto scan = [&](bool a_fuzzy) {
				std::map<std::tuple<std::string, std::string, std::string, int>, std::size_t> index;
				Items::Facts                                                           facts;
				for (const auto& [id, shown] : places) {
					const auto ref = Get(id, false);
					if (!ref) {
						continue;
					}
					for (const auto& inst : Items::Instances(ref)) {
						facts.Fill(inst.object, inst.xList);
						if (!matches(inst.object, facts.name, a_fuzzy)) {
							continue;
						}
						Core::SearchHit hit{ .storage = id, .storageName = shown, .form = Forms::ToRef(inst.object), .formID = inst.object->GetFormID(), .name = facts.name, .count = inst.count,
							.value = facts.facts.value, .weight = facts.facts.weight, .enchanted = facts.facts.enchanted, .tempered = facts.facts.tempered,
							.stolen = facts.facts.stolen };
						if (!Core::PassesFilters(hit, options)) {
							continue;
						}
						const auto key = std::make_tuple(id, hit.form, hit.name, (hit.enchanted ? 1 : 0) | (hit.tempered ? 2 : 0) | (hit.stolen ? 4 : 0));
						if (const auto it = index.find(key); it != index.end()) {
							out.hits[it->second].count += inst.count;
						} else {
							index.emplace(key, out.hits.size());
							out.hits.push_back(std::move(hit));
						}
					}
				}
			};
			scan(false);
			if (out.hits.empty() && query.kind == Core::Query::Kind::kName) {
				scan(true);
				out.fuzzy = !out.hits.empty();
			}
			Core::SortHits(out.hits, options.sort);
			return out;
		}
	}

	json Search(const json& a_request)
	{
		const auto found = FindHits(a_request);
		json       results = json::array();
		std::int64_t total = 0;
		for (const auto& h : found.hits) {
			total += h.count;
			if (results.size() < kMaxSearchResults) {
				results.push_back({ { "storage", h.storage }, { "storageName", h.storageName }, { "form", h.form }, { "name", h.name }, { "count", h.count },
					{ "value", h.value }, { "weight", h.weight }, { "enchanted", h.enchanted }, { "tempered", h.tempered }, { "stolen", h.stolen } });
			}
		}
		return { { "type", "search" }, { "results", results }, { "total", total }, { "stacks", found.hits.size() }, { "fuzzy", found.fuzzy } };
	}

	Moved TakeAll(const json& a_request)
	{
		Moved taken;
		for (const auto& h : FindHits(a_request).hits) {
			const auto form = Forms::FromRef(h.form);
			const StackMatch match{ h.name, h.enchanted, h.tempered, h.stolen };
			taken += Take(h.storage, form ? form->As<RE::TESBoundObject>() : nullptr, h.count, &match);
		}
		return taken;
	}
}
