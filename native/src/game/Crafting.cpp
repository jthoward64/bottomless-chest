// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Crafting.h"

#include "game/Chest.h"
#include "game/Forms.h"
#include "game/Settings.h"
#include "game/State.h"
#include "game/Storage.h"

namespace BC::Crafting
{
	namespace
	{
		bool IsCraftingStation(RE::TESObjectREFR* a_ref)
		{
			const auto base = a_ref ? a_ref->GetBaseObject() : nullptr;
			const auto furniture = base ? base->As<RE::TESFurniture>() : nullptr;
			return furniture && furniture->workBenchData.benchType != RE::TESFurniture::WorkBenchData::BenchType::kNone;
		}
	}

	void OnStationEntered(RE::TESObjectREFR* a_station)
	{
		if (!IsCraftingStation(a_station) || !Core::StationReached(Settings::CraftingReach(), Chest::Nearby(a_station))) {
			return;
		}
		const auto player = RE::PlayerCharacter::GetSingleton();
		std::size_t brought = 0;
		for (const auto& id : Core::CraftingStorageIds(GetState().tree)) {
			const auto ref = Storage::Get(id, false);
			if (!ref) {
				continue;
			}
			ref->SetOwner(player->GetActorBase());
			ref->Disable();
			ref->MoveTo(player);
			const bool here = ref->GetParentCell() == player->GetParentCell();
			SKSE::log::info("crafting: storage {:08X} ({}) {}", ref->GetFormID(), id, here ? "is beside the player" : "did not reach the player's cell");
			brought += here ? 1 : 0;
		}
		SKSE::log::info("crafting: {} storages at {:08X}", brought, a_station->GetFormID());
	}

	void ReturnAll()
	{
		const auto anchor = Forms::Get().anchor;
		if (!anchor) {
			return;
		}
		for (const auto& [id, formID] : GetState().storages) {
			const auto ref = RE::TESForm::LookupByID<RE::TESObjectREFR>(formID);
			if (!ref || ref->IsDeleted()) {
				continue;
			}
			if (ref->GetParentCell() == anchor->GetParentCell()) {
				if (ref->IsDisabled()) {
					ref->Enable(false);
				}
				continue;
			}
			ref->MoveTo(anchor);
			ref->Enable(false);
			SKSE::log::info("crafting: storage {:08X} ({}) returned", formID, id);
		}
	}
}
