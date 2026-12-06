// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "game/UI.h"

#include "PrismaUI_API.h"
#include "game/Chest.h"
#include "game/Forms.h"
#include "game/Items.h"
#include "game/Settings.h"
#include "game/State.h"
#include "game/Storage.h"
#include "game/Suggestions.h"

#include "core/Text.h"

#include <chrono>
#include <thread>

namespace BC::UI
{
	using json = nlohmann::json;

	namespace
	{
		constexpr auto        kViewPath = "BottomlessChest/index.html";
		constexpr std::uint32_t kEscape = 0x01;  // DirectInput scan code

		PRISMA_UI_API::IVPrismaUI1* prisma{ nullptr };
		PrismaView                  view{ 0 };
		bool                        domReady{ false };
		bool                        open{ false };
		Mode                        mode{ Mode::kLauncher };
		std::uint32_t               openedFrom{ 0 };  // the chest that opened the window; 0 from the spell
		std::string                 sortingOpen;  // kSortingId, kDepositId or kViewId while that container menu is open
		json                        lastSearch;
		std::function<void()>       pending;  // main thread only
		bool                        draftDirty{ false };  // the window has unsaved category changes; main thread only
		// a container menu opened from the window is showing; closing it with Cancel or Take All brings the window back
		std::atomic<bool>                returnArmed{ false };
		RE::TESObjectCELL*               returnCell{ nullptr };
		std::atomic<std::int64_t>        lastCloseKeyMs{ 0 };  // steady clock; written by the input sink
		constexpr std::int64_t           kCloseKeyWindowMs = 250;
		constexpr auto              kFocusMenu = "PrismaUI_FocusMenu"sv;

		RE::TESObjectREFR* OpenedFrom()
		{
			return openedFrom ? RE::TESForm::LookupByID<RE::TESObjectREFR>(openedFrom) : nullptr;
		}

		void Send(const json& a_message)
		{
			if (prisma && view && domReady) {
				const auto text = a_message.dump();
				prisma->InteropCall(view, "bcReceive", text.c_str());
			}
		}

		void Toast(const std::string& a_text)
		{
			Send({ { "type", "toast" }, { "text", a_text } });
		}

		std::string Format(std::string a_template, std::int32_t a_count)
		{
			if (const auto pos = a_template.find("{count}"); pos != std::string::npos) {
				a_template.replace(pos, 7, std::to_string(a_count));
			}
			return a_template;
		}

		// fills {time} with how long has passed since a_start
		std::string WithTime(std::string a_text, std::chrono::steady_clock::time_point a_start)
		{
			const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - a_start).count();
			const auto time = ms < 1000 ? std::format("{} ms", ms) : std::format("{:.1f} s", ms / 1000.0);
			if (const auto pos = a_text.find("{time}"); pos != std::string::npos) {
				a_text.replace(pos, 6, time);
			}
			return a_text;
		}

		// dbg: has something to find: The Curator's Companion is loaded and tracks at least one relic
		bool RelicSearchAvailable()
		{
			const auto master = RE::TESDataHandler::GetSingleton()->LookupForm<RE::BGSListForm>(0x609634, "DBM_RelicNotifications.esp"sv);
			bool       any = false;
			if (master) {
				master->ForEachForm([&](RE::TESForm*) {
					any = true;
					return RE::BSContainer::ForEachResult::kStop;
				});
			}
			return any;
		}

		json NamedForms(const std::vector<std::string>& a_refs)
		{
			json out = json::array();
			for (const auto& ref : a_refs) {
				const auto form = Forms::FromRef(ref);
				const auto obj = form ? form->As<RE::TESBoundObject>() : nullptr;
				out.push_back({ { "form", ref }, { "name", obj ? Items::DisplayName(obj, nullptr) : ref } });
			}
			return out;
		}

		json ItemNames(const Core::Tree& a_tree)
		{
			json out = json::object();
			Core::ForEachNode(a_tree.nodes, [&](const Core::Node& a_node, const Core::Node*) {
				for (const auto& named : NamedForms(a_node.items)) {
					out[named.at("form").get<std::string>()] = named.at("name");
				}
			});
			return out;
		}

