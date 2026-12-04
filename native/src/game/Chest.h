// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Placement.h"

namespace BC::Chest
{
	// The dropped chest item became a world ref; swap it for the placed chest or hand it back
	void OnDropped(RE::ObjectRefHandle a_dropped);

	void PackUp(RE::TESObjectREFR* a_chest);

	[[nodiscard]] bool IsPlaced(const RE::TESObjectREFR* a_ref);
	// opens or closes a placed chest's lid; anything else is left alone
	void SetLid(RE::TESObjectREFR* a_ref, bool a_open);
	// a placed chest sharing a_ref's cell or location
	[[nodiscard]] RE::TESObjectREFR* With(const RE::TESObjectREFR* a_ref);
	// whether any placed chest shares a_ref's cell, and whether any shares its location
	[[nodiscard]] Core::ChestNearby  Nearby(const RE::TESObjectREFR* a_ref);
	// whether iPlacement lets the chest go where the player stands: the cell or the location is the player's,
	// listed by a mod or on the allow list, or at kSafe the game treats it as safe
	[[nodiscard]] bool               IsSafeHere();

	struct Model
	{
		std::string_view id;
		std::string_view path;  // under Meshes
		std::string      name;
		bool             reversed{ false };  // its front faces the other way from the first's
	};

	// the models a player can choose for every chest, the shipped one first
	[[nodiscard]] std::vector<Model> Models();
	// Gives the chest sChestModel's mesh, or else the chosen model's, and redraws placed chests that are loaded
	void ApplyModel();
}
