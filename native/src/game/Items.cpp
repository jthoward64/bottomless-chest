// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/Items.h"

#include "core/Plan.h"
#include "game/Forms.h"

namespace BC::Items
{
	namespace
	{
		constexpr RE::FormID kITMPotionUse = 0x000B6435;  // Skyrim.esm

		std::unordered_map<RE::FormID, std::vector<std::uint32_t>> keywordCache;
		std::unordered_map<std::string, RE::FormID>                keywordsByEditorID;

		void BuildKeywordIndex()
		{
			keywordsByEditorID.clear();
			auto dh = RE::TESDataHandler::GetSingleton();
			for (const auto form : dh->GetFormArray(RE::FormType::Keyword)) {
				if (!form) {
					continue;
				}
				const std::string_view edid = form->GetFormEditorID();
				if (!edid.empty()) {
					keywordsByEditorID.emplace(Core::ToLower(edid), form->GetFormID());
				}
			}
			SKSE::log::info("indexed {} keywords", keywordsByEditorID.size());
		}

		Core::ItemKind KindOf(const RE::TESBoundObject* a_object)
		{
			using K = Core::ItemKind;
			switch (a_object->GetFormType()) {
			case RE::FormType::Weapon:
				return K::kWeapon;
			case RE::FormType::Armor:
				return K::kArmor;
			case RE::FormType::Ammo:
				return K::kAmmo;
			case RE::FormType::AlchemyItem:
				return K::kPotion;
			case RE::FormType::Ingredient:
				return K::kIngredient;
			case RE::FormType::Book:
				return K::kBook;
			case RE::FormType::Scroll:
				return K::kScroll;
			case RE::FormType::SoulGem:
				return K::kSoulGem;
			case RE::FormType::Misc:
				return K::kMisc;
			case RE::FormType::KeyMaster:
				return K::kKey;
			case RE::FormType::Light:
				return K::kLight;
			default:
				return K::kOther;
			}
		}

		bool IsStolen(RE::ExtraDataList* a_xList)
		{
			if (!a_xList) {
				return false;
			}
			const auto owner = a_xList->GetOwner();
			if (!owner) {
				return false;
			}
			const auto player = RE::PlayerCharacter::GetSingleton();
			if (owner == player->GetActorBase() || owner == Forms::Get().playerFaction) {
				return false;
			}
			if (const auto faction = owner->As<RE::TESFaction>(); faction && player->IsInFaction(faction)) {
				return false;
			}
			return true;
		}
	}

	std::vector<Instance> Instances(RE::TESObjectREFR* a_ref)
	{
		std::vector<Instance> out;
		if (!a_ref) {
			return out;
		}
		for (auto& [object, data] : a_ref->GetInventory()) {
			auto& [count, entry] = data;
			if (!object || count <= 0) {
				continue;
			}
			std::int32_t remaining = count;
			if (entry && entry->extraLists) {
				for (const auto xList : *entry->extraLists) {
					if (!xList) {
						continue;
					}
					const auto n = std::min(xList->GetCount(), remaining);
					if (n > 0) {
						out.push_back({ object, xList, n });
						remaining -= n;
					}
				}
			}
			if (remaining > 0) {
				out.push_back({ object, nullptr, remaining });
			}
		}
		return out;
	}

	std::int32_t CountOf(RE::TESObjectREFR* a_ref, RE::TESBoundObject* a_object)
	{
		const auto counts = a_ref->GetInventoryCounts([&](RE::TESBoundObject& a_obj) { return &a_obj == a_object; });
		const auto it = counts.find(a_object);
		return it == counts.end() ? 0 : it->second;
	}

	std::span<const std::uint32_t> KeywordsOf(RE::TESBoundObject* a_object)
	{
		auto [it, inserted] = keywordCache.try_emplace(a_object->GetFormID());
		if (inserted) {
			if (const auto kf = a_object->As<RE::BGSKeywordForm>()) {
				for (const auto kwd : kf->GetKeywords()) {
					if (kwd) {
						it->second.push_back(kwd->GetFormID());
					}
				}
			}
		}
		return it->second;
	}

	std::string DisplayName(RE::TESBoundObject* a_object, RE::ExtraDataList* a_xList)
	{
		// ExtraDataList::GetDisplayName adds display data to tempered items, so only custom names go through it
		const char* name = a_xList && a_xList->HasType<RE::ExtraTextDisplayData>() ? a_xList->GetDisplayName(a_object) : a_object->GetName();
		return name ? name : "";
	}