		json KeywordsOf(const std::string& a_ref)
		{
			json       out{ { "type", "itemKeywords" }, { "form", a_ref }, { "keywords", json::array() } };
			const auto form = Forms::FromRef(a_ref);
			const auto obj = form ? form->As<RE::TESBoundObject>() : nullptr;
			const auto kf = obj ? obj->As<RE::BGSKeywordForm>() : nullptr;
			if (!kf) {
				return out;
			}
			out["name"] = Items::DisplayName(obj, nullptr);
			std::vector<std::string> ids;
			for (const auto kwd : kf->GetKeywords()) {
				if (kwd && kwd->GetFormEditorID() && *kwd->GetFormEditorID()) {
					ids.emplace_back(kwd->GetFormEditorID());
				}
			}
			std::ranges::sort(ids);
			out["keywords"] = ids;
			return out;
		}

		json ChestModelsJson()
		{
			json out = json::array();
			for (const auto& m : Chest::Models()) {
				out.push_back({ { "id", m.id }, { "name", m.name } });
			}
			return out;
		}

		json ExportsJson()
		{
			json out = json::array();
			for (const auto& e : Library::Exports()) {
				out.push_back({ { "id", e.id }, { "name", e.name } });
			}
			return out;
		}

		std::string binding;  // the hotkey action waiting for a button, or empty

		std::string ButtonName(const Core::Hotkey& a_key)
		{
			RE::BSFixedString name;
			const auto        devices = RE::BSInputDeviceManager::GetSingleton();
			if (devices && devices->GetButtonNameFromID(static_cast<RE::INPUT_DEVICE>(a_key.device), static_cast<std::int32_t>(a_key.id), name) && !name.empty()) {
				return name.c_str();
			}
			return std::format("{}:{:X}", a_key.device, a_key.id);
		}

		json HotkeysJson()
		{
			json out = json::object();
			for (const auto& [action, key] : GetState().hotkeys) {
				out[action] = ButtonName(key);
			}
			return out;
		}

		json KeepJson(const std::map<std::string, std::int32_t>& a_keep)
		{
			json out = json::array();
			for (const auto& [ref, count] : a_keep) {
				const auto form = Forms::FromRef(ref);
				const auto obj = form ? form->As<RE::TESBoundObject>() : nullptr;
				out.push_back({ { "form", ref }, { "name", obj ? Items::DisplayName(obj, nullptr) : ref }, { "count", count } });
			}
			return out;
		}

		constexpr auto kAllFollowers = "@followers";

		struct RulesRef
		{
			std::vector<std::string>&            never;
			std::map<std::string, std::int32_t>& keep;
		};

		// the lists a_who's rules live in: empty for the player, kAllFollowers, or one follower's reference
		RulesRef RulesFor(const std::string& a_who)
		{
			auto& state = GetState();
			if (a_who.empty()) {
				return { state.neverStore, state.keep };
			}
			auto& rules = a_who == kAllFollowers ? state.followers : state.followerOwn[a_who];
			return { rules.neverStore, rules.keep };
		}

		void DropEmptyFollowerRules(const std::string& a_who)
		{
			auto& own = GetState().followerOwn;
			if (const auto it = own.find(a_who); it != own.end() && it->second.neverStore.empty() && it->second.keep.empty()) {
				own.erase(it);
			}
		}

		json FollowersJson()
		{
			const auto& state = GetState();
			const auto  nameOf = [](const std::string& a_ref) {
				const auto form = Forms::FromRef(a_ref);
				const auto actor = form ? form->As<RE::Actor>() : nullptr;
				return actor ? std::string(actor->GetDisplayFullName()) : a_ref;
			};
			json present = json::array();
			for (const auto actor : Storage::Followers()) {
				present.push_back({ { "ref", Forms::ToRef(actor) }, { "name", actor->GetDisplayFullName() } });
			}
			json rules = json::object();
			rules[kAllFollowers] = { { "neverStore", NamedForms(state.followers.neverStore) }, { "keep", KeepJson(state.followers.keep) } };
			for (const auto& [ref, own] : state.followerOwn) {
				rules[ref] = { { "name", nameOf(ref) }, { "neverStore", NamedForms(own.neverStore) }, { "keep", KeepJson(own.keep) } };
			}
			return { { "present", present }, { "rules", rules } };
		}

