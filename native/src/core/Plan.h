// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Rules.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <vector>

namespace BC::Core
{
	// Weapons, armour, ammo and torches
	[[nodiscard]] bool IsEquippable(ItemKind a_kind) noexcept;

	// One stack in a container; stacks sharing an object are copies of the same base form
	struct Stack
	{
		std::uint32_t object{ 0 };
		bool          hasExtra{ false };  // carries an extra data list, such as worn, tempered or renamed
		std::int32_t  count{ 0 };
	};

	struct StoreStack : Stack
	{
		bool excluded{ false };     // gold, the chest item, non-playable or nameless
		bool isProtected{ false };  // worn, a quest item, or a favourited weapon or armour
		bool equippable{ false };
	};

	struct Move
	{
		std::size_t  stack{ 0 };  // index into the planned span
		std::int32_t count{ 0 };
		const Node*  storage{ nullptr };
	};

	// Store all, or quick store; a_route is called only for stacks allowed to move, a_keepOf per object
	[[nodiscard]] std::vector<Move> PlanStore(std::span<const StoreStack> a_stacks, bool a_quick,
		const std::function<std::int32_t(std::uint32_t)>& a_keepOf,
		const std::function<RouteResult(std::size_t)>&    a_route);

	// Up to a_count of a_object, plain stacks before extra-data ones
	[[nodiscard]] std::vector<Move> PlanTake(std::span<const Stack> a_stacks, std::uint32_t a_object, std::int32_t a_count);

	struct Want
	{
		std::uint32_t object{ 0 };
		std::int32_t  count{ 0 };  // how many more the player should carry
	};

	struct RestockMove
	{
		std::size_t  container{ 0 };  // index into the containers span
		std::size_t  stack{ 0 };      // index into that container's stacks
		std::int32_t count{ 0 };
	};

	// Takes each wanted object from the containers in order, plain stacks first, until it is met or they run out
	[[nodiscard]] std::vector<RestockMove> PlanRestock(std::span<const Want> a_wants, std::span<const std::vector<Stack>> a_containers);

	// Ids in a_existing that no node of a_tree owns a storage for any more, in a_existing's order
	[[nodiscard]] std::vector<std::string> StoragesToRetire(const Tree& a_tree, std::span<const std::string> a_existing);
}