	void Facts::Fill(RE::TESBoundObject* a_object, RE::ExtraDataList* a_xList)
	{
		auto& f = facts;
		f = {};
		f.formID = a_object->GetFormID();
		f.kind = KindOf(a_object);
		f.keywords = KeywordsOf(a_object);

		if (const auto weap = a_object->As<RE::TESObjectWEAP>()) {
			f.weaponType = static_cast<std::int32_t>(weap->GetWeaponType());
		}
		if (const auto armo = a_object->As<RE::TESObjectARMO>()) {
			switch (armo->GetArmorType()) {
			case RE::BIPED_MODEL::ArmorType::kLightArmor:
				f.armorKind = Core::ArmorKind::kLight;
				break;
			case RE::BIPED_MODEL::ArmorType::kHeavyArmor:
				f.armorKind = Core::ArmorKind::kHeavy;
				break;
			default:
				f.armorKind = Core::ArmorKind::kClothing;
				break;
			}
			f.slotMask = armo->GetSlotMask().underlying();
		}
		if (const auto alch = a_object->As<RE::AlchemyItem>()) {
			const auto sound = alch->data.consumptionSound;
			f.alchKind = alch->IsPoison() ? Core::AlchKind::kPoison :
			             !alch->IsFood()  ? Core::AlchKind::kPotion :
			             sound && sound->GetFormID() == kITMPotionUse ? Core::AlchKind::kDrink :
			                                                            Core::AlchKind::kFood;
		}
		if (const auto book = a_object->As<RE::TESObjectBOOK>()) {
			f.bookKind = book->TeachesSpell() ? Core::BookKind::kSpellTome :
			             book->TeachesSkill() ? Core::BookKind::kSkillBook :
			             book->IsNoteScroll() ? Core::BookKind::kNote :
			                                    Core::BookKind::kBook;
		}
		f.weight = a_object->GetWeight();
		f.value = a_object->GetGoldValue();

		const auto ench = a_object->As<RE::TESEnchantableForm>();
		f.enchanted = (ench && ench->formEnchanting) || (a_xList && a_xList->HasType<RE::ExtraEnchantment>());
		if (a_xList) {
			if (const auto health = a_xList->GetByType<RE::ExtraHealth>()) {
				f.tempered = health->health > 1.0f;
			}
			f.customName = a_xList->HasType<RE::ExtraTextDisplayData>();
		}
		f.stolen = IsStolen(a_xList);

		name = DisplayName(a_object, a_xList);
		plugin = Forms::PluginOf(a_object);
		f.name = name;
		f.plugin = plugin;
	}

	bool IsProtected(const Instance& a_instance)
	{
		const auto xList = a_instance.xList;
		if (!xList) {
			return false;
		}
		if (xList->HasType<RE::ExtraWorn>() || xList->HasType<RE::ExtraWornLeft>() || xList->HasQuestObjectAlias()) {
			return true;
		}
		const auto type = a_instance.object->GetFormType();
		return (type == RE::FormType::Weapon || type == RE::FormType::Armor) && xList->HasType<RE::ExtraHotkey>();
	}

	bool IsEquippable(const RE::TESBoundObject* a_object)
	{
		return Core::IsEquippable(KindOf(a_object));
	}

	bool IsExcludedFromAutoStore(RE::TESBoundObject* a_object)
	{
		if (a_object == Forms::Get().chestItem || !a_object->GetPlayable()) {
			return true;
		}
		const char* name = a_object->GetName();
		return !name || !*name;
	}

	Core::Resolver MakeResolver()
	{
		if (keywordsByEditorID.empty()) {
			BuildKeywordIndex();
		}
		Core::Resolver r;
		r.keyword = [](std::string_view a_editorID) -> std::optional<std::uint32_t> {
			if (const auto it = keywordsByEditorID.find(Core::ToLower(a_editorID)); it != keywordsByEditorID.end()) {
				return it->second;
			}
			if (const auto kwd = RE::TESForm::LookupByEditorID<RE::BGSKeyword>(a_editorID)) {
				return kwd->GetFormID();
			}
			return std::nullopt;
		};
		r.form = [](std::string_view a_plugin, std::uint32_t a_local) -> std::optional<std::uint32_t> {
			if (const auto form = RE::TESDataHandler::GetSingleton()->LookupForm(a_local, a_plugin)) {
				return form->GetFormID();
			}
			return std::nullopt;
		};
		r.formList = [](std::string_view a_plugin, std::uint32_t a_local) -> std::optional<std::vector<std::uint32_t>> {
			const auto list = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSListForm>(a_local, a_plugin);
			if (!list) {
				return std::nullopt;
			}
			std::vector<std::uint32_t> out;
			list->ForEachForm([&](RE::TESForm* a_form) {
				out.push_back(a_form->GetFormID());
				return RE::BSContainer::ForEachResult::kContinue;
			});
			return out;
		};
		r.pluginLoaded = [](std::string_view a_plugin) {
			return RE::TESDataHandler::GetSingleton()->LookupModByName(a_plugin) != nullptr;
		};
		return r;
	}

	void ClearCaches()
	{
		keywordCache.clear();
		keywordsByEditorID.clear();
	}
}
