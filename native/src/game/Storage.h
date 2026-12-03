// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace BC::Storage
{
	inline constexpr auto kSortingId = "@sorting"sv;
	// what the deposit spell opens instead of the sorting chest, so nothing stored can be taken
	inline constexpr auto kDepositId = "@deposit"sv;
	// holds a category's whole branch while it is open, so the container menu can show it in one list
	inline constexpr auto kViewId = "@view"sv;

	// The storage ref for a node, or the sorting chest for kSortingId; created on first use
	[[nodiscard]] RE::TESObjectREFR* Get(std::string_view a_nodeId, bool a_create = true);
	[[nodiscard]] RE::TESObjectREFR* SortingChest();
	[[nodiscard]] std::string        NameOf(std::string_view a_nodeId);

	struct Moved
	{
		std::int32_t             items{ 0 };
		std::int32_t             stacks{ 0 };
		std::vector<std::string> storages;  // ids of the storages items went into or came out of

		void Touch(std::string_view a_id)
		{
			if (!std::ranges::contains(storages, a_id)) {
				storages.emplace_back(a_id);
			}
		}

		Moved& operator+=(const Moved& a_other)
		{
			items += a_other.items;
			stacks += a_other.stacks;
			for (const auto& id : a_other.storages) {
				Touch(id);
			}
			return *this;
		}
	};

	// Auto-store from the player; a_quick limits it to Quick Store nodes
	Moved StoreFromPlayer(bool a_quick);
	// Auto-store from the player into one category's storage, or with a_branch into it and every one below it
	Moved StoreInto(std::string_view a_nodeId, bool a_branch);
	// Loaded followers: teammates and members of the follower faction, including those told to wait, and the
	// player's last ridden horse; never summoned or commanded actors
	[[nodiscard]] std::vector<RE::Actor*> Followers();

	struct StoredFromFollowers
	{
		Moved                    moved;
		std::vector<std::string> followers;  // names
	};

	// Store all from every follower, leaving what the follower rules keep and anything worn
	StoredFromFollowers StoreFromFollowers();

	struct StorePreview
	{
		std::vector<std::pair<std::string, std::int32_t>> storages;  // storage name and items bound for it, most first
		std::int32_t                                       items{ 0 };
		std::vector<std::string>                           followers;  // names, for storeFollowers
	};

	// What storeAll, quickStore or storeFollowers would move, without moving anything
	[[nodiscard]] StorePreview PreviewStore(std::string_view a_kind);
	// Brings each Keep on hand item back up to its count from the category storages
	Moved Restock();
	// Routes a_from's contents; what matches nothing stays put
	Moved Sort(RE::TESObjectREFR* a_from);
	// Routes every storage's contents again, including what was put there by hand, and then the sorting chest's;
	// what matches nothing goes to the sorting chest. Inactive categories' and lost storages are left alone
	Moved ResortAll();
	// Sorts the deposit box if a_sort, then moves what is left into the sorting chest
	Moved EmptyDepositBox(bool a_sort);
	Moved ReturnAll();

	// Moves storages whose node no longer owns one into the sorting chest and renames the rest
	void Reconcile();

	struct Lost
	{
		std::string  id;
		std::string  name;
		std::int32_t count{ 0 };
	};

	// Storages whose category is gone and that still hold items, by name
	[[nodiscard]] std::vector<Lost> LostStorages();
	[[nodiscard]] bool              IsLost(std::string_view a_id);
	// Removes storages whose category is gone and that are empty
	void PruneLost();
	// Moves a lost storage's items into the sorting chest; true once it is empty and removed
	bool Rehome(std::string_view a_id);

	// which stacks of an item a take may use: those with this name and these flags
	struct StackMatch
	{
		std::string name;
		bool        enchanted{ false };
		bool        tempered{ false };
		bool        stolen{ false };
	};

	Moved Take(std::string_view a_nodeId, RE::TESBoundObject* a_object, std::int32_t a_count, const StackMatch* a_match = nullptr);

	// false when the storage could not be found or created
	bool Open(std::string_view a_nodeId);
	// Moves the storages of a_nodeId and every active category below it into the view box and opens that;
	// false when there was nothing to open
	bool OpenBranch(std::string_view a_nodeId);
	// Sorts the view box back into the storages; what matches nothing goes to the sorting chest
	Moved EmptyViewBox();

	// a_request: query, and optionally enchanted, tempered and stolen flags, a category id and a sort
	[[nodiscard]] nlohmann::json Search(const nlohmann::json& a_request);
	// Takes every item a search request finds, not just those shown
	Moved TakeAll(const nlohmann::json& a_request);
}
