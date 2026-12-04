// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Chest.h"

#include "game/Forms.h"
#include "game/Settings.h"
#include "game/State.h"
#include "game/UI.h"

#include <chrono>
#include <numbers>
#include <thread>

namespace BC::Chest
{
	namespace
	{
		constexpr float kPlaceDistance = 90.0f;
		constexpr float kSearchRadius = 700.0f;
		constexpr int   kDropTries = 20;  // 50 ms apart

		bool Listed(const std::vector<std::string>& a_list, const RE::TESForm* a_form)
		{
			if (!a_form) {
				return false;
			}
			for (const auto& ref : a_list) {
				if (Forms::FromRef(ref) == a_form) {
					return true;
				}
			}
			return false;
		}

		bool OwnedByPlayer(RE::TESForm* a_owner)
		{
			if (!a_owner) {
				return false;
			}
			const auto player = RE::PlayerCharacter::GetSingleton();
			return a_owner == player->GetActorBase() || a_owner == Forms::Get().playerFaction;
		}

		bool LocationIsPlayers(RE::BGSLocation* a_location)
		{
			for (auto loc = a_location; loc; loc = loc->parentLoc) {
				if (Forms::Get().playerHouse && loc->HasKeyword(Forms::Get().playerHouse)) {
					return true;
				}
			}
			return false;
		}

		bool NeverResets(RE::TESObjectCELL* a_cell)
		{
			auto&                  data = a_cell->GetRuntimeData();
			RE::BGSEncounterZone* zone = data.loadedData ? data.loadedData->encounterZone : a_cell->extraList.GetEncounterZone();
			if (!zone && a_cell->IsExteriorCell() && data.worldSpace) {
				zone = data.worldSpace->encounterZone;
			}
			return zone && zone->data.flags.all(RE::ENCOUNTER_ZONE_DATA::Flag::kNeverResets);
		}

		bool LocationIsCleared(RE::BGSLocation* a_location)
		{
			for (auto loc = a_location; loc; loc = loc->parentLoc) {
				if (loc->IsCleared()) {
					return true;
				}
			}
			return false;
		}

		void Remove(RE::TESObjectREFR* a_ref)
		{
			a_ref->Disable();
			a_ref->SetDelete(true);
		}

		// the chest item lying nearest the player, for a drop event that carried no reference
		RE::NiPointer<RE::TESObjectREFR> FindDroppedItem()
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto origin = player->GetPosition();
			RE::TESObjectREFR* best = nullptr;
			float              bestDistance = kSearchRadius;
			RE::TES::GetSingleton()->ForEachReferenceInRange(player, kSearchRadius, [&](RE::TESObjectREFR* a_ref) {
				if (a_ref && a_ref->GetBaseObject() == Forms::Get().chestItem && !a_ref->IsDisabled() && !a_ref->IsDeleted()) {
					if (const auto d = a_ref->GetPosition().GetDistance(origin); d <= bestDistance) {
						best = a_ref;
						bestDistance = d;
					}
				}
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return RE::NiPointer<RE::TESObjectREFR>(best);
		}

		// Marks the dropped chest item for deletion once its drop has finished and a_handle resolves; marked
		// during the drop, the item came back when its cell reloaded. a_hidden is the item hidden at the drop,
		// used if a_handle never resolves
		void DeleteWhenDropped(RE::ObjectRefHandle a_handle, RE::FormID a_hidden, int a_tries)
		{
			std::thread([=] {
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
				SKSE::GetTaskInterface()->AddTask([=] {
					auto ref = a_handle.get();
					if (!ref && a_tries > 1) {
						DeleteWhenDropped(a_handle, a_hidden, a_tries - 1);
						return;
					}
					if (!ref) {
						SKSE::log::warn("the dropped chest item's reference never resolved; deleting {:08X}, found near the player", a_hidden);
						ref = RE::NiPointer<RE::TESObjectREFR>(RE::TESForm::LookupByID<RE::TESObjectREFR>(a_hidden));
					}
					if (!ref) {
						return;
					}
					ref->Disable();
					ref->SetDelete(true);
					SKSE::log::info("deleted dropped chest item {:08X} after {} tries ({}the one hidden): disabled {}, deleted {}", ref->GetFormID(), kDropTries - a_tries + 1,
						ref->GetFormID() == a_hidden ? "" : "not ", ref->IsDisabled(), ref->IsDeleted());
				});
			}).detach();
		}

		void GiveChestItem()
		{
			RE::PlayerCharacter::GetSingleton()->AddObjectToContainer(Forms::Get().chestItem, nullptr, 1, nullptr);
		}

		RE::TESObjectREFR* Lookup(std::uint32_t a_id)
		{
			const auto ref = a_id ? RE::TESForm::LookupByID<RE::TESObjectREFR>(a_id) : nullptr;
			return ref && !ref->IsDeleted() ? ref : nullptr;
		}

		// a_ref's location, or null when it is a hold, which spans too much to count as the chest's place
		RE::BGSLocation* ChestPlace(const RE::TESObjectREFR* a_ref)
		{
			const auto location = a_ref->GetCurrentLocation();
			return location && Forms::Get().hold && location->HasKeyword(Forms::Get().hold) ? nullptr : location;
		}

		// oldest first; drops IDs that no longer name a chest
		std::vector<RE::TESObjectREFR*> Placed()
		{
			auto&                           ids = GetState().placedChests;
			std::vector<RE::TESObjectREFR*> out;
			std::erase_if(ids, [&](std::uint32_t a_id) {
				const auto ref = Lookup(a_id);
				if (ref) {
					out.push_back(ref);
				}
				return !ref;
			});
			return out;
		}

		std::string PlaceName(RE::TESObjectREFR* a_ref)
		{
			const auto cell = a_ref->GetParentCell();
			auto       location = a_ref->GetCurrentLocation();
			if (!location && cell) {
				location = cell->GetLocation();
			}
			if (location && location->GetName() && *location->GetName()) {
				return location->GetName();
			}
			return cell && cell->GetName() ? cell->GetName() : "";
		}

		// flat on the floor the player stands on, in front of them, turned to face them
		float HalfTurned(float a_angle, bool a_turn)
		{
			constexpr auto pi = std::numbers::pi_v<float>;
			return a_turn ? std::fmod(a_angle + pi, 2.0f * pi) : a_angle;
		}

		void PlaceHere()
		{
			const auto  player = RE::PlayerCharacter::GetSingleton();
			const float yaw = player->GetAngleZ();
			auto        pos = player->GetPosition();
			pos.x += kPlaceDistance * std::sin(yaw);
			pos.y += kPlaceDistance * std::cos(yaw);
			const RE::NiPoint3 rot{ 0.0f, 0.0f, HalfTurned(yaw, !GetState().chestsTurned) };
			const auto         placed = RE::TESDataHandler::GetSingleton()
			                        ->CreateReferenceAtLocation(Forms::Get().chest, pos, rot, player->GetParentCell(), player->GetWorldspace(), nullptr, nullptr, RE::ObjectRefHandle(), true, true)
			                        .get();
			if (!placed) {
				GiveChestItem();
				SKSE::log::error("could not place the chest");
				return;
			}
			GetState().placedChests.push_back(placed->GetFormID());
			SKSE::log::info("placed chest {:08X}", placed->GetFormID());
		}
	}

