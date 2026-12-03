// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/State.h"

#include "core/Json.h"
#include "game/Items.h"

#include <filesystem>
#include <fstream>
#include <sstream>

namespace BC
{
	using json = nlohmann::json;

	namespace
	{
		State                               state;
		std::unique_ptr<Core::CompiledTree> compiled;

		constexpr std::uint32_t kSerializationID = 'BCHS';
		constexpr std::uint32_t kRecordState = 'STAT';
		constexpr std::uint32_t kRecordVersion = 1;
	}

	State& GetState()
	{
		return state;
	}

	const Core::CompiledTree& Compiled()
	{
		if (!compiled) {
			compiled = std::make_unique<Core::CompiledTree>(state.tree, Items::MakeResolver());
		}
		return *compiled;
	}

	const Core::CompiledTree& CompiledFresh()
	{
		if (compiled && compiled->UsesLists()) {
			compiled.reset();
		}
		return Compiled();
	}

	void SetTree(Core::Tree a_tree)
	{
		state.tree = std::move(a_tree);
		InvalidateCompiled();
	}

	void InvalidateCompiled()
	{
		compiled.reset();
	}

	bool EnsureTree()
	{
		if (!state.tree.nodes.empty()) {
			return false;
		}
		const auto preset = Library::DefaultPreset();
		if (!preset) {
			return false;
		}
		SKSE::log::info("applying default preset {}", preset->id);
		SetTree(preset->tree);
		return !state.storages.empty();
	}

	namespace Serialization
	{
		namespace
		{
			void OnSave(SKSE::SerializationInterface* a_intfc)
			{
				const auto text = ToJson(state).dump();
				if (!a_intfc->WriteRecord(kRecordState, kRecordVersion, text.data(), static_cast<std::uint32_t>(text.size()))) {
					SKSE::log::error("could not write state to the co-save");
				}
			}

			void OnLoad(SKSE::SerializationInterface* a_intfc)
			{
				std::uint32_t type = 0;
				std::uint32_t version = 0;
				std::uint32_t length = 0;
				while (a_intfc->GetNextRecordInfo(type, version, length)) {
					if (type != kRecordState) {
						continue;
					}
					std::string text(length, '\0');
					a_intfc->ReadRecordData(text.data(), length);
					json data;
					try {
						data = json::parse(text);
					} catch (const std::exception& e) {
						SKSE::log::error("discarding unreadable co-save state: {}", e.what());
						state = {};
						continue;
					}
					for (const auto& problem : Core::FromJson(data, state)) {
						SKSE::log::error("co-save state: {}", problem);
						if (problem.starts_with("tree:")) {
							SKSE::log::error("the saved categories are replaced by the default preset; they were: {}", data.at("tree").dump());
						}
					}
				}
				Core::RemapRefs(state, [&](std::uint32_t a_id) {
					RE::FormID out = 0;
					return a_intfc->ResolveFormID(a_id, out) ? out : 0;
				});
				InvalidateCompiled();
				Items::ClearCaches();
				SKSE::log::info("loaded {} storages", state.storages.size());
			}

			void OnRevert(SKSE::SerializationInterface*)
			{
				state = {};
				InvalidateCompiled();
				Items::ClearCaches();
			}
		}

		void Install()
		{
			const auto intfc = SKSE::GetSerializationInterface();
			intfc->SetUniqueID(kSerializationID);
			intfc->SetSaveCallback(OnSave);
			intfc->SetLoadCallback(OnLoad);
			intfc->SetRevertCallback(OnRevert);
		}
	}

	namespace Library
	{
		namespace
		{
			namespace fs = std::filesystem;

			const fs::path kRoot{ "Data/SKSE/Plugins/BottomlessChest" };

			std::vector<Core::Preset> presets;
			Core::Tree                importedCategories;
			SafeList                  safeCells;
			json                      strings = json::object();

