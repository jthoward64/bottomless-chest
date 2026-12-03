// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/Placement.h"

#include <algorithm>

namespace BC::Core
{
	Placement PlacementFromIni(std::int32_t a_value)
	{
		return static_cast<Placement>(std::clamp(a_value, static_cast<std::int32_t>(Placement::kOwned), static_cast<std::int32_t>(Placement::kAnywhere)));
	}

	bool MayPlace(Placement a_level, const PlaceFacts& a_facts)
	{
		switch (a_level) {
		case Placement::kAnywhere:
			return true;
		case Placement::kSafe:
			return a_facts.owned || a_facts.gameSafe;
		case Placement::kOwned:
			break;
		}
		return a_facts.owned;
	}

	bool AtChestLimit(std::size_t a_placed, std::int32_t a_max)
	{
		return a_max > 0 && a_placed >= static_cast<std::size_t>(a_max);
	}
}