		json LostJson()
		{
			json out = json::array();
			for (const auto& l : Storage::LostStorages()) {
				out.push_back({ { "id", l.id }, { "name", l.name }, { "count", l.count } });
			}
			return out;
		}

		struct Counts
		{
			json items = json::object();
			json stacks = json::object();
		};

		void CountInto(Counts& a_counts, const std::string& a_id)
		{
			const auto ref = Storage::Get(a_id, false);
			if (!ref) {
				return;
			}
			const auto   instances = Items::Instances(ref);
			std::int64_t n = 0;
			for (const auto& inst : instances) {
				n += inst.count;
			}
			a_counts.items[a_id] = n;
			a_counts.stacks[a_id] = instances.size();
		}

		// item and stack counts of every storage that exists, by node id, and of the sorting chest
		Counts StorageCounts()
		{
			Counts out;
			for (const auto& [id, formID] : GetState().storages) {
				CountInto(out, id);
			}
			CountInto(out, std::string(Storage::kSortingId));
			return out;
		}

		enum class Refresh
		{
			kAll,
			kSettings,  // no storage counts or lost storages, which read inventories; the window keeps its last ones
		};

		json StatePayload(Refresh a_what)
		{
			const auto& state = GetState();
			json        presets = json::array();
			for (const auto& p : Library::Presets()) {
				presets.push_back({ { "id", p.id }, { "name", p.name }, { "description", p.description } });
			}
			const auto keep = KeepJson(state.keep);
			const auto dh = RE::TESDataHandler::GetSingleton();
			const auto inactive = Core::InactiveNodeIds(state.tree, [&](std::string_view a_plugin) { return dh->LookupModByName(a_plugin) != nullptr; });
			json out{
				{ "type", "state" },
				{ "mode", mode == Mode::kLauncher ? "launcher" : "deposit" },
				{ "tree", Core::ToJson(state.tree) },
				{ "presets", presets },
				{ "sortPrompt", Core::ToString(state.sortPrompt) },
				{ "keep", keep },
				{ "relicSearch", RelicSearchAvailable() },
				{ "editorOpen", state.editorOpen },
				{ "collapsed", state.collapsed },
				{ "chestModels", ChestModelsJson() },
				{ "chestModel", state.chestModel.empty() ? std::string(Chest::Models().front().id) : state.chestModel },
				{ "chestModelFromIni", !Settings::ChestModelPath().empty() },
				{ "craftingReach", static_cast<std::int32_t>(Settings::CraftingReach()) },
				{ "confirmStore", state.confirmStore },
				{ "neverStore", NamedForms(state.neverStore) },
				{ "itemNames", ItemNames(state.tree) },
				{ "placed", Chest::IsPlaced(OpenedFrom()) },
				{ "inactive", inactive },
				{ "exports", ExportsJson() },
				{ "hotkeys", HotkeysJson() },
				{ "followers", FollowersJson() },
				{ "binding", binding },
			};
			if (a_what == Refresh::kAll) {
				auto counts = StorageCounts();
				out["lostAndFound"] = LostJson();
				out["counts"] = std::move(counts.items);
				out["stackCounts"] = std::move(counts.stacks);
			}
			return out;
		}

		void SendState(Refresh a_what = Refresh::kAll)
		{
			Send(StatePayload(a_what));
		}

		// new counts for just the storages a_moved touched, and the lost storages if it touched one
		void SendCounts(const Storage::Moved& a_moved)
		{
			Counts counts;
			bool   lost = false;
			for (const auto& id : a_moved.storages) {
				CountInto(counts, id);
				lost = lost || Storage::IsLost(id);
			}
			json out{ { "type", "counts" }, { "counts", std::move(counts.items) }, { "stackCounts", std::move(counts.stacks) } };
			if (lost) {
				out["lostAndFound"] = LostJson();
			}
			Send(out);
		}

		// closes the chest's lid once neither the window nor a storage opened from it needs it
		void SettleLid()
		{
			if (!open && !pending && !returnArmed && sortingOpen.empty()) {
				Chest::SetLid(OpenedFrom(), false);
			}
		}

		void RunPending()
		{
			if (auto fn = std::exchange(pending, nullptr)) {
				fn();
				SettleLid();
			}
		}

