// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Placement.h"

// INI-only settings, read once at startup: SKSE/Plugins/BottomlessChest.ini, then BottomlessChest_custom.ini
namespace BC::Settings
{
	void Load();

	[[nodiscard]] Core::Placement     Placement();
	[[nodiscard]] Core::CraftingReach CraftingReach();
	[[nodiscard]] std::int32_t        MaxChests();  // 0 or less: no limit
	[[nodiscard]] bool                SpellOpensFullWindow();
	[[nodiscard]] bool                CombatLock();  // the spell and the store hotkeys refuse in combat
	[[nodiscard]] std::string         ChestModelPath();  // a mesh under Meshes overriding the chosen chest model; empty for none
}
