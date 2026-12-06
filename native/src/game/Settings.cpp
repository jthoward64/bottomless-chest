// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Settings.h"

#include <REX/REX.h>

namespace BC::Settings
{
	namespace
	{
		REX::TIniSetting<std::int32_t> maxChests{ "Chest", "iMaxChests", 0 };
		REX::TIniSetting<bool>         spellOpensFullWindow{ "Chest", "bSpellOpensFullWindow", false };
		REX::TIniSetting<bool>         combatLock{ "Balance", "bCombatLock", true };
		REX::TIniSetting<std::int32_t> placement{ "Balance", "iPlacement", 0 };
		REX::TIniSetting<std::int32_t> craftingReach{ "Balance", "iCraftingReach", 1 };
		REX::TIniSetting<std::string>  chestModelPath{ "Chest", "sChestModel", "" };
	}

	void Load()
	{
		const auto store = REX::FIniSettingStore::GetSingleton();
		store->Init("Data/SKSE/Plugins/BottomlessChest.ini", "Data/SKSE/Plugins/BottomlessChest_custom.ini");
		store->Load();
		SKSE::log::info("settings: iMaxChests={} bSpellOpensFullWindow={} bCombatLock={} iPlacement={} iCraftingReach={} sChestModel={}", maxChests.GetValue(),
			spellOpensFullWindow.GetValue(), combatLock.GetValue(), placement.GetValue(), craftingReach.GetValue(), chestModelPath.GetValue());
	}

	Core::Placement Placement()
	{
		return Core::PlacementFromIni(placement.GetValue());
	}

	Core::CraftingReach CraftingReach()
	{
		return Core::CraftingReachFromIni(craftingReach.GetValue());
	}

	std::int32_t MaxChests()
	{
		return maxChests.GetValue();
	}

	bool SpellOpensFullWindow()
	{
		return spellOpensFullWindow.GetValue();
	}

	bool CombatLock()
	{
		return combatLock.GetValue();
	}

	std::string ChestModelPath()
	{
		return chestModelPath.GetValue();
	}
}