		// Runs a_fn once Prisma's focus menu has closed, or after a fallback delay
		void AfterClose(std::function<void()> a_fn)
		{
			pending = std::move(a_fn);
			Close();
			std::thread([] {
				std::this_thread::sleep_for(std::chrono::milliseconds(300));
				SKSE::GetTaskInterface()->AddTask([] { RunPending(); });
			}).detach();
		}

		std::int64_t NowMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		void ArmReturn()
		{
			returnArmed = true;
			returnCell = RE::PlayerCharacter::GetSingleton()->GetParentCell();
			lastCloseKeyMs = 0;
		}

		// why the window must not come back now, or nullptr
		const char* ReturnBlocker(RE::TESObjectCELL* a_cell)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			const auto ui = RE::UI::GetSingleton();
			if (player->GetParentCell() != a_cell) {
				return "the player changed cell";
			}
			if (ui->GameIsPaused() || ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) || ui->IsMenuOpen(RE::FaderMenu::MENU_NAME) ||
				ui->IsMenuOpen(RE::DialogueMenu::MENU_NAME) || ui->IsMenuOpen(RE::ContainerMenu::MENU_NAME)) {
				return "another menu is open";
			}
			if (const auto controls = RE::ControlMap::GetSingleton(); controls && !controls->IsMovementControlsEnabled()) {
				return "controls are disabled";
			}
			if (player->GetOccupiedFurniture()) {
				return "the player is in furniture";
			}
			if (CombatBlocks()) {
				return "the player is in combat";
			}
			return nullptr;
		}

		void MaybeReturn(bool a_byPlayer, RE::TESObjectCELL* a_cell)
		{
			if (!a_byPlayer) {
				SKSE::log::info("return: container closed by something else, not reopening");
				SettleLid();
				return;
			}
			std::thread([a_cell] {
				std::this_thread::sleep_for(std::chrono::milliseconds(150));
				SKSE::GetTaskInterface()->AddTask([a_cell] {
					if (open) {
						return;
					}
					if (const auto why = ReturnBlocker(a_cell)) {
						SKSE::log::info("return: player closed the container, not reopening: {}", why);
						SettleLid();
						return;
					}
					SKSE::log::info("return: player closed the container, reopening");
					Open(Mode::kLauncher, OpenedFrom());
				});
			}).detach();
		}

		void Finish(const std::string& a_id, bool a_sort)
		{
			const auto t0 = std::chrono::steady_clock::now();
			const auto moved = a_id == Storage::kDepositId ? Storage::EmptyDepositBox(a_sort) :
			                   a_sort                      ? Storage::Sort(Storage::SortingChest()) :
			                                                 Storage::Moved{};
			if (a_sort) {
				RE::SendHUDMessage::ShowHUDMessage(WithTime(Format(Library::Str("notifySorted"), moved.items), t0).c_str());
			}
		}

		// a_then runs once whatever closing the container leads to is done, including an answered prompt
		void OnContainerClosed(const std::string& a_id, const std::function<void()>& a_then)
		{
			if (a_id == Storage::kViewId) {
				Storage::EmptyViewBox();
				a_then();
				return;
			}
			const auto chest = a_id.empty() ? nullptr : Storage::Get(a_id, false);
			if (!chest || Items::Instances(chest).empty()) {
				a_then();
				return;
			}
			switch (GetState().sortPrompt) {
			case SortPrompt::kAlways:
				Finish(a_id, true);
				a_then();
				break;
			case SortPrompt::kAsk:
				Confirm(Library::Str("promptSort"), [a_id, a_then](bool a_yes) {
					Finish(a_id, a_yes);
					a_then();
				});
				break;
			default:
				Finish(a_id, false);
				a_then();
				break;
			}
		}

		void Handle(const json& a_req)
		{
			const auto op = a_req.value("op", "");
			auto&      state = GetState();
			const bool withdraw = mode == Mode::kLauncher;
			if (!open && op != "ready" && op != "close") {
				return;
			}

			if (op == "ready") {
				Send({ { "type", "strings" }, { "strings", Library::Strings() } });
				SendState();
			} else if (op == "close") {
				Close();
			} else if (op == "open" && withdraw) {
				const auto id = a_req.at("storage").get<std::string>();
				AfterClose([id] {
					if (Storage::Open(id)) {
						ArmReturn();
						if (id == Storage::kSortingId) {
							sortingOpen = id;
						}
					}
				});
			} else if (op == "openBranch" && withdraw) {
				const auto id = a_req.at("storage").get<std::string>();
				AfterClose([id] {
					if (Storage::OpenBranch(id)) {
						sortingOpen = Storage::kViewId;
						ArmReturn();
					}
				});
			} else if (op == "openSorting") {
				const std::string id(withdraw ? Storage::kSortingId : Storage::kDepositId);
				AfterClose([id] {
					if (Storage::Open(id)) {
						sortingOpen = id;
						if (id == Storage::kSortingId) {
							ArmReturn();
						}
					}
				});
			} else if (op == "previewStore") {
				const auto kind = a_req.value("kind", "");
				const auto preview = Storage::PreviewStore(kind);
				json       storages = json::array();
				for (const auto& [name, count] : preview.storages) {
					storages.push_back({ { "name", name }, { "count", count } });
				}
				Send({ { "type", "storePreview" }, { "kind", kind }, { "items", preview.items }, { "followers", preview.followers.size() },
					{ "followerNames", Core::JoinNames(preview.followers, Library::Str("and")) }, { "storages", storages } });
			} else if (op == "setConfirmStore") {
				state.confirmStore = a_req.value("on", true);
				SendState(Refresh::kSettings);
			} else if (op == "storeAll" || op == "quickStore") {
				const auto t0 = std::chrono::steady_clock::now();
				const auto moved = Storage::StoreFromPlayer(op == "quickStore");
				Toast(WithTime(Format(Library::Str("notifyStored"), moved.items), t0));
				SendCounts(moved);
			} else if (op == "packUp" && withdraw) {
				Chest::PackUp(Chest::IsPlaced(OpenedFrom()) ? OpenedFrom() : nullptr);
				Close();
			} else if (op == "search" && withdraw) {
				lastSearch = a_req;
				Send(Storage::Search(lastSearch));
			} else if (op == "take" && withdraw) {
				const auto form = Forms::FromRef(a_req.at("form").get<std::string>());
				const auto obj = form ? form->As<RE::TESBoundObject>() : nullptr;
				const Storage::StackMatch match{ a_req.value("name", ""), a_req.value("enchanted", false), a_req.value("tempered", false), a_req.value("stolen", false) };
				const auto moved = Storage::Take(a_req.at("storage").get<std::string>(), obj, a_req.value("count", 1), a_req.contains("name") ? &match : nullptr);
				Toast(Format(Library::Str("notifyTaken"), moved.items));
				Send(Storage::Search(lastSearch));
				SendCounts(moved);
			} else if (op == "takeAllResults" && withdraw) {
				const auto moved = Storage::TakeAll(lastSearch);
				Toast(Format(Library::Str("notifyTaken"), moved.items));
				Send(Storage::Search(lastSearch));
				SendCounts(moved);
			} else if (op == "saveTree" && withdraw) {
				try {
					auto tree = Core::ParseTree(a_req.at("tree"));
					SetTree(std::move(tree));
					Storage::Reconcile();
					Toast(Library::Str("notifySaved"));
					SendState();
				} catch (const std::exception& e) {
					Send({ { "type", "error" }, { "text", e.what() } });
				}
			} else if (op == "storeInto" && withdraw) {
				const auto t0 = std::chrono::steady_clock::now();
				const auto moved = Storage::StoreInto(a_req.value("storage", ""), a_req.value("branch", false));
				Toast(WithTime(Format(Library::Str("notifyStored"), moved.items), t0));
				SendCounts(moved);
			} else if (op == "restock" && withdraw) {
				const auto moved = Storage::Restock();
				Toast(moved.items ? Format(Library::Str("notifyRestocked"), moved.items) : Library::Str("notifyRestockNothing"));
				SendCounts(moved);
			} else if (op == "neverStoreSet") {
				const auto who = a_req.value("who", "");
				const auto ref = a_req.value("form", "");
				auto       rules = RulesFor(who);
				std::erase(rules.never, ref);
				if (a_req.value("on", false) && !ref.empty()) {
					rules.never.push_back(ref);
				}
				DropEmptyFollowerRules(who);
				SendState(Refresh::kSettings);
			} else if (op == "itemKeywords") {
				Send(KeywordsOf(a_req.value("form", "")));
			} else if (op == "setChestModel") {
				state.chestModel = a_req.value("id", "");
				Chest::ApplyModel();
				SendState(Refresh::kSettings);
			} else if (op == "reloadIni") {
				Settings::Load();
				Chest::ApplyModel();
				Toast(Library::Str("notifyIniReloaded"));
				SendState(Refresh::kSettings);
			} else if (op == "setDirty") {
				draftDirty = a_req.value("on", false);
			} else if (op == "setEditorOpen") {
				state.editorOpen = a_req.value("open", false);
			} else if (op == "setCollapsed") {
				const auto id = a_req.value("storage", "");
				std::erase(state.collapsed, id);
				if (a_req.value("collapsed", false)) {
					state.collapsed.push_back(id);
				}
			} else if (op == "rehome" && withdraw) {
				if (!Storage::Rehome(a_req.value("storage", ""))) {
					Toast(Library::Str("lostMoveFailed"));
				}
				SendState();
			} else if (op == "suggest" && withdraw) {
				Suggestions::Request(a_req.value("parent", ""), a_req.value("tree", json::object()), [](const json& a_reply) { Send(a_reply); });
			} else if (op == "applyPreset" && withdraw) {
				if (const auto preset = Library::FindPreset(a_req.value("id", ""))) {
					SetTree(preset->tree);
					Storage::Reconcile();
					Toast(Library::Str("notifySaved"));
				}
				SendState();
			} else if (op == "bindHotkey" && withdraw) {
				const auto action = a_req.value("action", "");
				binding = std::ranges::find(Core::kHotkeyActions, action) != std::end(Core::kHotkeyActions) ? action : std::string{};
				SendState(Refresh::kSettings);
			} else if (op == "clearHotkey" && withdraw) {
				GetState().hotkeys.erase(a_req.value("action", ""));
				SendState(Refresh::kSettings);
			} else if (op == "exportTree" && withdraw) {
				try {
					if (Library::WriteExport(state.tree, a_req.value("name", ""), a_req.value("overwrite", false))) {
						Toast(Library::Str("notifyExported"));
						SendState(Refresh::kSettings);
					} else {
						Send({ { "type", "exportExists" }, { "name", a_req.value("name", "") } });
					}
				} catch (const std::exception& e) {
					Toast(Library::Str("exportFailed") + " " + e.what());
				}
			} else if (op == "importTree" && withdraw) {
				if (const auto preset = Library::ReadExport(a_req.value("id", ""))) {
					SetTree(preset->tree);
					Storage::Reconcile();
					Toast(Library::Str("notifySaved"));
				} else {
					Toast(Library::Str("importFailed"));
				}
				SendState();
			} else if (op == "setSortPrompt") {
				const auto v = a_req.value("value", "ask");
				state.sortPrompt = Core::ParseSortPrompt(v);
				SendState(Refresh::kSettings);
			} else if (op == "keepSet") {
				const auto who = a_req.value("who", "");
				const auto count = a_req.value("count", 0);
				const auto ref = a_req.at("form").get<std::string>();
				auto       rules = RulesFor(who);
				if (count > 0) {
					rules.keep[ref] = count;
				} else {
					rules.keep.erase(ref);
				}
				DropEmptyFollowerRules(who);
				SendState(Refresh::kSettings);
			} else if (op == "storeFollowers" && withdraw) {
				const auto t0 = std::chrono::steady_clock::now();
				const auto stored = Storage::StoreFromFollowers();
				if (stored.followers.empty()) {
					Toast(Library::Str("notifyNoFollowers"));
				} else {
					auto text = Format(Library::Str("notifyStoredFrom"), stored.moved.items);
					if (const auto pos = text.find("{names}"); pos != std::string::npos) {
						text.replace(pos, 7, Core::JoinNames(stored.followers, Library::Str("and")));
					}
					Toast(WithTime(std::move(text), t0));
					SendCounts(stored.moved);
				}
			} else if (op == "playerItems") {
				json       items = json::array();
				const auto add = [&](RE::Actor* a_actor, std::string_view a_from) {
					for (auto& [object, data] : a_actor->GetInventory()) {
						if (object && data.first > 0 && !Items::IsExcludedFromAutoStore(object)) {
							items.push_back({ { "form", Forms::ToRef(object) }, { "name", Items::DisplayName(object, nullptr) }, { "count", data.first }, { "from", a_from } });
						}
					}
				};
				add(RE::PlayerCharacter::GetSingleton(), "");
				if (const auto who = a_req.value("who", ""); !who.empty()) {
					for (const auto actor : Storage::Followers()) {
						if (who == kAllFollowers || Forms::ToRef(actor) == who) {
							add(actor, actor->GetDisplayFullName());
						}
					}
				}
				Send({ { "type", "playerItems" }, { "items", items } });
			} else if (op == "resortAll" && withdraw) {
				const auto t0 = std::chrono::steady_clock::now();
				const auto moved = Storage::ResortAll();
				Toast(WithTime(Format(Library::Str("notifyResorted"), moved.items), t0));
				SendState();
			} else if (op == "returnAll" && withdraw) {
				const auto moved = Storage::ReturnAll();
				Toast(Format(Library::Str("notifyReturned"), moved.items));
				SendCounts(moved);
			} else {
				SKSE::log::warn("unhandled request {}", op);
			}
		}

		void OnRequest(const char* a_arg)
		{
			std::string text = a_arg ? a_arg : "";
			SKSE::GetTaskInterface()->AddTask([text = std::move(text)] {
				try {
					Handle(json::parse(text));
				} catch (const std::exception& e) {
					SKSE::log::error("bad request {}: {}", text, e.what());
				}
			});
		}

		void OnDomReady(PrismaView)
		{
			domReady = true;
		}

		class MessageCallback : public RE::IMessageBoxCallback
		{
		public:
			explicit MessageCallback(std::function<void(bool)> a_fn) :
				_fn(std::move(a_fn))
			{}

			void operator()(std::uint8_t a_button) override
			{
				if (_fn) {
					_fn(a_button == 0);
				}
			}

		private:
			std::function<void(bool)> _fn;
		};

		void RunHotkey(const std::string& a_action)
		{
			const auto player = RE::PlayerCharacter::GetSingleton();
			if (a_action == "open") {
				if (const auto chest = Chest::With(player)) {
					Open(Mode::kLauncher, chest);
				} else {
					RE::SendHUDMessage::ShowHUDMessage(Library::Str("notifyChestNotHere").c_str());
				}
				return;
			}
			if (CombatBlocks()) {
				RE::SendHUDMessage::ShowHUDMessage(Library::Str("notifyInCombat").c_str());
				return;
			}
			const auto t0 = std::chrono::steady_clock::now();
			const auto moved = Storage::StoreFromPlayer(a_action == "quickStore");
			RE::SendHUDMessage::ShowHUDMessage(WithTime(Format(Library::Str("notifyStored"), moved.items), t0).c_str());
		}

		void OnButtonDown(const Core::Hotkey& a_key)
		{
			const bool escape = a_key.device == static_cast<std::uint32_t>(RE::INPUT_DEVICE::kKeyboard) && a_key.id == kEscape;
			if (!binding.empty()) {
				const bool clicking = a_key.device == static_cast<std::uint32_t>(RE::INPUT_DEVICE::kMouse) && a_key.id <= 1;
				if (clicking) {
					return;
				}
				if (!escape) {
					auto& hotkeys = GetState().hotkeys;
					std::erase_if(hotkeys, [&](const auto& a_entry) { return a_entry.second == a_key; });
					hotkeys[binding] = a_key;
					SKSE::log::info("hotkey {} bound to {}", binding, ButtonName(a_key));
				}
				binding.clear();
				SendState(Refresh::kSettings);
				return;
			}
			if (open) {
				if (escape && draftDirty) {
					Send({ { "type", "escape" } });
				} else if (escape) {
					Close();
				}
				return;
			}
			const auto ui = RE::UI::GetSingleton();
			if (ui->GameIsPaused() || ui->IsApplicationMenuOpen() || ui->IsItemMenuOpen() || ui->IsModalMenuOpen() || ui->IsMenuOpen(RE::Console::MENU_NAME)) {
				return;
			}
			for (const auto& [action, key] : GetState().hotkeys) {
				if (key == a_key) {
					RunHotkey(action);
					return;
				}
			}
		}

		class InputSink : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_event) {
					return RE::BSEventNotifyControl::kContinue;
				}
				for (auto e = *a_event; e; e = e->next) {
					const auto button = e->AsButtonEvent();
					if (!button || !button->IsDown()) {
						continue;
					}
					if (const auto events = RE::UserEvents::GetSingleton(); !open && returnArmed && (button->QUserEvent() == events->cancel || button->QUserEvent() == events->xButton)) {
						lastCloseKeyMs = NowMs();
						SKSE::log::info("return: {} pressed in the container menu", button->QUserEvent().c_str());
					}
					const Core::Hotkey key{ static_cast<std::uint32_t>(button->GetDevice()), button->GetIDCode() };
					SKSE::GetTaskInterface()->AddTask([key] { OnButtonDown(key); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_event && !a_event->opening && a_event->menuName == kFocusMenu) {
					SKSE::GetTaskInterface()->AddTask([] { RunPending(); });
				}
				if (a_event && !a_event->opening && a_event->menuName == RE::ContainerMenu::MENU_NAME && (returnArmed || !sortingOpen.empty())) {
					const bool armed = returnArmed.exchange(false);
					const bool byPlayer = armed && NowMs() - lastCloseKeyMs.load() <= kCloseKeyWindowMs;
					const auto cell = returnCell;
					SKSE::GetTaskInterface()->AddTask([id = std::exchange(sortingOpen, {}), armed, byPlayer, cell] {
						OnContainerClosed(id, [armed, byPlayer, cell] {
							if (armed) {
								MaybeReturn(byPlayer, cell);
							} else {
								SettleLid();
							}
						});
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};
	}

	void Init()
	{
		prisma = PRISMA_UI_API::RequestPluginAPI<PRISMA_UI_API::IVPrismaUI1>();
		if (!prisma) {
			SKSE::log::critical("Prisma UI is not installed; Bottomless Chest has no interface");
			return;
		}
		view = prisma->CreateView(kViewPath, OnDomReady);
		prisma->RegisterJSListener(view, "bcRequest", OnRequest);
		prisma->Hide(view);
		SKSE::log::info("created Prisma view");
	}

	void Open(Mode a_mode, RE::TESObjectREFR* a_from)
	{
		if (!prisma || !view) {
			RE::SendHUDMessage::ShowHUDMessage(Library::Str("notifyNoPrisma").c_str());
			return;
		}
		if (EnsureTree()) {
			Storage::Reconcile();
		}
		Storage::PruneLost();
		mode = a_mode;
		openedFrom = a_from ? a_from->GetFormID() : 0;
		open = true;
		Chest::SetLid(a_from, true);
		prisma->Show(view);
		prisma->Focus(view, true);
		SendState();
	}

	void Close()
	{
		binding.clear();
		if (!prisma || !view || !open) {
			return;
		}
		open = false;
		Send({ { "type", "closed" } });
		prisma->Unfocus(view);
		prisma->Hide(view);
		SettleLid();
	}

	bool IsOpen()
	{
		return open;
	}

	bool CombatBlocks()
	{
		return Settings::CombatLock() && RE::PlayerCharacter::GetSingleton()->IsInCombat();
	}

	void Confirm(const std::string& a_text, std::function<void(bool)> a_onAnswer)
	{
		const auto data = RE::UIMessageDataFactory::Create<RE::MessageBoxData>();
		if (!data) {
			SKSE::log::error("could not create a message box; taking the answer as No");
			a_onAnswer(false);
			return;
		}
		data->bodyText = a_text.c_str();
		data->buttonText.push_back(RE::BSString(Library::Str("yes").c_str()));
		data->buttonText.push_back(RE::BSString(Library::Str("no").c_str()));
		data->callback = RE::make_smart<MessageCallback>(std::move(a_onAnswer));
		data->isCancellable = true;
		data->cancelButtonIndex = 1;
		RE::MessageBoxMenu::QueueMessage(data);
	}

	void InstallSinks()
	{
		static InputSink input;
		static MenuSink  menu;
		if (const auto devices = RE::BSInputDeviceManager::GetSingleton()) {
			devices->AddEventSink(&input);
		}
		RE::UI::GetSingleton()->AddEventSink<RE::MenuOpenCloseEvent>(&menu);
	}
}