			std::optional<json> ReadJson(const fs::path& a_path)
			{
				std::ifstream in(a_path, std::ios::binary);
				if (!in) {
					return std::nullopt;
				}
				std::stringstream buf;
				buf << in.rdbuf();
				try {
					return Core::ParseLenient(buf.str());
				} catch (const std::exception& e) {
					SKSE::log::warn("{}: {}", a_path.string(), e.what());
					return std::nullopt;
				}
			}

			std::vector<fs::path> JsonFiles(const fs::path& a_dir)
			{
				std::vector<fs::path> out;
				std::error_code       ec;
				for (const auto& e : fs::directory_iterator(a_dir, ec)) {
					if (e.is_regular_file() && Core::ToLower(e.path().extension().string()) == ".json") {
						out.push_back(e.path());
					}
				}
				std::ranges::sort(out);
				return out;
			}

			bool PluginsLoaded(const std::vector<std::string>& a_plugins)
			{
				const auto dh = RE::TESDataHandler::GetSingleton();
				return std::ranges::all_of(a_plugins, [&](const std::string& p) { return dh->LookupModByName(p) != nullptr; });
			}

			std::unordered_map<std::string, std::string> LoadTranslations()
			{
				std::unordered_map<std::string, std::string> out;
				std::error_code                              ec;
				for (const auto& e : fs::directory_iterator("Data/Interface/Translations", ec)) {
					if (!e.is_regular_file() || !Core::ToLower(e.path().filename().string()).ends_with("_english.txt")) {
						continue;
					}
					std::ifstream     in(e.path(), std::ios::binary);
					std::stringstream buf;
					buf << in.rdbuf();
					out.merge(Core::ParseTranslations(Core::Utf16LeToUtf8(buf.str())));
				}
				return out;
			}

			// the files InventoryInjector reads: one per active plugin, named after it, in load order
			std::vector<std::string> InventoryInjectorFiles()
			{
				std::vector<std::string> out;
				for (const auto file : RE::TESDataHandler::GetSingleton()->files) {
					if (!file || file->recordFlags.none(RE::TESFile::RecordFlag::kChecked)) {
						continue;
					}
					out.push_back((fs::path("SKSE/Plugins/InventoryInjector") / fs::path(file->fileName).replace_extension("json")).string());
				}
				return out;
			}

			void LoadPresets()
			{
				presets.clear();
				for (const auto& path : JsonFiles(kRoot / "presets")) {
					const auto data = ReadJson(path);
					if (!data) {
						continue;
					}
					try {
						auto preset = Core::ParsePreset(*data);
						if (!PluginsLoaded(preset.requiredPlugins)) {
							SKSE::log::info("preset {} skipped, a required plugin is not loaded", preset.id);
							continue;
						}
						presets.push_back(std::move(preset));
					} catch (const std::exception& e) {
						SKSE::log::warn("{}: {}", path.string(), e.what());
					}
				}

				std::vector<Core::ImportedRule> rules;
				for (const auto& path : InventoryInjectorFiles()) {
					RE::BSResourceNiBinaryStream stream{ path };
					if (!stream.good() || !stream.stream) {
						continue;
					}
					std::string text(stream.stream->totalSize, '\0');
					if (!stream.read(text.data(), static_cast<std::uint32_t>(text.size()))) {
						SKSE::log::warn("{}: could not be read", path);
						continue;
					}
					try {
						const auto data = Core::ParseLenient(text, Core::Trailing::kIgnore);
						if (data.is_object() && data.contains("rules")) {
							std::ranges::move(Core::ImportInventoryInjector(data), std::back_inserter(rules));
						}
					} catch (const std::exception& e) {
						SKSE::log::warn("{}: {}", path, e.what());
					}
				}
				importedCategories = {};
				if (!rules.empty()) {
					const auto translations = LoadTranslations();
					importedCategories = Core::BuildImportedTree(
						rules,
						[](std::optional<Core::ItemKind> a_kind) {
							return a_kind ? Str(std::string("type") + std::string(Core::ToString(*a_kind))) : Str("groupOther");
						},
						[&](std::string_view a_key) -> std::optional<std::string> {
							const auto it = translations.find(std::string(a_key));
							return it == translations.end() ? std::nullopt : std::optional<std::string>(it->second);
						});
					SKSE::log::info("imported {} InventoryInjector rules as suggestions", rules.size());
				}
				SKSE::log::info("{} presets available", presets.size());
			}

