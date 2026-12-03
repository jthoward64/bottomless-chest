// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Forms.h"

#include "core/FormRef.h"

namespace BC::Forms
{
	namespace
	{
		Loaded loaded;
	}

	const Loaded& Get()
	{
		return loaded;
	}

	bool Load()
	{
		auto dh = RE::TESDataHandler::GetSingleton();
		loaded.anchor = dh->LookupForm<RE::TESObjectREFR>(kAnchorRef, kPlugin);
		loaded.storage = dh->LookupForm<RE::TESObjectCONT>(kStorage, kPlugin);
		loaded.chest = dh->LookupForm<RE::TESObjectACTI>(kChest, kPlugin);
		loaded.chestItem = dh->LookupForm<RE::TESObjectMISC>(kChestItem, kPlugin);
		loaded.depositSpell = dh->LookupForm<RE::SpellItem>(kDepositSpell, kPlugin);
		loaded.depositTome = dh->LookupForm<RE::TESObjectBOOK>(kDepositTome, kPlugin);
		loaded.playerHouse = dh->LookupForm<RE::BGSKeyword>(kLocTypePlayerHouse, "Skyrim.esm"sv);
		loaded.hold = dh->LookupForm<RE::BGSKeyword>(kLocTypeHold, "Skyrim.esm"sv);
		loaded.playerFaction = dh->LookupForm<RE::TESFaction>(kPlayerFaction, "Skyrim.esm"sv);
		if (!loaded.Valid()) {
			SKSE::log::error("{} is missing or incomplete", kPlugin);
			return false;
		}
		return true;
	}

	std::string Hex(std::uint32_t a_id)
	{
		return Core::FormatFormRef({}, a_id);
	}

	std::string PluginOf(const RE::TESForm* a_form)
	{
		const auto file = a_form ? a_form->GetFile(0) : nullptr;
		return file ? std::string(file->GetFilename()) : std::string{};
	}

	std::uint32_t LocalID(const RE::TESForm* a_form)
	{
		return a_form ? Core::LocalId(a_form->GetFormID()) : 0;
	}

	std::string ToRef(const RE::TESForm* a_form)
	{
		if (!a_form) {
			return {};
		}
		const auto plugin = PluginOf(a_form);
		if (plugin.empty() || a_form->IsDynamicForm()) {
			return Hex(a_form->GetFormID());
		}
		return Core::FormatFormRef(plugin, LocalID(a_form));
	}

	RE::TESForm* FromRef(std::string_view a_ref)
	{
		const auto ref = Core::ParseFormRef(a_ref);
		if (!ref) {
			return nullptr;
		}
		if (ref->plugin.empty()) {
			return RE::TESForm::LookupByID(ref->id);
		}
		return RE::TESDataHandler::GetSingleton()->LookupForm(ref->id, ref->plugin);
	}
}