	bool IsPlaced(const RE::TESObjectREFR* a_ref)
	{
		return a_ref && std::ranges::contains(Placed(), a_ref);
	}

	void SetLid(RE::TESObjectREFR* a_ref, bool a_open)
	{
		using State = RE::BGSOpenCloseForm::OPEN_STATE;
		if (!IsPlaced(a_ref)) {
			return;
		}
		const auto state = RE::BGSOpenCloseForm::GetOpenState(a_ref);
		if ((state == State::kOpen || state == State::kOpening) != a_open) {
			RE::BGSOpenCloseForm::SetOpenState(a_ref, a_open, false);
		}
	}

	RE::TESObjectREFR* With(const RE::TESObjectREFR* a_ref)
	{
		if (!a_ref) {
			return nullptr;
		}
		const auto location = ChestPlace(a_ref);
		for (const auto chest : Placed()) {
			if (chest->GetParentCell() == a_ref->GetParentCell()) {
				return chest;
			}
			if (location && chest->GetCurrentLocation() == location) {
				return chest;
			}
		}
		return nullptr;
	}

	Core::ChestNearby Nearby(const RE::TESObjectREFR* a_ref)
	{
		Core::ChestNearby out;
		if (!a_ref) {
			return out;
		}
		const auto location = ChestPlace(a_ref);
		for (const auto chest : Placed()) {
			out.cell = out.cell || chest->GetParentCell() == a_ref->GetParentCell();
			out.location = out.location || (location && chest->GetCurrentLocation() == location);
		}
		return out;
	}

	std::vector<Model> Models()
	{
		return {
			{ "upper", R"(Clutter\Upperclass\UpperChest01.nif)", Library::Str("chestModelUpper") },
			{ "common", R"(Clutter\Containers\Chest01\Chest01.nif)", Library::Str("chestModelCommon") },
			{ "noble", R"(Furniture\Noble\NobleChest01.nif)", Library::Str("chestModelNoble"), true },
			{ "dwemer", R"(Clutter\Dwemer\DweChest01.nif)", Library::Str("chestModelDwemer") },
			{ "nordic", R"(Clutter\Ruins\Ruins_LargeChest.nif)", Library::Str("chestModelNordic"), true },
			{ "nordicSmall", R"(Clutter\Ruins\Ruins_SmallChest.nif)", Library::Str("chestModelNordicSmall") },
			{ "snowElf", R"(DLC01\Clutter\DLC01SnowElfChest.nif)", Library::Str("chestModelSnowElf") },
			{ "ayleid", R"(CreationClub\_shared\Dungeons\AyleidRuins\Interior\ARChest01.nif)", Library::Str("chestModelAyleid") },
			{ "soulCairn", R"(DLC01\SoulCairn\SC_Chest01.nif)", Library::Str("chestModelSoulCairn") },
			{ "strongbox", R"(Clutter\Common\Strongbox01.nif)", Library::Str("chestModelStrongbox") },
		};
	}

