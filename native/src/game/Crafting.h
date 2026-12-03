// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace BC::Crafting
{
	// The player sat at a crafting station: brings the crafting storages to the player, disabled and
	// player-owned, when the station shares the placed chest's cell or location
	void OnStationEntered(RE::TESObjectREFR* a_station);

	// Every storage outside the hidden cell goes back there, enabled
	void ReturnAll();
}
