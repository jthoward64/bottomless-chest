// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Events.h"

#include "game/Chest.h"
#include "game/Crafting.h"
#include "game/Forms.h"
#include "game/Settings.h"
#include "game/State.h"
#include "game/UI.h"

namespace BC::Events
{
	namespace
	{
		constexpr RE::FormID kPlayerRef = 0x14;

		class Sinks :
			public RE::BSTEventSink<RE::TESActivateEvent>,
			public RE::BSTEventSink<RE::TESContainerChangedEvent>,
			public RE::BSTEventSink<RE::TESSpellCastEvent>,
			public RE::BSTEventSink<RE::TESFurnitureEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::TESActivateEvent* a_event, RE::BSTEventSource<RE::TESActivateEvent>*) override
			{
				if (a_event && a_event->objectActivated && a_event->actionRef && a_event->actionRef->IsPlayerRef() &&
					a_event->objectActivated->GetBaseObject() == Forms::Get().chest) {
					SKSE::GetTaskInterface()->AddTask([chest = a_event->objectActivated->CreateRefHandle()] { UI::Open(UI::Mode::kLauncher, chest.get().get()); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				if (a_event && a_event->oldContainer == kPlayerRef && a_event->newContainer == 0 && Forms::Get().chestItem &&
					a_event->baseObj == Forms::Get().chestItem->GetFormID() && a_event->reference) {
					const auto handle = a_event->reference;
					SKSE::log::info("chest item dropped; event reference {}", handle ? "set" : "empty");
					SKSE::GetTaskInterface()->AddTask([handle] { Chest::OnDropped(handle); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESSpellCastEvent* a_event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override
			{
				if (a_event && a_event->object && a_event->object->IsPlayerRef() && Forms::Get().depositSpell &&
					a_event->spell == Forms::Get().depositSpell->GetFormID()) {
					SKSE::GetTaskInterface()->AddTask([] {
						if (UI::CombatBlocks()) {
							RE::SendHUDMessage::ShowHUDMessage(Library::Str("notifyInCombat").c_str());
						} else {
							UI::Open(Settings::SpellOpensFullWindow() ? UI::Mode::kLauncher : UI::Mode::kDeposit);
						}
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}

			// handled at once: Crafting Pulls Resources from Containers lists nearby containers when the menu first counts items
			RE::BSEventNotifyControl ProcessEvent(const RE::TESFurnitureEvent* a_event, RE::BSTEventSource<RE::TESFurnitureEvent>*) override
			{
				if (a_event && a_event->actor && a_event->actor->IsPlayerRef() && a_event->targetFurniture) {
					if (a_event->type == RE::TESFurnitureEvent::FurnitureEventType::kEnter) {
						Crafting::OnStationEntered(a_event->targetFurniture.get());
					} else {
						Crafting::ReturnAll();
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Install()
	{
		static Sinks sinks;
		const auto   holder = RE::ScriptEventSourceHolder::GetSingleton();
		holder->AddEventSink<RE::TESActivateEvent>(&sinks);
		holder->AddEventSink<RE::TESContainerChangedEvent>(&sinks);
		holder->AddEventSink<RE::TESSpellCastEvent>(&sinks);
		holder->AddEventSink<RE::TESFurnitureEvent>(&sinks);
	}
}