	void ApplyModel()
	{
		const auto chest = Forms::Get().chest;
		if (!chest) {
			return;
		}
		auto path = Settings::ChestModelPath();
		bool reversed = false;
		if (path.empty()) {
			const auto models = Models();
			const auto it = std::ranges::find(models, std::string_view(GetState().chestModel), &Model::id);
			const auto& model = it != models.end() ? *it : models.front();
			path = model.path;
			reversed = model.reversed;
		}
		const auto current = chest->GetModel();
		const bool remodel = !current || _stricmp(current, path.c_str()) != 0;
		const bool turn = GetState().chestsTurned != reversed;
		if (!remodel && !turn) {
			return;
		}
		if (remodel) {
			chest->SetModel(path.c_str());
		}
		GetState().chestsTurned = reversed;
		std::size_t redrawn = 0;
		const auto  placed = Placed();
		for (const auto ref : placed) {
			if (turn) {
				auto angle = ref->GetAngle();
				angle.z = HalfTurned(angle.z, true);
				ref->SetAngle(angle);
			}
			if (remodel && ref->Is3DLoaded()) {
				ref->Disable();
				ref->Enable(false);
				++redrawn;
			}
		}
		SKSE::log::info("chest model {}; redrew {} placed chests; turned {}", path, redrawn, turn ? placed.size() : 0);
	}

	bool IsSafeHere()
	{
		const auto  player = RE::PlayerCharacter::GetSingleton();
		const auto  cell = player->GetParentCell();
		const auto  location = player->GetCurrentLocation();
		const auto& state = GetState();
		const auto& lib = Library::SafeCells();
		const bool  cellOwned = cell && (OwnedByPlayer(cell->GetOwner()) || Listed(lib.cells, cell) || Listed(state.allowCells, cell));
		const bool  locationOwned = location && (LocationIsPlayers(location) || Listed(lib.locations, location) || Listed(state.allowLocations, location));
		const bool  gameSafe = (cell && NeverResets(cell)) || (location && LocationIsCleared(location));
		return Core::MayPlace(Settings::Placement(), { .owned = cellOwned || locationOwned, .gameSafe = gameSafe });
	}

	void OnDropped(RE::ObjectRefHandle a_dropped)
	{
		auto dropped = a_dropped.get();
		if (!dropped) {
			SKSE::log::warn("the dropped chest item's reference is not valid; looking for it near the player");
			dropped = FindDroppedItem();
		}
		if (!dropped) {
			SKSE::log::error("could not find the dropped chest item; it stays where it fell");
			return;
		}
		SKSE::log::info("replacing dropped chest item {:08X}", dropped->GetFormID());
		dropped->Disable();
		DeleteWhenDropped(a_dropped, dropped->GetFormID(), kDropTries);

		if (!IsSafeHere()) {
			GiveChestItem();
			const auto text = Settings::Placement() == Core::Placement::kOwned ? Library::Str("notifyUnsafePlace") : Library::Str("notifyUnsafePlaceGameSafe");
			RE::SendHUDMessage::ShowHUDMessage(text.c_str());
			return;
		}

		const auto placed = Placed();
		if (!Core::AtChestLimit(placed.size(), Settings::MaxChests())) {
			PlaceHere();
			return;
		}
		const auto oldest = placed.front();
		auto       text = Library::Str("confirmMoveChest");
		if (const auto pos = text.find("{place}"); pos != std::string::npos) {
			text.replace(pos, 7, PlaceName(oldest));
		}
		UI::Confirm(text, [id = oldest->GetFormID()](bool a_yes) {
			if (!a_yes) {
				GiveChestItem();
				return;
			}
			if (const auto old = Lookup(id)) {
				PackUp(old);
				RE::SendHUDMessage::ShowHUDMessage(Library::Str("notifyOldChestReturned").c_str());
			} else if (Core::AtChestLimit(Placed().size(), Settings::MaxChests())) {
				GiveChestItem();
				return;
			}
			PlaceHere();
		});
	}

	void PackUp(RE::TESObjectREFR* a_chest)
	{
		if (!a_chest) {
			return;
		}
		std::erase(GetState().placedChests, a_chest->GetFormID());
		Remove(a_chest);
		GiveChestItem();
	}
}
