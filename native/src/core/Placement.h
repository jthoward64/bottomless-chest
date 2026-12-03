// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstddef>
#include <cstdint>

namespace BC::Core
{
	// each level allows everything the one before does
	enum class Placement : std::int32_t
	{
		kOwned = 0,     // player-owned places, player homes, the allow list and mods' lists
		kSafe = 1,      // also cleared locations and places that never reset
		kAnywhere = 2,
	};

	// out-of-range values clamp to the nearest level
	[[nodiscard]] Placement PlacementFromIni(std::int32_t a_value);

	struct PlaceFacts
	{
		bool owned{ false };     // the cell or the location qualifies at kOwned
		bool gameSafe{ false };  // the cell or the location qualifies at kSafe
	};

	[[nodiscard]] bool MayPlace(Placement a_level, const PlaceFacts& a_facts);

	// a_max of 0 or less is no limit
	[[nodiscard]] bool AtChestLimit(std::size_t a_placed, std::int32_t a_max);
}