			void LoadSafeCells()
			{
				safeCells = {};
				for (const auto& path : JsonFiles(kRoot / "safe-cells")) {
					if (const auto data = ReadJson(path)) {
						for (const auto& c : data->value("cells", json::array())) {
							safeCells.cells.push_back(c.get<std::string>());
						}
						for (const auto& l : data->value("locations", json::array())) {
							safeCells.locations.push_back(l.get<std::string>());
						}
					}
				}
			}
		}

		void Load()
		{
			if (const auto data = ReadJson(kRoot / "strings" / "en.json"); data && data->is_object()) {
				strings = *data;
			} else {
				SKSE::log::error("strings/en.json is missing");
			}
			LoadPresets();
			LoadSafeCells();
		}

		const std::vector<Core::Preset>& Presets()
		{
			return presets;
		}

		const Core::Preset* FindPreset(std::string_view a_id)
		{
			const auto it = std::ranges::find(presets, a_id, &Core::Preset::id);
			return it == presets.end() ? nullptr : &*it;
		}

		std::vector<ExportInfo> Exports()
		{
			std::vector<ExportInfo> out;
			for (const auto& path : JsonFiles(kRoot / "exports")) {
				const auto data = ReadJson(path);
				const auto id = path.stem().string();
				out.push_back({ id, data && data->is_object() ? data->value("name", id) : id });
			}
			std::ranges::sort(out, [](const ExportInfo& a, const ExportInfo& b) { return Core::ToLower(a.name) < Core::ToLower(b.name); });
			return out;
		}

		bool WriteExport(const Core::Tree& a_tree, std::string_view a_name, bool a_overwrite)
		{
			const auto stem = Core::ExportFileStem(a_name);
			if (stem.empty()) {
				throw std::invalid_argument("the name needs a letter or digit");
			}
			const auto dir = kRoot / "exports";
			const auto path = dir / (stem + ".json");
			std::error_code ec;
			if (!a_overwrite && fs::exists(path, ec)) {
				return false;
			}
			fs::create_directories(dir, ec);
			std::ofstream out(path, std::ios::binary | std::ios::trunc);
			out << Core::ExportPreset(a_tree, a_name).dump(1, '\t') << '\n';
			if (!out) {
				throw std::runtime_error("could not write " + path.string());
			}
			SKSE::log::info("exported categories to {}", path.string());
			return true;
		}

		std::optional<Core::Preset> ReadExport(std::string_view a_id)
		{
			if (a_id.empty() || Core::ExportFileStem(a_id) != a_id) {
				return std::nullopt;
			}
			const auto path = kRoot / "exports" / (std::string(a_id) + ".json");
			const auto data = ReadJson(path);
			if (!data) {
				return std::nullopt;
			}
			try {
				return Core::ParsePreset(*data);
			} catch (const std::exception& e) {
				SKSE::log::warn("{}: {}", path.string(), e.what());
				return std::nullopt;
			}
		}

		const Core::Preset* DefaultPreset()
		{
			if (const auto ocf = FindPreset("ocf")) {
				return ocf;
			}
			if (const auto vanilla = FindPreset("vanilla")) {
				return vanilla;
			}
			return presets.empty() ? nullptr : &presets.front();
		}

		const Core::Tree& ImportedCategories()
		{
			return importedCategories;
		}

		const SafeList& SafeCells()
		{
			return safeCells;
		}

		const json& Strings()
		{
			return strings;
		}

		std::string Str(std::string_view a_key)
		{
			const auto it = strings.find(a_key);
			return it != strings.end() && it->is_string() ? it->get<std::string>() : std::string(a_key);
		}
	}
}
