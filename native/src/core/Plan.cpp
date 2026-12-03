// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/Plan.h"

#include <algorithm>
#include <map>
#include <unordered_set>

namespace BC::Core
{
	bool IsEquippable(ItemKind a_kind) noexcept
	{
		switch (a_kind) {
		case ItemKind::kWeapon:
		case ItemKind::kArmor:
		case ItemKind::kAmmo:
		case ItemKind::kLight:
			return true;
		default:
			return false;
		}
	}

	std::vector<Move> PlanStore(std::span<const StoreStack> a_stacks, bool a_quick,
		const std::function<std::int32_t(std::uint32_t)>& a_keepOf,
		const std::function<RouteResult(std::size_t)>&    a_route)
	{
		// a null-list removal may pick any copy, so an equippable item with a protected copy keeps all of them
		std::unordered_set<std::uint32_t>        guarded;
		std::map<std::uint32_t, std::int32_t>    totals;
		for (const auto& s : a_stacks) {
			totals[s.object] += s.count;
			if (s.isProtected && s.equippable) {
				guarded.insert(s.object);
			}
		}

		struct Candidate
		{
			std::size_t index;
			const Node* storage;
		};
		std::map<std::uint32_t, std::vector<Candidate>> byObject;
		for (std::size_t i = 0; i < a_stacks.size(); ++i) {
			const auto& s = a_stacks[i];
			if (s.count <= 0 || s.excluded || s.isProtected || (!s.hasExtra && guarded.contains(s.object))) {
				continue;
			}
			const auto route = a_route(i);
			if (!route.storageNode || (a_quick && !route.quickStore)) {
				continue;
			}
			byObject[s.object].push_back({ i, route.storageNode });
		}

		std::vector<Move> out;
		for (auto& [object, candidates] : byObject) {
			std::int32_t keep = std::max(0, a_keepOf ? a_keepOf(object) : 0);
			// kept units come from the plain stack first, so tempered and enchanted copies get stored
			std::ranges::stable_partition(candidates, [&](const Candidate& c) { return !a_stacks[c.index].hasExtra; });
			if (keep > 0) {
				std::int32_t eligible = 0;
				for (const auto& c : candidates) {
					eligible += a_stacks[c.index].count;
				}
				keep = std::max(0, keep - (totals[object] - eligible));
			}
			for (const auto& c : candidates) {
				const auto count = a_stacks[c.index].count;
				const auto kept = std::min(keep, count);
				keep -= kept;
				if (count - kept > 0) {
					out.push_back({ c.index, count - kept, c.storage });
				}
			}
		}
		return out;
	}

	std::vector<Move> PlanTake(std::span<const Stack> a_stacks, std::uint32_t a_object, std::int32_t a_count)
	{
		std::vector<std::size_t> order;
		for (std::size_t i = 0; i < a_stacks.size(); ++i) {
			if (a_stacks[i].object == a_object && a_stacks[i].count > 0) {
				order.push_back(i);
			}
		}
		std::ranges::stable_partition(order, [&](std::size_t i) { return !a_stacks[i].hasExtra; });
		std::vector<Move> out;
		std::int32_t      left = a_count;
		for (const auto i : order) {
			if (left <= 0) {
				break;
			}
			const auto n = std::min(left, a_stacks[i].count);
			out.push_back({ i, n, nullptr });
			left -= n;
		}
		return out;
	}

	std::vector<RestockMove> PlanRestock(std::span<const Want> a_wants, std::span<const std::vector<Stack>> a_containers)
	{
		std::vector<RestockMove> out;
		for (const auto& want : a_wants) {
			std::int32_t left = want.count;
			for (std::size_t c = 0; c < a_containers.size() && left > 0; ++c) {
				for (const auto& m : PlanTake(a_containers[c], want.object, left)) {
					out.push_back({ c, m.stack, m.count });
					left -= m.count;
				}
			}
		}
		return out;
	}

	std::vector<std::string> StoragesToRetire(const Tree& a_tree, std::span<const std::string> a_existing)
	{
		const auto               owned = StorageNodeIds(a_tree);
		std::vector<std::string> out;
		for (const auto& id : a_existing) {
			if (std::ranges::find(owned, id) == owned.end()) {
				out.push_back(id);
			}
		}
		return out;
	}
}
