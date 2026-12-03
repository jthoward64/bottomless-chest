// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "core/Rules.h"
#include "core/SaveState.h"

namespace BC
{
	using SortPrompt = Core::SortPrompt;
	using State = Core::SaveState;

	[[nodiscard]] State& GetState();

	// The tree compiled against loaded data; rebuilt after SetTree or a load
	[[nodiscard]] const Core::CompiledTree& Compiled();
	// Compiled(), recompiled first if the tree reads form lists that may have changed
	[[nodiscard]] const Core::CompiledTree& CompiledFresh();
	void                                    SetTree(Core::Tree a_tree);
	void                                    InvalidateCompiled();

	// Applies the default preset to a save that has no tree yet; true when storages already existed,
	// which then need reconciling with the new tree
	[[nodiscard]] bool EnsureTree();

	namespace Serialization
	{
		void Install();
	}

	// Data shipped on disk and loaded once at kDataLoaded
	namespace Library
	{
		struct SafeList
		{
			std::vector<std::string> cells;
			std::vector<std::string> locations;
		};

		void Load();

		[[nodiscard]] const std::vector<Core::Preset>& Presets();
		[[nodiscard]] const Core::Preset*              FindPreset(std::string_view a_id);
		[[nodiscard]] const Core::Preset*              DefaultPreset();

		struct ExportInfo
		{
			std::string id;  // file name without .json
			std::string name;
		};

		// Saved category exports, by name
		[[nodiscard]] std::vector<ExportInfo>   Exports();
		// false if the file exists and a_overwrite is not set; throws on a bad name or a failed write
		bool                                    WriteExport(const Core::Tree& a_tree, std::string_view a_name, bool a_overwrite);
		[[nodiscard]] std::optional<Core::Preset> ReadExport(std::string_view a_id);
		// InventoryInjector's labels as categories, one group per item type; offered as suggestions
		[[nodiscard]] const Core::Tree&                ImportedCategories();
		[[nodiscard]] const SafeList&                  SafeCells();
		[[nodiscard]] const nlohmann::json&            Strings();
		[[nodiscard]] std::string                      Str(std::string_view a_key);
	}
}
