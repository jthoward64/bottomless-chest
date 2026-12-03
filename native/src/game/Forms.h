// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace BC::Forms
{
	inline constexpr auto kPlugin = "BottomlessChest.esp"sv;

	// local form IDs in BottomlessChest.esp
	inline constexpr RE::FormID kAnchorRef = 0x801;
	inline constexpr RE::FormID kStorage = 0x802;
	inline constexpr RE::FormID kChest = 0x803;
	inline constexpr RE::FormID kChestItem = 0x804;
	inline constexpr RE::FormID kDepositSpell = 0x807;
	inline constexpr RE::FormID kDepositTome = 0x808;

	// Skyrim.esm
	inline constexpr RE::FormID kFarengarMerchantChest = 0x0A298A;
	inline constexpr RE::FormID kPlayerFaction = 0x000DB1;
	inline constexpr RE::FormID kLocTypePlayerHouse = 0x0FC1A3;
	inline constexpr RE::FormID kLocTypeHold = 0x016771;

	struct Loaded
	{
		RE::TESObjectREFR*  anchor{ nullptr };
		RE::TESObjectCONT*  storage{ nullptr };
		RE::TESObjectACTI*  chest{ nullptr };
		RE::TESObjectMISC*  chestItem{ nullptr };
		RE::SpellItem*      depositSpell{ nullptr };
		RE::TESObjectBOOK*  depositTome{ nullptr };
		RE::BGSKeyword*     playerHouse{ nullptr };
		RE::BGSKeyword*     hold{ nullptr };
		RE::TESFaction*     playerFaction{ nullptr };

		[[nodiscard]] bool Valid() const
		{
			return anchor && storage && chest && chestItem && depositSpell && depositTome;
		}
	};

	// Resolved once at kDataLoaded
	[[nodiscard]] const Loaded& Get();
	bool                        Load();

	// "Plugin.esp|0x123" for forms from a file, "0xFF000123" for runtime forms
	[[nodiscard]] std::string    ToRef(const RE::TESForm* a_form);
	[[nodiscard]] RE::TESForm*   FromRef(std::string_view a_ref);
	[[nodiscard]] std::string    PluginOf(const RE::TESForm* a_form);
	[[nodiscard]] std::uint32_t  LocalID(const RE::TESForm* a_form);
	[[nodiscard]] std::string    Hex(std::uint32_t a_id);
}
