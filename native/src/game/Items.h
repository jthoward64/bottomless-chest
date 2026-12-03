// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Rules.h"

namespace BC::Items
{
	// One stack within a container; xList is null for the instances without extra data
	struct Instance
	{
		RE::TESBoundObject* object{ nullptr };
		RE::ExtraDataList*  xList{ nullptr };
		std::int32_t        count{ 0 };
	};

	// Borrowed pointers into the container's inventory; invalid once it changes
	[[nodiscard]] std::vector<Instance> Instances(RE::TESObjectREFR* a_ref);
	[[nodiscard]] std::int32_t           CountOf(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_object);

	// Holds the strings and keyword list an ItemFacts points into
	struct Facts
	{
		Core::ItemFacts facts;
		std::string     name;
		std::string     plugin;

		void Fill(RE::TESBoundObject* a_object, RE::ExtraDataList* a_xList);
	};

	[[nodiscard]] std::span<const std::uint32_t> KeywordsOf(RE::TESBoundObject* a_object);

	// Quest items, worn items and favourited weapons or armour, which auto-store never touches
	[[nodiscard]] bool IsProtected(const Instance& a_instance);
	[[nodiscard]] bool IsEquippable(const RE::TESBoundObject* a_object);
	// The chest item and hidden or nameless forms such as script tokens
	[[nodiscard]] bool IsExcludedFromAutoStore(RE::TESBoundObject* a_object);

	[[nodiscard]] Core::Resolver MakeResolver();
	void                          ClearCaches();

	[[nodiscard]] std::string DisplayName(RE::TESBoundObject* a_object, RE::ExtraDataList* a_xList);
}
