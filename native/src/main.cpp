// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Chest.h"
#include "game/Crafting.h"
#include "game/Events.h"
#include "game/Forms.h"
#include "game/Items.h"
#include "game/Settings.h"
#include "game/State.h"
#include "game/Storage.h"
#include "game/UI.h"

namespace
{
	void SetupLog()
	{
		auto dir = SKSE::log::log_directory();
		if (!dir) {
			return;
		}
		auto path = *dir / "BottomlessChest.log";
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(path.string(), true);
		auto log = std::make_shared<spdlog::logger>("global", std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%H:%M:%S.%e] [%l] %v");
	}

	void StockFarengar()
	{
		const auto chest = RE::TESDataHandler::GetSingleton()->LookupForm<RE::TESObjectCONT>(BC::Forms::kFarengarMerchantChest, "Skyrim.esm"sv);
		if (!chest) {
			SKSE::log::warn("Farengar's merchant chest is missing");
			return;
		}
		chest->AddObjectToContainer(BC::Forms::Get().depositTome, 1, nullptr);
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			BC::Settings::Load();
			BC::Library::Load();
			if (!BC::Forms::Load()) {
				RE::DebugMessageBox(BC::Library::Str("errorMissingPlugin").c_str());
				return;
			}
			StockFarengar();
			BC::Events::Install();
			BC::UI::InstallSinks();
			BC::UI::Init();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			BC::Crafting::ReturnAll();
			BC::Storage::EmptyViewBox();
			BC::Chest::ApplyModel();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			BC::UI::Close();
			break;
		case SKSE::MessagingInterface::kNewGame:
			BC::UI::Close();
			BC::Chest::ApplyModel();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	SetupLog();
	SKSE::log::info("Bottomless Chest {} loaded", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string());
	BC::Serialization::Install();
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
