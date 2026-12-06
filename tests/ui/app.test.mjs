// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import assert from "node:assert/strict";
import { describe, test } from "node:test";

import { all, byText, change, click, field, fire, load, one, S, state } from "./harness.mjs";

function opened(overrides) {
	const page = load();
	page.receive(state(overrides));
	return page;
}

function tab(page, key) {
	click(one(page.app, S(key), "button"));
}

function select(page, name) {
	click(one(page.app, name, "span").parentNode);
}

function editing(name, overrides) {
	const page = opened(overrides);
	tab(page, "tabCategories");
	select(page, name);
	return page;
}

function draftNode(page, id) {
	return page.run(`findNode(ui.draft.nodes, ${JSON.stringify(id)})`).node;
}

function searchButton(page) {
	return byText(page.app, S("searchButton"), "button").find(b => b.parentNode.className === "search-bar");
}

function actions(page) {
	return all(page.app, el => el.className === "actions")[0];
}

function rowOf(page, name) {
	return one(all(page.app, el => el.id === "category-list")[0], name, "span").parentNode;
}

function rowButton(page, name, titleKey) {
	const found = all(rowOf(page, name), el => el.tagName === "BUTTON" && el.getAttribute("data-tip") === S(titleKey));
	assert.equal(found.length, 1, `${titleKey} on ${name}`);
	return found[0];
}

function menu(page) {
	return all(page.app, el => el.className === "menu")[0] || null;
}

// the labels "Add condition" offers in a_root, and picking one of them
function conditionChoices(page, root) {
	click(one(root || page.app, S("addCondition"), "button"));
	const labels = all(menu(page), el => el.className.split(" ").includes("menu-item")).map(el => el.children[1].textContent);
	page.run("closeMenu()");
	return labels;
}

function addCondition(page, key, root) {
	click(one(root || page.app, S("addCondition"), "button"));
	click(one(menu(page), S(key), "span").parentNode);
}

function optionCards(page) {
	return all(page.app, el => el.className === "option");
}

function dropdowns(root) {
	return all(root, el => el.className === "dropdown");
}

// opens a dropdown and picks the option reading a_label
function choose(page, dd, label) {
	click(dd);
	click(one(menu(page), label, "span").parentNode);
}

function optionLabels(page, dd) {
	click(dd);
	const labels = all(menu(page), el => el.className.split(" ").includes("menu-item")).map(el => el.children[1].textContent);
	page.run("closeMenu()");
	return labels;
}

function menuItem(page, key) {
	return one(menu(page), S(key), "span").parentNode;
}

function dialog(page) {
	return all(page.app, el => el.className === "dialog")[0] || null;
}

function plain(v) {
	return JSON.parse(JSON.stringify(v));
}

describe("startup", () => {
	test("says ready as soon as the bridge exists", () => {
		const page = load();
		assert.deepEqual(page.ops(), ["ready"]);
	});

	test("keeps polling until Prisma installs the bridge", () => {
		const page = load({ bridge: false });
		assert.equal(page.sent.length, 0);
		assert.equal(page.timers.length, 1);
		assert.equal(page.timers[0].ms, 100);
		page.flush();
		assert.equal(page.sent.length, 0);
		assert.equal(page.timers.length, 1);
		const again = load({ bridge: false });
		again.window.bcRequest = text => again.sent.push(JSON.parse(text));
		again.flush();
		assert.deepEqual(again.ops(), ["ready"]);
	});

	test("stays hidden until the first state arrives", () => {
		const page = load();
		assert.ok(page.app.classList.contains("hidden"));
		page.receive(state());
		assert.ok(!page.app.classList.contains("hidden"));
	});

	test("Escape asks to close; other keys do nothing", () => {
		const page = load();
		page.key("a");
		page.key("Enter");
		assert.deepEqual(page.ops(), ["ready"]);
		page.key("Escape");
		assert.deepEqual(page.last(), { op: "close" });
	});
});

describe("messages from the game", () => {
	test("ignores malformed and unknown messages", () => {
		const page = load();
		page.receive("{not json");
		page.receive({ type: "nonsense" });
		page.receive({});
		assert.ok(page.app.classList.contains("hidden"));
	});

	test("strings replace the fallback of showing keys", () => {
		const page = load({ strings: false });
		page.receive(state());
		assert.equal(byText(page.app, "tabStorages", "button").length, 1);
		page.receive({ type: "strings", strings: { tabStorages: "Kisten" } });
		page.receive(state());
		assert.equal(byText(page.app, "Kisten", "button").length, 1);
		page.receive({ type: "strings" });
		assert.deepEqual(plain(page.g("ui.strings")), {});
	});

	test("a new state replaces the draft unless there are unsaved edits", () => {
		const page = editing("Food");
		const name = field(page.app, S("fieldName"));
		change(name, "Snacks");
		assert.equal(page.g("ui.dirty"), true);
		const changed = state();
		changed.tree.nodes[0].name = "Arms";
		page.receive(changed);
		assert.equal(draftNode(page, "food").name, "Snacks");
		assert.equal(draftNode(page, "weapons").name, "Weapons");
		click(one(page.app, S("revert"), "button"));
		assert.equal(draftNode(page, "weapons").name, "Arms");
		assert.equal(page.g("ui.dirty"), false);
		page.receive(state());
		assert.equal(draftNode(page, "weapons").name, "Weapons");
	});

	test("an error shows in the editor and keeps the draft for fixing", () => {
		const page = editing("Food");
		page.run("ui.dirty = false");
		page.receive({ type: "error", text: "duplicate node id food" });
		assert.equal(page.g("ui.dirty"), true);
		assert.equal(byText(page.app, "duplicate node id food", "div").length, 1);
		page.receive(state());
		assert.equal(byText(page.app, "duplicate node id food", "div").length, 1);
		change(field(page.app, S("fieldName")), "Grub");
		assert.equal(byText(page.app, "duplicate node id food", "div").length, 0);
	});

	test("closed drops any open dialog", () => {
		const page = opened();
		page.run("ui.dialog = { title: 'x', body: 'y', confirm: 'z', onConfirm() {} }; ui.suggest = { parent: '', items: [], filter: '' }; ui.kwPick = { which: 'anyOf' }");
		page.receive({ type: "closed" });
		assert.equal(page.g("ui.dialog || ui.suggest || ui.kwPick"), null);
	});

	test("a toast shows, then clears on its timer", () => {
		const page = opened();
		page.receive({ type: "toast", text: "Stored 3 items." });
		const toast = page.document.getElementById("toast");
		assert.equal(toast.textContent, "Stored 3 items.");
		assert.equal(toast.className, "show");
		page.flush();
		assert.equal(toast.className, "");
	});

	test("deposit mode shows only the deposit actions", () => {
		const page = opened({ mode: "deposit" });
		assert.ok(page.app.classList.contains("deposit"));
		assert.equal(all(page.app, el => el.tagName === "NAV").length, 0);
		assert.equal(byText(page.app, S("depositHelp"), "div").length, 1);
		assert.equal(byText(page.app, S("actionPackUp"), "button").length, 0);
		for (const key of ["actionSortingChest", "actionStoreAll", "actionQuickStore"]) {
			assert.equal(byText(page.app, S(key), "button").length, 1);
		}
		page.receive(state());
		assert.ok(!page.app.classList.contains("deposit"));
	});

	test("deposit mode returns to the storages tab", () => {
		const page = opened();
		tab(page, "tabSettings");
		page.receive(state({ mode: "deposit" }));
		page.receive(state());
		assert.equal(page.g("ui.tab"), "storages");
	});
});

describe("action bar", () => {
	test("each action sends its op, and Escape closes", () => {
		const page = opened();
		for (const [key, op] of [["actionSortingChest", "openSorting"], ["actionStoreAll", "storeAll"], ["actionQuickStore", "quickStore"], ["actionPackUp", "packUp"]]) {
			click(one(actions(page), S(key), "button"));
			assert.deepEqual(page.last(), { op });
		}
		page.key("Escape");
		assert.deepEqual(page.last(), { op: "close" });
	});

	test("pack up only appears while a chest is placed", () => {
		assert.equal(byText(opened({ placed: false }).app, S("actionPackUp"), "button").length, 0);
	});
});

describe("asking before storing", () => {
	test("with the setting on, a store button asks what would move, shows it per storage, and stores on confirm", () => {
		const page = opened({ confirmStore: true });
		click(one(page.app, S("actionStoreAll"), "button"));
		assert.deepEqual(page.last(), { op: "previewStore", kind: "storeAll" });
		page.receive({ type: "storePreview", kind: "storeAll", items: 42, followers: 0, storages: [{ name: "Ingredients", count: 30 }, { name: "Weapons", count: 12 }] });
		assert.equal(byText(dialog(page), S("storePreviewTitle", { count: 42 }), "div").length, 1);
		assert.equal(byText(dialog(page), S("storePreviewLine", { name: "Ingredients", count: 30 }), "div").length, 1);
		assert.equal(byText(dialog(page), S("storePreviewLine", { name: "Weapons", count: 12 }), "div").length, 1);
		click(one(dialog(page), S("storeConfirm"), "button"));
		assert.deepEqual(page.last(), { op: "storeAll" });
		assert.equal(dialog(page), null);
	});

	test("nothing to store, or no followers, says so instead of asking; with the setting off it stores at once", () => {
		const page = opened({ confirmStore: true });
		page.receive({ type: "storePreview", kind: "quickStore", items: 0, followers: 0, storages: [] });
		assert.equal(dialog(page), null);
		assert.equal(page.document.getElementById("toast").textContent, S("storeNothing"));
		page.receive({ type: "storePreview", kind: "storeFollowers", items: 0, followers: 0, storages: [] });
		assert.equal(page.document.getElementById("toast").textContent, S("notifyNoFollowers"));
		const off = opened({ confirmStore: false });
		click(one(all(off.app, el => el.className === "actions")[0], S("actionQuickStore"), "button"));
		assert.deepEqual(off.last(), { op: "quickStore" });
	});

	test("storing from followers names them in the question", () => {
		const page = opened({ confirmStore: true });
		page.receive({ type: "storePreview", kind: "storeFollowers", items: 9, followers: 2, followerNames: "Lydia and Serana", storages: [{ name: "Weapons", count: 9 }] });
		assert.equal(byText(dialog(page), S("storePreviewFollowersTitle", { count: 9, names: "Lydia and Serana" }), "div").length, 1);
	});

	test("the setting shows in Settings and sends changes", () => {
		const page = opened({ confirmStore: true });
		tab(page, "tabSettings");
		const box = one(page.app, S("settingConfirmStore"), "label").children.find(c => c.tagName === "INPUT");
		assert.ok(box.checked);
		change(box, false);
		assert.deepEqual(page.last(), { op: "setConfirmStore", on: false });
	});
});

describe("hotkeys", () => {
	test("each action shows its key or Not set; Set asks the plugin to listen, Clear unbinds", () => {
		const page = opened({ hotkeys: { quickStore: "K" } });
		tab(page, "tabSettings");
		const row = label => one(page.app, S(label), "span").parentNode;
		assert.equal(byText(row("hotkeyQuickStore"), "K", "span").length, 1);
		assert.equal(byText(row("hotkeyStoreAll"), S("hotkeyNone"), "span").length, 1);
		assert.equal(byText(row("hotkeyStoreAll"), S("hotkeyClear"), "button").length, 0);
		click(one(row("hotkeyQuickStore"), S("hotkeyClear"), "button"));
		assert.deepEqual(page.last(), { op: "clearHotkey", action: "quickStore" });
		click(one(row("hotkeyOpen"), S("hotkeySet"), "button"));
		assert.deepEqual(page.last(), { op: "bindHotkey", action: "open" });
		page.receive(state({ hotkeys: { quickStore: "K" }, binding: "open" }));
		assert.equal(byText(row("hotkeyOpen"), S("hotkeyWaiting"), "span").length, 1);
		assert.equal(byText(row("hotkeyOpen"), S("hotkeySet"), "button").length, 0);
	});
});

describe("export and import", () => {
	function settingsPage(overrides) {
		const page = opened(overrides);
		tab(page, "tabSettings");
		return page;
	}

	test("export sends the trimmed name, and asks before replacing one that exists", () => {
		const page = settingsPage();
		const input = all(page.app, el => el.getAttribute("placeholder") === S("exportPlaceholder"))[0];
		input.value = "   ";
		fire(input, "input");
		click(one(page.app, S("exportButton"), "button"));
		assert.notEqual(page.last() && page.last().op, "exportTree");
		input.value = " My setup ";
		fire(input, "input");
		fire(input, "keydown", { key: "Enter" });
		assert.deepEqual(page.last(), { op: "exportTree", name: "My setup" });
		page.receive({ type: "exportExists", name: "My setup" });
		assert.equal(byText(dialog(page), S("exportExistsTitle", { name: "My setup" }), "div").length, 1);
		click(one(dialog(page), S("exportOverwrite"), "button"));
		assert.deepEqual(page.last(), { op: "exportTree", name: "My setup", overwrite: true });
	});

	test("exports are listed and importing one asks first", () => {
		assert.equal(byText(settingsPage().app, S("noExports"), "div").length, 1);
		const page = settingsPage({ exports: [{ id: "My-setup", name: "My setup" }] });
		click(one(one(page.app, "My setup", "span").parentNode, S("importButton"), "button"));
		assert.equal(byText(dialog(page), S("importTitle", { name: "My setup" }), "div").length, 1);
		click(one(dialog(page), S("importConfirm"), "button"));
		assert.deepEqual(page.last(), { op: "importTree", id: "My-setup" });
	});
});

describe("tooltips", () => {
	const mouse = (page, type, target, extra) => (page.document.listeners[type] || []).forEach(fn => fn(Object.assign({ target: target, clientX: 100, clientY: 50 }, extra || {})));
	const box = page => page.document.getElementById("tooltip");

	test("hovering something with a tip shows it after a delay, beside the cursor; leaving hides it", () => {
		const page = opened({ stackCounts: { weapons: 20 } });
		const split = one(one(page.app, "Weapons", "span").parentNode, S("store"), "button");
		mouse(page, "mouseover", split.children[0] || split);
		assert.equal(box(page), null, "nothing until the delay passes");
		page.flush();
		assert.equal(box(page).textContent, S("storeIntoHelp"));
		assert.equal(box(page).className, "show");
		assert.equal(box(page).getAttribute("style"), "left:114px;top:68px");
		mouse(page, "mouseout", split, { relatedTarget: page.app });
		assert.equal(box(page).className, "");
	});

	test("a tip near the right edge opens to the left; moving away before the delay shows nothing", () => {
		const page = opened({ stackCounts: { weapons: 20 } });
		const split = one(one(page.app, "Weapons", "span").parentNode, S("store"), "button");
		mouse(page, "mouseover", split, { clientX: 1800 });
		page.flush();
		assert.equal(box(page).getAttribute("style"), "right:132px;top:68px");
		mouse(page, "mouseover", page.app);
		mouse(page, "mouseover", split);
		mouse(page, "mouseover", page.app);
		page.flush();
		assert.equal(box(page).className, "");
	});
});

describe("coming back after a container menu", () => {
	test("the window reopens on the same tab with the same search and results", () => {
		const page = opened();
		tab(page, "tabSearch");
		const input = page.document.getElementById("search-input");
		input.value = "sword";
		fire(input, "input");
		page.receive({ type: "search", results: [{ storage: "weapons", storageName: "Weapons", form: "Skyrim.esm|0x12EB7", name: "Iron Sword", count: 3 }] });
		page.receive({ type: "closed" });
		page.receive(state());
		assert.equal(page.g("ui.tab"), "search");
		assert.equal(page.document.getElementById("search-input").value, "sword");
		assert.equal(byText(page.app, "Iron Sword (3)", "span").length, 1);
	});
});

describe("dropdowns and menus", () => {
	test("a dropdown lists its options in a menu under it, checks the chosen one, and works with the arrow keys and Enter", () => {
		const page = opened();
		tab(page, "tabSearch");
		const sort = () => dropdowns(page.app)[1];
		sort().getBoundingClientRect = () => ({ left: 40, top: 100, bottom: 130, width: 160 });
		click(sort());
		assert.equal(menu(page).getAttribute("style"), "left:40px;top:130px;min-width:160px");
		const items = () => all(menu(page), el => el.className.split(" ").includes("menu-item"));
		assert.equal(items()[0].children[0].className, "check on");
		assert.ok(items()[0].className.includes("active"));
		for (let i = 0; i < 4; i++) {
			page.key("ArrowDown");
		}
		assert.ok(items()[0].className.includes("active"), "wraps around");
		page.key("ArrowUp");
		page.key("ArrowUp");
		assert.ok(items()[2].className.includes("active"));
		page.key("Enter");
		assert.equal(menu(page), null);
		assert.equal(page.g("ui.searchOpts.sort"), "weight");
		assert.equal(sort().children[0].textContent, S("sortWeight"));
	});

	test("a dropdown near the bottom of the screen opens upwards", () => {
		const page = opened();
		page.window.innerHeight = 400;
		tab(page, "tabSearch");
		const sort = dropdowns(page.app)[1];
		sort.getBoundingClientRect = () => ({ left: 40, top: 360, bottom: 390, width: 160 });
		click(sort);
		assert.equal(menu(page).getAttribute("style"), "left:40px;top:230px;min-width:160px");
	});

	test("the arrow keys skip disabled items in a right-click menu", () => {
		const page = opened();
		tab(page, "tabCategories");
		fire(rowOf(page, "Food"), "mousedown", { button: 2 });
		const items = () => all(menu(page), el => el.className.split(" ").includes("menu-item"));
		page.key("ArrowUp");
		assert.equal(items().findIndex(el => el.className.includes("active")), items().length - 1);
		page.key("ArrowUp");
		assert.ok(!items()[items().length - 2].className.includes("active"), "Promote is disabled on a top-level category");
	});
});

describe("storages tab", () => {
	test("lists the sorting chest and active storage categories, indented by depth", () => {
		const nodes = state().tree.nodes;
		nodes[0].children[0].storage = true;
		const page = opened({ tree: { preset: "x", nodes } });
		const names = all(page.app, el => el.className === "name").map(el => el.textContent);
		assert.deepEqual(names, [S("sortingChestName"), "Weapons", "Bows", S("otherCategory", { name: "weapons" }), "Food"]);
		const bows = one(page.app, "Bows", "span").parentNode;
		assert.equal(bows.getAttribute("style"), "padding-left:32px");
	});

	test("a category with storages below opens all of them at once; its own storage is the Other row after its children", () => {
		const nodes = state().tree.nodes;
		nodes[0].children[0].storage = true;
		nodes[1].storage = false;
		nodes[1].children = [{ id: "food/raw", name: "Raw", storage: true, quickStore: false, match: {}, children: [] }];
		const page = opened({ tree: { preset: "x", nodes } });
		const names = all(page.app, el => el.className === "name").map(el => el.textContent);
		assert.deepEqual(names, [S("sortingChestName"), "Weapons", "Bows", S("otherCategory", { name: "weapons" }), "Food", "Raw"]);
		click(one(page.app, "Weapons", "span").parentNode);
		assert.deepEqual(page.last(), { op: "openBranch", storage: "weapons" });
		assert.equal(all(one(page.app, "Weapons", "span").parentNode, el => el.className.startsWith("twisty"))[0].className, "twisty open");
		click(one(page.app, S("otherCategory", { name: "weapons" }), "span").parentNode);
		assert.deepEqual(page.last(), { op: "open", storage: "weapons" });
		click(one(page.app, "Food", "span").parentNode);
		assert.deepEqual(page.last(), { op: "openBranch", storage: "food" });
		click(one(page.app, "Bows", "span").parentNode);
		assert.deepEqual(page.last(), { op: "open", storage: "weapons/bows" });
		assert.equal(one(page.app, S("otherCategory", { name: "weapons" }), "span").parentNode.getAttribute("style"), "padding-left:32px");
	});

	test("rows show their item counts; a merged row shows its whole branch", () => {
		const nodes = state().tree.nodes;
		nodes[0].children[0].storage = true;
		const page = opened({ tree: { preset: "x", nodes }, counts: { "@sorting": 1, weapons: 5, "weapons/bows": 7, food: 0 } });
		const countIn = name => all(one(page.app, name, "span").parentNode, el => el.className === "meta count")[0].textContent;
		assert.equal(countIn(S("sortingChestName")), S("storageCountOne"));
		assert.equal(countIn("Weapons"), S("storageCount", { count: 12 }));
		assert.equal(countIn("Bows"), S("storageCount", { count: 7 }));
		assert.equal(countIn(S("otherCategory", { name: "weapons" })), S("storageCount", { count: 5 }));
		assert.equal(countIn("Food"), S("storageCount", { count: 0 }));
	});

	test("right-click on a storage with many stacks offers Split, which suggests categories inside it on the categories tab", () => {
		const page = opened({ stackCounts: { weapons: 20, food: 19 } });
		fire(one(page.app, "Food", "span").parentNode, "mousedown", { button: 2 });
		assert.equal(byText(menu(page), S("split"), "span").length, 0);
		assert.ok(fire(one(page.app, "Food", "span").parentNode, "contextmenu").prevented);
		fire(one(page.app, "Weapons", "span").parentNode, "mousedown", { button: 2 });
		click(one(menu(page), S("split"), "span").parentNode);
		assert.equal(page.g("ui.tab"), "categories");
		assert.deepEqual([page.last().op, page.last().parent], ["suggest", "weapons"]);
		assert.equal(byText(dialog(page), S("suggestUnder", { parent: "Weapons" }), "div").length, 1);
	});

	test("right-click on a storage row offers Open, Store and Edit category; a group row opens and stores the whole branch", () => {
		const tree = state().tree;
		tree.nodes[0].children[0].storage = true;
		const page = opened({ tree: tree, editorOpen: false });
		const pick = (row, label) => {
			fire(one(page.app, row, "span").parentNode, "mousedown", { button: 2 });
			click(one(menu(page), label, "span").parentNode);
		};
		pick("Food", S("menuOpen"));
		assert.deepEqual([page.last().op, page.last().storage], ["open", "food"]);
		pick("Food", S("store"));
		assert.deepEqual([page.last().op, page.last().storage, page.last().branch], ["storeInto", "food", false]);
		pick("Weapons", S("menuOpenAll"));
		assert.deepEqual([page.last().op, page.last().storage], ["openBranch", "weapons"]);
		pick("Weapons", S("store"));
		assert.deepEqual([page.last().op, page.last().storage, page.last().branch], ["storeInto", "weapons", true]);
		pick("Bows", S("menuEditCategory"));
		assert.equal(page.g("ui.tab"), "categories");
		assert.equal(page.g("ui.selected"), "weapons/bows");
		assert.equal(page.g("ui.data.editorOpen"), true);
		assert.deepEqual([page.last().op, page.last().open], ["setEditorOpen", true]);
	});

	test("a settings-only refresh, without counts, keeps the counts already shown", () => {
		const page = opened({ counts: { weapons: 5 }, lostAndFound: [{ id: "old", name: "Lost Old", count: 2 }] });
		const settingsOnly = state();
		delete settingsOnly.counts;
		delete settingsOnly.lostAndFound;
		settingsOnly.confirmStore = false;
		page.receive(settingsOnly);
		assert.equal(page.g("ui.data.confirmStore"), false);
		assert.equal(all(one(page.app, "Weapons", "span").parentNode, el => el.className === "meta count")[0].textContent, S("storageCount", { count: 5 }));
		assert.equal(byText(page.app, S("tabLost"), "button").length, 1);
	});

	test("a counts update changes just the storages it names, and the lost storages when it brings them", () => {
		const page = opened({ counts: { weapons: 5, food: 3 }, lostAndFound: [{ id: "old", name: "Lost Old", count: 2 }] });
		page.receive({ type: "counts", counts: { food: 0 }, stackCounts: { food: 0 } });
		const countIn = name => all(one(page.app, name, "span").parentNode, el => el.className === "meta count")[0].textContent;
		assert.equal(countIn("Weapons"), S("storageCount", { count: 5 }));
		assert.equal(countIn("Food"), S("storageCount", { count: 0 }));
		assert.equal(byText(page.app, S("tabLost"), "button").length, 1);
		page.receive({ type: "counts", counts: { old: 0 }, stackCounts: { old: 0 }, lostAndFound: [] });
		assert.equal(byText(page.app, S("tabLost"), "button").length, 0);
	});

	test("Other keeps a name that starts with an acronym as it is", () => {
		const page = opened();
		assert.equal(page.run('otherName("OCF materials")'), "OCF materials");
		assert.equal(page.run('otherName("Food and drink")'), "food and drink");
		assert.equal(page.run('otherName("X")'), "X");
	});

	test("every category row stores into it without opening it; a merged row stores into its whole branch", () => {
		const nodes = state().tree.nodes;
		nodes[0].children[0].storage = true;
		const page = opened({ tree: { preset: "x", nodes } });
		assert.equal(byText(one(page.app, S("sortingChestName"), "span").parentNode, S("store"), "button").length, 0);
		const ev = click(one(one(page.app, "Weapons", "span").parentNode, S("store"), "button"));
		assert.ok(ev.stopped);
		assert.deepEqual(page.last(), { op: "storeInto", storage: "weapons", branch: true });
		click(one(one(page.app, S("otherCategory", { name: "weapons" }), "span").parentNode, S("store"), "button"));
		assert.deepEqual(page.last(), { op: "storeInto", storage: "weapons", branch: false });
		click(one(one(page.app, "Food", "span").parentNode, S("store"), "button"));
		assert.deepEqual(page.last(), { op: "storeInto", storage: "food", branch: false });
	});

	test("the arrow on a merged row folds its children away and the plugin remembers it", () => {
		const nodes = state().tree.nodes;
		nodes[0].children[0].storage = true;
		const page = opened({ tree: { preset: "x", nodes } });
		const twisty = () => all(one(page.app, "Weapons", "span").parentNode, el => el.className.startsWith("twisty"))[0];
		const ev = click(twisty());
		assert.ok(ev.stopped);
		assert.deepEqual(page.last(), { op: "setCollapsed", storage: "weapons", collapsed: true });
		assert.equal(twisty().className, "twisty shut");
		assert.equal(twisty().getAttribute("data-tip"), S("expandHelp"));
		const names = () => all(page.app, el => el.className === "name").map(el => el.textContent);
		assert.deepEqual(names(), [S("sortingChestName"), "Weapons", "Food"]);
		click(twisty());
		assert.deepEqual(page.last(), { op: "setCollapsed", storage: "weapons", collapsed: false });
		assert.deepEqual(names(), [S("sortingChestName"), "Weapons", "Bows", S("otherCategory", { name: "weapons" }), "Food"]);
		const again = opened({ tree: { preset: "x", nodes }, collapsed: ["weapons"] });
		assert.equal(byText(again.app, "Bows", "span").length, 0);
	});

	test("store from followers is in the launcher's actions but not the deposit spell's", () => {
		const page = opened();
		click(one(page.app, S("actionStoreFollowers"), "button"));
		assert.deepEqual(page.last(), { op: "storeFollowers" });
		assert.equal(byText(opened({ mode: "deposit" }).app, S("actionStoreFollowers"), "button").length, 0);
	});

	test("restock is offered once something is kept on hand", () => {
		assert.ok(one(opened().app, S("actionRestock"), "button").disabled);
		const page = opened({ keep: [{ form: "Skyrim.esm|0x3EADD", name: "Potion", count: 5 }] });
		click(one(page.app, S("actionRestock"), "button"));
		assert.deepEqual(page.last(), { op: "restock" });
	});

	test("opening a row asks for that storage", () => {
		const page = opened();
		click(one(page.app, "Weapons", "span").parentNode);
		assert.deepEqual(page.last(), { op: "open", storage: "weapons" });
		click(one(page.app, S("sortingChestMeta"), "span").parentNode);
		assert.deepEqual(page.last(), { op: "open", storage: "@sorting" });
	});

	test("says so when no category owns a storage", () => {
		const page = opened({ tree: { preset: "x", nodes: [{ id: "a", name: "A", storage: false, match: {}, children: [] }] }, inactive: [] });
		assert.equal(byText(page.app, S("noStorages"), "div").length, 1);
	});
});

describe("lost & found tab", () => {
	const lost = [
		{ id: "old/clothing", name: "Clothing (removed)", count: 37 },
		{ id: "gone", name: "Gone (removed)", count: 1 },
	];

	test("appears only while some storage has lost its category", () => {
		assert.equal(byText(opened().app, S("tabLost"), "button").length, 0);
		assert.equal(byText(opened({ lostAndFound: [] }).app, S("tabLost"), "button").length, 0);
		const page = opened({ lostAndFound: lost });
		assert.equal(byText(page.app, S("tabLost"), "button").length, 1);
	});

	test("lists each lost storage with its count; open and move send the storage", () => {
		const page = opened({ lostAndFound: lost });
		tab(page, "tabLost");
		assert.equal(byText(page.app, S("lostHelp"), "div").length, 1);
		const row = one(page.app, "Clothing (removed)", "span").parentNode;
		assert.equal(byText(row, S("lostCount", { count: 37 }), "span").length, 1);
		click(one(row, S("lostOpen"), "button"));
		assert.deepEqual(page.last(), { op: "open", storage: "old/clothing" });
		click(one(row, S("lostMove"), "button"));
		assert.deepEqual(page.last(), { op: "rehome", storage: "old/clothing" });
	});

	test("once nothing is lost, the tab goes away and the view returns to storages", () => {
		const page = opened({ lostAndFound: lost });
		tab(page, "tabLost");
		page.receive(state({ lostAndFound: [] }));
		assert.equal(page.g("ui.tab"), "storages");
		assert.equal(byText(page.app, S("tabLost"), "button").length, 0);
	});

	test("is not offered in deposit mode", () => {
		const page = opened({ mode: "deposit", lostAndFound: lost });
		assert.equal(byText(page.app, S("tabLost"), "button").length, 0);
	});
});

describe("search tab", () => {
	function searching() {
		const page = opened();
		tab(page, "tabSearch");
		return page;
	}

	test("focuses the box, and searches on Enter or the button", () => {
		const page = searching();
		page.flush();
		const input = page.document.getElementById("search-input");
		assert.ok(input.focused);
		input.value = "iron";
		fire(input, "input");
		fire(input, "keydown", { key: "a" });
		assert.notEqual(page.last().op, "search");
		fire(input, "keydown", { key: "Enter" });
		assert.deepEqual(page.last(), { op: "search", query: "iron", enchanted: false, stolen: false, category: "", sort: "name" });
		click(searchButton(page));
		assert.deepEqual(page.last(), { op: "search", query: "iron", enchanted: false, stolen: false, category: "", sort: "name" });
	});

	test("mentions dbg: only when The Curator's Companion has relics to find", () => {
		const page = searching();
		assert.equal(byText(page.app, S("searchHelp"), "div").length, 1);
		const relics = opened({ relicSearch: true });
		tab(relics, "tabSearch");
		assert.equal(byText(relics.app, S("searchHelp") + " " + S("searchHelpRelics"), "div").length, 1);
	});

	test("shows nothing before a search and a message when nothing is found", () => {
		const page = searching();
		assert.equal(page.document.getElementById("results").children.length, 0);
		page.receive({ type: "search", results: [] });
		assert.equal(byText(page.app, S("searchNone"), "div").length, 1);
		page.receive({ type: "search" });
		assert.equal(byText(page.app, S("searchNone"), "div").length, 1);
	});

	test("results show name, count and storage; a row opens its storage", () => {
		const page = searching();
		page.receive({ type: "search", results: [
			{ storage: "weapons", storageName: "Weapons", form: "Skyrim.esm|0x12EB7", name: "Iron Sword", count: 3 },
			{ storage: "@sorting", storageName: "Sorting chest", form: "Skyrim.esm|0x1", name: "Lockpick", count: 1 },
		] });
		assert.equal(byText(page.app, "Iron Sword (3)", "span").length, 1);
		assert.equal(byText(page.app, "Lockpick", "span").length, 1);
		click(one(page.app, "Iron Sword (3)", "span").parentNode);
		assert.deepEqual(page.last(), { op: "open", storage: "weapons" });
	});

	test("filters and sort go with the search and rerun it once something was searched", () => {
		const page = searching();
		const input = page.document.getElementById("search-input");
		input.value = "sword";
		fire(input, "input");
		const box = label => one(page.app, S(label), "label").children.find(c => c.tagName === "INPUT");
		change(box("searchEnchanted"), true);
		assert.notEqual(page.last() && page.last().op, "search", "nothing searched yet, so no rerun");
		click(one(page.document.getElementById("search-input").parentNode, S("searchButton"), "button"));
		assert.deepEqual(page.last(), { op: "search", query: "sword", enchanted: true, stolen: false, category: "", sort: "name" });
		page.receive({ type: "search", results: [], total: 0, stacks: 0 });
		assert.deepEqual(optionLabels(page, dropdowns(page.app)[0]), [S("searchAllStorages"), "Weapons", "Food"]);
		choose(page, dropdowns(page.app)[0], "Weapons");
		assert.equal(page.last().category, "weapons");
		assert.equal(dropdowns(page.app)[0].children[0].textContent, "Weapons");
		choose(page, dropdowns(page.app)[1], S("sortValue"));
		assert.equal(page.last().sort, "value");
		change(box("searchStolen"), true);
		assert.equal(page.last().stolen, true);
	});

	test("results show flags, value and weight; take names the stacks it means; take all asks first", () => {
		const page = searching();
		page.receive({ type: "search", total: 4, stacks: 3, fuzzy: true, results: [
			{ storage: "weapons", storageName: "Weapons", form: "Skyrim.esm|0x12EB7", name: "Iron Sword of Embers", count: 1, value: 120, weight: 9, enchanted: true, stolen: true },
			{ storage: "weapons", storageName: "Weapons", form: "Skyrim.esm|0x12EB7", name: "Iron Sword", count: 2, value: 25, weight: 9 },
		] });
		const row = one(page.app, "Iron Sword of Embers", "span").parentNode;
		assert.equal(byText(row, S("tagEnchanted"), "span").length, 1);
		assert.equal(byText(row, S("tagStolen"), "span").length, 1);
		assert.equal(byText(row, S("tagTempered"), "span").length, 0);
		assert.equal(byText(row, S("searchValueWeight", { value: 120, weight: 9 }), "span").length, 1);
		click(one(row, S("takeAll"), "button"));
		assert.deepEqual(page.last(), { op: "take", storage: "weapons", form: "Skyrim.esm|0x12EB7", count: 1, name: "Iron Sword of Embers", enchanted: true, tempered: false, stolen: true });
		assert.equal(byText(page.app, S("searchFuzzy"), "span").length, 1);
		assert.equal(byText(page.app, S("searchShowing", { shown: 2, stacks: 3 }), "span").length, 1);
		click(one(page.app, S("takeAllResults", { count: 4 }), "button"));
		assert.notEqual(page.last().op, "takeAllResults");
		click(one(dialog(page), S("take"), "button"));
		assert.deepEqual(page.last(), { op: "takeAllResults" });
	});

	test("take sends the chosen count, clamped to what is there; All takes everything", () => {
		const page = searching();
		page.receive({ type: "search", results: [{ storage: "weapons", storageName: "Weapons", form: "Skyrim.esm|0x12EB7", name: "Iron Sword", count: 3 }] });
		const row = one(page.app, "Iron Sword (3)", "span").parentNode;
		const qty = all(row, el => el.tagName === "INPUT")[0];
		const take = one(row, S("take"), "button");
		let ev = click(take);
		assert.ok(ev.stopped);
		assert.deepEqual(page.last(), { op: "take", storage: "weapons", form: "Skyrim.esm|0x12EB7", count: 1, name: "Iron Sword", enchanted: false, tempered: false, stolen: false });
		for (const [typed, want] of [["2", 2], ["99", 3], ["0", 1], ["-4", 1], ["x", 1]]) {
			qty.value = typed;
			fire(qty, "input");
			click(take);
			assert.equal(page.last().count, want, `typed ${typed}`);
		}
		assert.ok(click(qty).stopped);
		click(one(row, S("takeAll"), "button"));
		assert.equal(page.last().count, 3);
	});

	test("a new search forgets the counts chosen for the last one", () => {
		const page = searching();
		page.run("ui.takeCounts = { 'a|b': 2 }");
		click(searchButton(page));
		assert.deepEqual(plain(page.g("ui.takeCounts")), {});
	});
});

describe("categories tab: the list", () => {
	test("lists every category with storage, quick and mod tags; inactive ones are marked", () => {
		const page = opened();
		tab(page, "tabCategories");
		assert.ok(!rowOf(page, "Weapons").className.includes("inactive"));
		assert.ok(rowOf(page, "Bows").className.includes("inactive"));
		assert.ok(rowOf(page, "Museum").className.includes("inactive"));
		assert.equal(byText(rowOf(page, "Food"), S("tagQuick"), "span").length, 1);
		assert.equal(byText(rowOf(page, "Museum"), S("tagOptional"), "span").length, 1);
		assert.equal(byText(rowOf(page, "Weapons"), S("tagStorage"), "span").length, 1);
		assert.equal(byText(page.app, S("categoriesHint"), "div").length, 1);
		assert.equal(byText(page.app, S("editorHelp"), "div").length, 1);
	});

	test("the editor flyout opens and closes, and asks the plugin to remember", () => {
		const page = opened({ editorOpen: false });
		tab(page, "tabCategories");
		assert.equal(page.document.getElementById("editor"), null);
		const toggle = all(page.app, el => el.className === "flyout-toggle")[0];
		assert.equal(toggle.getAttribute("data-tip"), S("editorShow"));
		click(toggle);
		assert.deepEqual(page.last(), { op: "setEditorOpen", open: true });
		assert.ok(page.document.getElementById("editor"));
		click(all(page.app, el => el.className === "flyout-toggle")[0]);
		assert.deepEqual(page.last(), { op: "setEditorOpen", open: false });
		assert.equal(page.document.getElementById("editor"), null);
	});

	test("selecting a category keeps the list where it was scrolled", () => {
		const page = opened();
		tab(page, "tabCategories");
		page.document.getElementById("category-list").scrollTop = 140;
		click(rowOf(page, "Food"));
		assert.equal(page.g("ui.selected"), "food");
		assert.equal(page.document.getElementById("category-list").scrollTop, 140);
		assert.ok(!page.document.getElementById("node-food").scrolled);
		assert.equal(field(page.app, S("fieldName")).value, "Food");
	});

	test("double-click opens and closes the editor", () => {
		const page = opened({ editorOpen: false });
		tab(page, "tabCategories");
		fire(rowOf(page, "Weapons"), "dblclick");
		assert.deepEqual(page.last(), { op: "setEditorOpen", open: true });
		assert.ok(page.document.getElementById("editor"));
		fire(rowOf(page, "Weapons"), "dblclick");
		assert.deepEqual(page.last(), { op: "setEditorOpen", open: false });
		assert.equal(page.document.getElementById("editor"), null);
	});

	test("right-click opens a menu whose checkmarks turn storage, quick store and craft on and off", () => {
		const page = opened();
		tab(page, "tabCategories");
		const ev = fire(rowOf(page, "Weapons"), "mousedown", { button: 2, clientX: 300, clientY: 200 });
		assert.ok(ev.prevented);
		assert.equal(page.g("ui.selected"), "weapons");
		assert.equal(menu(page).getAttribute("style"), "left:300px;top:200px");
		assert.equal(menuItem(page, "menuStorage").children[0].className, "check on");
		assert.equal(menuItem(page, "menuQuickStore").children[0].className, "check");
		assert.equal(byText(menu(page), S("split"), "span").length, 0);
		click(menuItem(page, "menuQuickStore"));
		assert.equal(menu(page), null);
		assert.equal(draftNode(page, "weapons").quickStore, true);
		assert.equal(page.g("ui.dirty"), true);
		fire(rowOf(page, "Weapons"), "mousedown", { button: 2 });
		click(menuItem(page, "menuCraft"));
		assert.equal(draftNode(page, "weapons").crafting, true);
		fire(rowOf(page, "Weapons"), "mousedown", { button: 2 });
		click(menuItem(page, "menuStorage"));
		assert.equal(draftNode(page, "weapons").storage, false);
	});

	test("the menu closes on Escape or a click outside it, without closing the window", () => {
		const page = opened();
		tab(page, "tabCategories");
		fire(rowOf(page, "Food"), "mousedown", { button: 2 });
		page.key("Escape");
		assert.equal(menu(page), null);
		assert.notEqual(page.last().op, "close");
		fire(rowOf(page, "Food"), "mousedown", { button: 2 });
		fire(all(page.app, el => el.className === "menu-backdrop")[0], "mousedown");
		assert.equal(menu(page), null);
		page.run("lastEscape = 0");
		page.key("Escape");
		assert.equal(page.last().op, "close");
	});

	test("the menu offers Split on a storage with many stacks", () => {
		const page = opened({ stackCounts: { food: 25 } });
		tab(page, "tabCategories");
		fire(rowOf(page, "Food"), "mousedown", { button: 2 });
		click(one(menu(page), S("split"), "span").parentNode);
		assert.equal(page.g("ui.suggest.parent"), "food");
	});

	test("Promote moves a category out of its parent to just after it; top-level ones cannot", () => {
		const page = opened();
		tab(page, "tabCategories");
		fire(rowOf(page, "Food"), "mousedown", { button: 2 });
		assert.ok(menuItem(page, "menuPromote").className.includes("disabled"));
		click(menuItem(page, "menuPromote"));
		assert.notEqual(menu(page), null);
		fire(rowOf(page, "Bows"), "mousedown", { button: 2 });
		click(menuItem(page, "menuPromote"));
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["weapons", "weapons/bows", "food", "museum"]);
		assert.deepEqual(plain(draftNode(page, "weapons").children), []);
		assert.equal(page.g("ui.dirty"), true);
	});

	test("Move to lists every other place, and moves the category to the end of the one picked", () => {
		const page = opened();
		tab(page, "tabCategories");
		fire(rowOf(page, "Weapons"), "mousedown", { button: 2 });
		click(menuItem(page, "menuMoveTo"));
		assert.equal(byText(dialog(page), S("moveToTitle", { name: "Weapons" }), "div").length, 1);
		assert.equal(byText(dialog(page), S("moveToTop"), "span").length, 0);
		assert.equal(byText(dialog(page), "Bows", "span").length, 0);
		assert.equal(byText(dialog(page), "Weapons", "span").length, 0);
		click(one(dialog(page), "Museum", "span").parentNode);
		assert.equal(dialog(page), null);
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["food", "museum"]);
		assert.deepEqual(plain(draftNode(page, "museum").children.map(n => n.id)), ["weapons"]);
		assert.equal(page.g("ui.selected"), "weapons");

		fire(rowOf(page, "Bows"), "mousedown", { button: 2 });
		click(menuItem(page, "menuMoveTo"));
		assert.equal(byText(dialog(page), "Weapons", "span").length, 0);
		click(one(dialog(page), S("moveToTop"), "span").parentNode);
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["food", "museum", "weapons/bows"]);
	});

	test("move buttons on the rows reorder siblings, and are disabled at the ends", () => {
		const page = opened();
		tab(page, "tabCategories");
		assert.ok(rowButton(page, "Weapons", "moveUp").disabled);
		assert.ok(rowButton(page, "Museum", "moveDown").disabled);
		assert.ok(rowButton(page, "Bows", "moveUp").disabled && rowButton(page, "Bows", "moveDown").disabled);
		const ev = click(rowButton(page, "Weapons", "moveDown"));
		assert.ok(ev.stopped);
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["food", "weapons", "museum"]);
		click(rowButton(page, "Museum", "moveUp"));
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["food", "museum", "weapons"]);
		assert.equal(page.g("ui.selected"), null);
	});

	test("undo and redo step through changes back to the last save, by button or Ctrl+Z / Ctrl+Y", () => {
		const page = opened();
		tab(page, "tabCategories");
		const button = key => one(page.app, S(key), "button");
		const keys = extra => (page.document.listeners.keydown || []).forEach(fn => fn(Object.assign({ target: page.app, ctrlKey: true }, extra)));
		assert.ok(button("undo").disabled && button("redo").disabled);
		click(rowButton(page, "Weapons", "moveDown"));
		fire(rowOf(page, "Food"), "mousedown", { button: 2 });
		click(menuItem(page, "menuStorage"));
		assert.equal(draftNode(page, "food").storage, false);
		click(button("undo"));
		assert.equal(draftNode(page, "food").storage, true);
		assert.equal(page.g("ui.dirty"), true);
		keys({ key: "z" });
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["weapons", "food", "museum"]);
		assert.equal(page.g("ui.dirty"), false);
		assert.deepEqual(page.last(), { op: "setDirty", on: false });
		assert.ok(button("undo").disabled);
		keys({ key: "y" });
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["food", "weapons", "museum"]);
		keys({ key: "Z", shiftKey: true });
		assert.equal(draftNode(page, "food").storage, false);
		assert.ok(button("redo").disabled);
		keys({ key: "z", target: { tagName: "INPUT" } });
		assert.equal(draftNode(page, "food").storage, false, "typing in a field keeps its own undo");
		click(button("revert"));
		assert.ok(button("undo").disabled && button("redo").disabled);
	});

	test("a new change after undo drops what could be redone", () => {
		const page = opened();
		tab(page, "tabCategories");
		click(rowButton(page, "Weapons", "moveDown"));
		click(one(page.app, S("undo"), "button"));
		click(rowButton(page, "Museum", "moveUp"));
		assert.ok(one(page.app, S("redo"), "button").disabled);
	});

	test("leaving Categories with unsaved changes asks Save or Later", () => {
		const page = opened();
		tab(page, "tabCategories");
		tab(page, "tabSettings");
		assert.equal(page.g("ui.tab"), "settings", "nothing to ask about");
		tab(page, "tabCategories");
		click(rowButton(page, "Weapons", "moveDown"));
		assert.deepEqual(page.last(), { op: "setDirty", on: true });
		tab(page, "tabStorages");
		assert.equal(page.g("ui.tab"), "categories");
		assert.equal(byText(dialog(page), S("unsavedTitle"), "div").length, 1);
		click(one(dialog(page), S("later"), "button"));
		assert.equal(page.g("ui.tab"), "storages");
		assert.equal(page.g("ui.dirty"), true);
		tab(page, "tabCategories");
		tab(page, "tabSearch");
		click(one(dialog(page), S("save"), "button"));
		assert.equal(page.g("ui.tab"), "search");
		assert.equal(page.sent.filter(m => m.op === "saveTree").length, 1);
		assert.equal(page.g("ui.dirty"), false);
	});

	test("closing with unsaved changes asks too; Escape from the plugin or the page dismisses the question", () => {
		const page = opened();
		tab(page, "tabCategories");
		click(rowButton(page, "Weapons", "moveDown"));
		page.key("Escape");
		assert.equal(byText(dialog(page), S("unsavedTitle"), "div").length, 1);
		assert.notEqual(page.last().op, "close");
		page.run("lastEscape = 0");
		page.receive({ type: "escape" });
		assert.equal(dialog(page), null);
		page.key("Escape");
		assert.equal(dialog(page), null, "the same key press reported twice counts once");
		page.run("lastEscape = 0");
		page.key("Escape");
		click(one(dialog(page), S("later"), "button"));
		assert.equal(page.last().op, "close");
		assert.equal(page.g("ui.dirty"), true);
	});

	test("Shift-click on a move button sends the category to the top or bottom", () => {
		const page = opened();
		tab(page, "tabCategories");
		fire(rowButton(page, "Weapons", "moveDown"), "click", { shiftKey: true });
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["food", "museum", "weapons"]);
		fire(rowButton(page, "Weapons", "moveUp"), "click", { shiftKey: true });
		assert.deepEqual(plain(page.g("ui.draft.nodes.map(n => n.id)")), ["weapons", "food", "museum"]);
	});

	test("delete on a row asks in a dialog, then removes the category with its children", () => {
		const page = opened();
		tab(page, "tabCategories");
		click(rowOf(page, "Bows"));
		click(rowButton(page, "Weapons", "delete"));
		assert.equal(byText(dialog(page), S("deleteTitle", { name: "Weapons" }), "div").length, 1);
		assert.equal(byText(dialog(page), S("deleteWarning"), "div").length, 1);
		click(one(dialog(page), S("cancel"), "button"));
		assert.equal(dialog(page), null);
		assert.ok(draftNode(page, "weapons"));
		click(rowButton(page, "Weapons", "delete"));
		click(one(dialog(page), S("deleteConfirm"), "button"));
		assert.equal(page.run(`findNode(ui.draft.nodes, "weapons")`), null);
		assert.equal(page.g("ui.selected"), null);
		assert.equal(page.g("ui.dirty"), true);
	});

	test("a preset is applied only after confirming in a dialog", () => {
		const page = opened();
		tab(page, "tabCategories");
		const pick = dropdowns(page.app)[0];
		assert.equal(pick.children[0].textContent, "Vanilla");
		choose(page, pick, "OCF");
		assert.equal(byText(page.app, "OCF keywords", "div").length, 1);
		click(one(page.app, S("presetApply"), "button"));
		assert.equal(one(page.app, S("presetApply"), "button").textContent, S("presetApply"));
		assert.equal(byText(dialog(page), S("presetDialogTitle", { name: "OCF" }), "div").length, 1);
		assert.equal(byText(dialog(page), S("presetWarning"), "div").length, 1);
		click(one(dialog(page), S("presetConfirm"), "button"));
		assert.deepEqual(page.last(), { op: "applyPreset", id: "ocf" });
		assert.equal(dialog(page), null);
	});

	test("save and revert are disabled until something changes; save sends the draft", () => {
		const page = editing("Food");
		assert.ok(one(page.app, S("save"), "button").disabled);
		assert.ok(one(page.app, S("revert"), "button").disabled);
		change(field(page.app, S("fieldName")), "Snacks");
		click(one(page.app, S("save"), "button"));
		const msg = page.last();
		assert.equal(msg.op, "saveTree");
		assert.equal(msg.tree.nodes[1].name, "Snacks");
		assert.equal(page.g("ui.dirty"), false);
	});

	test("adding a blank category gives unique ids, selects it and brings it into view", () => {
		const page = opened();
		tab(page, "tabCategories");
		for (let i = 0; i < 2; i++) {
			click(one(page.app, S("addTopLevel"), "button"));
			click(one(dialog(page), S("suggestBlank"), "button"));
		}
		const nodes = page.g("ui.draft.nodes");
		assert.equal(nodes.length, 5);
		assert.notEqual(nodes[3].id, nodes[4].id);
		assert.equal(page.g("ui.selected"), nodes[4].id);
		assert.equal(nodes[4].name, S("newCategory"));
		assert.ok(page.document.getElementById("node-" + nodes[4].id).scrolled);
		click(rowButton(page, S("newCategory") === nodes[4].name ? "Food" : "Food", "addChild"));
		assert.equal(byText(dialog(page), S("suggestUnder", { parent: "Food" }), "div").length, 1);
		click(one(dialog(page), S("suggestBlank"), "button"));
		assert.equal(draftNode(page, "food").children.length, 1);
		assert.equal(page.g("ui.dirty"), true);
	});

	test("adding asks for suggestions with the unsaved draft and shows that they are coming", () => {
		const page = editing("Food");
		change(field(page.app, S("fieldName")), "Snacks");
		click(rowButton(page, "Snacks", "addChild"));
		const req = page.last();
		assert.equal(req.op, "suggest");
		assert.equal(req.parent, "food");
		assert.equal(req.tree.nodes[1].name, "Snacks");
		assert.equal(byText(dialog(page), S("suggestPending"), "div").length, 1);
		click(one(dialog(page), S("cancel"), "button"));
		click(one(page.app, S("addTopLevel"), "button"));
		assert.deepEqual([page.last().op, page.last().parent], ["suggest", ""]);
		assert.equal(byText(dialog(page), S("suggestTitle"), "div").length, 1);
	});

	test("choosing a suggestion adds it with its rule, selected, and closes the dialog", () => {
		const page = editing("Weapons");
		click(rowButton(page, "Weapons", "addChild"));
		const items = [
			{ name: "Polearms", source: "B.O.O.B.I.E.S.", count: 214, owned: 3, match: { keywords: { anyOf: ["BoobiesWeapTypeSpear"] } } },
			{ name: "Daggers", source: "Mod icons", count: 12, match: { weaponType: ["Dagger"] } },
		];
		page.receive({ type: "suggestions", parent: "weapons", items });
		const count = one(dialog(page), S("suggestCount", { owned: 3, count: 214 }), "span");
		assert.equal(count.getAttribute("data-tip"), S("suggestCountHelp"));
		assert.equal(byText(dialog(page), S("suggestCount", { owned: 0, count: 12 }), "span").length, 1);
		assert.equal(byText(dialog(page), "Mod icons", "span").length, 1);
		click(one(dialog(page), "Polearms", "span").parentNode);
		const added = draftNode(page, "weapons").children[1];
		assert.equal(added.name, "Polearms");
		assert.deepEqual(plain(added.match), items[0].match);
		assert.notEqual(added.match, items[0].match);
		assert.equal(page.g("ui.selected"), added.id);
		assert.equal(dialog(page), null);
		assert.equal(field(page.app, S("fieldName")).value, "Polearms");
	});

	test("nested suggestions show the category they sit under, and the added category keeps just its name", () => {
		const page = editing("Weapons");
		click(one(page.app, S("addTopLevel"), "button"));
		page.receive({ type: "suggestions", parent: "", items: [
			{ name: "Falmer", context: "Weapons", source: "Detailed vanilla", count: 30, match: { formType: "Weapon" } },
			{ name: "Falmer", context: "Armor", source: "Detailed vanilla", count: 25, match: { formType: "Armor" } },
			{ name: "Keys", context: "", source: "Vanilla", count: 9, match: { formType: "Key" } },
		] });
		const rows = all(page.document.getElementById("suggestion-list"), el => el.className === "name").map(el => el.textContent);
		assert.deepEqual(rows, ["Falmer (Weapons)", "Falmer (Armor)", "Keys"]);
		const filter = all(page.app, el => el.getAttribute("placeholder") === S("suggestFilter"))[0];
		filter.value = "armor";
		fire(filter, "input");
		const falmerArmor = all(page.document.getElementById("suggestion-list"), el => el.className === "name")[0];
		assert.equal(falmerArmor.textContent, "Falmer (Armor)");
		click(falmerArmor.parentNode);
		assert.equal(page.g("ui.draft.nodes")[3].name, "Falmer");
	});

	test("the filter narrows suggestions by name or source, and says when nothing is left", () => {
		const page = opened();
		tab(page, "tabCategories");
		click(one(page.app, S("addTopLevel"), "button"));
		page.receive({ type: "suggestions", parent: "", items: [
			{ name: "Rings", source: "Vanilla", count: 30, match: {} },
			{ name: "Pauldrons", source: "B.O.O.B.I.E.S.", count: 9, match: {} },
		] });
		const filter = all(page.app, el => el.getAttribute("placeholder") === S("suggestFilter"))[0];
		const names = () => all(page.document.getElementById("suggestion-list"), el => el.className === "name").map(el => el.textContent);
		assert.deepEqual(names(), ["Rings", "Pauldrons"]);
		filter.value = "PAUL";
		fire(filter, "input");
		assert.deepEqual(names(), ["Pauldrons"]);
		filter.value = "vanilla";
		fire(filter, "input");
		assert.deepEqual(names(), ["Rings"]);
		filter.value = "zzz";
		fire(filter, "input");
		assert.equal(byText(page.app, S("suggestNone"), "div").length, 1);
	});

	test("suggestions for another spot are ignored; errors show; an empty answer says so", () => {
		const page = editing("Weapons");
		click(rowButton(page, "Weapons", "addChild"));
		page.receive({ type: "suggestions", parent: "food", items: [{ name: "Bread", source: "x", count: 1, match: {} }] });
		assert.equal(byText(page.app, "Bread", "span").length, 0);
		page.receive({ type: "suggestions", parent: "weapons", pending: true });
		assert.equal(byText(page.app, S("suggestPending"), "div").length, 1);
		page.receive({ type: "suggestions", parent: "weapons", items: [], error: "bad tree" });
		assert.equal(byText(page.app, "bad tree", "div").length, 1);
		assert.equal(byText(page.app, S("suggestNone"), "div").length, 1);
	});
});

describe("categories tab: the rule editor", () => {
	test("quick store and crafting show dimmed on categories that inherit them, naming where from", () => {
		const page = editing("Bows");
		const tags = name => all(rowOf(page, name), el => el.className.startsWith("tag")).map(el => el.className + ":" + el.textContent);
		assert.deepEqual(tags("Bows").filter(x => x.indexOf(S("tagQuick")) >= 0 || x.indexOf(S("tagCraft")) >= 0), []);
		const weapons = page.g("ui.draft.nodes")[0];
		weapons.quickStore = true;
		weapons.crafting = true;
		page.run("render()");
		assert.ok(tags("Weapons").includes("tag:" + S("tagQuick")));
		assert.ok(tags("Bows").includes("tag inherited:" + S("tagQuick")));
		assert.ok(tags("Bows").includes("tag inherited:" + S("tagCraft")));
		assert.equal(all(rowOf(page, "Bows"), el => el.className === "tag inherited")[0].getAttribute("data-tip"), S("tagInheritedHelp", { name: "Weapons" }));
		assert.equal(byText(page.app, S("inheritedFrom", { name: "Weapons" }), "div").length, 2);
	});

	test("priority edits the node and shows on its row when it is not 0", () => {
		const page = editing("Food");
		const input = field(page.app, S("fieldPriority"));
		assert.equal(input.value, "0");
		assert.equal(all(rowOf(page, "Food"), el => el.className === "tag" && el.textContent === "+2").length, 0);
		change(input, "2");
		assert.equal(draftNode(page, "food").priority, 2);
		assert.equal(all(rowOf(page, "Food"), el => el.className === "tag" && el.textContent === "+2").length, 1);
		change(field(page.app, S("fieldPriority")), "-1");
		assert.equal(all(rowOf(page, "Food"), el => el.className === "tag" && el.textContent === "-1").length, 1);
		change(field(page.app, S("fieldPriority")), "soon");
		assert.equal(draftNode(page, "food").priority, 0);
	});

	test("name, storage and quick store edit the node", () => {
		const page = editing("Food");
		change(field(page.app, S("fieldName")), "  Snacks ");
		assert.equal(draftNode(page, "food").name, "Snacks");
		change(field(page.app, S("fieldName")), "   ");
		assert.equal(draftNode(page, "food").name, "Snacks");
		change(field(page.app, S("fieldOwnsStorage")), false);
		change(field(one(page.app, S("nodeTitle"), "div").parentNode, S("fieldQuickStore")), false);
		assert.equal(draftNode(page, "food").storage, false);
		assert.equal(draftNode(page, "food").quickStore, false);
		const crafting = field(one(page.app, S("nodeTitle"), "div").parentNode, S("fieldCrafting"));
		assert.equal(crafting.checked, false);
		change(crafting, true);
		assert.equal(draftNode(page, "food").crafting, true);
	});

	test("the crafting help follows the settings file's reach, the same cell or location by default", () => {
		const keys = ["craftingHelpCell", "craftingHelpLocation", "craftingHelpAnywhere"];
		for (const [reach, shown] of [[0, 0], [1, 1], [2, 2], [undefined, 1]]) {
			const page = editing("Food", { craftingReach: reach });
			assert.deepEqual(keys.map(k => byText(page.app, S(k), "span").length), keys.map((_, i) => (i === shown ? 1 : 0)), `reach ${reach}`);
		}
	});

	test("item type checkboxes add and remove types; the empty list is removed", () => {
		const page = editing("Food");
		const box = label => one(field(page.app, S("fieldFormType")), S(label), "label").children.find(c => c.tagName === "INPUT");
		assert.ok(box("typePotion").checked);
		change(box("typeIngredient"), true);
		assert.deepEqual(plain(draftNode(page, "food").match.formType), ["Potion", "Ingredient"]);
		change(box("typePotion"), false);
		change(box("typeIngredient"), false);
		assert.equal("formType" in draftNode(page, "food").match, false);
	});

	test("type-specific conditions are offered only where they can apply, including through a parent's type", () => {
		const food = editing("Food");
		assert.equal(byText(food.app, S("fieldAlchemyType"), "label").length, 1, "set, so shown");
		const offered = conditionChoices(food);
		assert.ok(!offered.includes(S("fieldWeaponType")) && !offered.includes(S("fieldSlots")));
		assert.ok(offered.includes(S("fieldWeight")));
		const nodes = state().tree.nodes;
		delete nodes[0].children[0].match.weaponType;
		nodes[0].children[0].match.formType = undefined;
		const bows = editing("Bows", { tree: { preset: "x", nodes } });
		assert.ok(conditionChoices(bows).includes(S("fieldWeaponType")), "Weapons above it limits it to weapons");
		const museum = editing("Museum");
		const any = conditionChoices(museum);
		for (const key of ["fieldArmorType", "fieldWeaponType", "fieldAlchemyType", "fieldBookType", "fieldSlots"]) {
			assert.ok(!any.includes(S(key)), key);
		}
	});

	test("a type-specific field stays visible while it has a value, even without the type", () => {
		const nodes = state().tree.nodes;
		nodes[2].match = { armorType: ["Heavy"], slots: [32] };
		const page = editing("Museum", { tree: { preset: "x", nodes } });
		assert.equal(byText(page.app, S("fieldArmorType"), "label").length, 1);
		assert.equal(byText(page.app, S("fieldSlots"), "label").length, 1);
	});

	test("keyword fields split on commas, trim, drop empties and remove empty sets", () => {
		const page = editing("Food");
		change(field(page.app, S("fieldKeywordsAny")), " A, B ,,C ");
		assert.deepEqual(plain(draftNode(page, "food").match.keywords), { anyOf: ["A", "B", "C"] });
		change(field(page.app, S("fieldKeywordsNone")), "D");
		assert.deepEqual(plain(draftNode(page, "food").match.keywords), { anyOf: ["A", "B", "C"], noneOf: ["D"] });
		change(field(page.app, S("fieldKeywordsAny")), "");
		change(field(page.app, S("fieldKeywordsNone")), " , ");
		assert.equal("keywords" in draftNode(page, "food").match, false);
	});

	test("a bare keyword list is shown and edited as all-of", () => {
		const nodes = state().tree.nodes;
		nodes[1].match.keywords = ["X", "Y"];
		const page = editing("Food", { tree: { preset: "x", nodes } });
		assert.equal(field(page.app, S("fieldKeywordsAll")).value, "X, Y");
		change(field(page.app, S("fieldKeywordsAny")), "Z");
		assert.deepEqual(plain(draftNode(page, "food").match.keywords), { allOf: ["X", "Y"], anyOf: ["Z"] });
	});

	test("slots accept only numbers 30 to 61 and keep allOf/noneOf", () => {
		const nodes = state().tree.nodes;
		nodes[2].match = { formType: ["Armor"], slots: { allOf: [46, 49] } };
		const page = editing("Museum", { tree: { preset: "x", nodes } });
		change(field(page.app, S("fieldSlots")), "32, 29, 62, abc, 61");
		assert.deepEqual(plain(draftNode(page, "museum").match.slots), { allOf: [46, 49], anyOf: [32, 61] });
		change(field(page.app, S("fieldSlots")), "");
		assert.deepEqual(plain(draftNode(page, "museum").match.slots), { allOf: [46, 49] });
	});

	test("only conditions with a value show; an added one stays until removed, and removing clears it", () => {
		const page = editing("Food");
		assert.equal(byText(page.app, S("fieldWeight"), "label").length, 0);
		addCondition(page, "fieldWeight");
		assert.equal(byText(page.app, S("fieldWeight"), "label").length, 1);
		assert.equal("weight" in draftNode(page, "food").match, false);
		assert.ok(!conditionChoices(page).includes(S("fieldWeight")));
		const remove = () => all(one(page.app, S("fieldWeight"), "label").parentNode, el => el.getAttribute("data-tip") === S("removeCondition"))[0];
		click(remove());
		assert.equal(byText(page.app, S("fieldWeight"), "label").length, 0);
		const nodes = state().tree.nodes;
		nodes[1].match.stolen = false;
		const set = editing("Food", { tree: { preset: "x", nodes } });
		const stolen = one(set.app, S("fieldStolen"), "label").parentNode;
		click(all(stolen, el => el.getAttribute("data-tip") === S("removeCondition"))[0]);
		assert.equal("stolen" in draftNode(set, "food").match, false);
		assert.equal(byText(set.app, S("fieldStolen"), "label").length, 0);
	});

	test("Add option adds a card of conditions that is enough on its own; removing the last option drops the list", () => {
		const page = editing("Food");
		assert.equal(optionCards(page).length, 0);
		click(one(page.app, S("addOption"), "button"));
		assert.deepEqual(plain(draftNode(page, "food").match.anyOf), [{}]);
		assert.equal(byText(page.app, S("optionsTitle"), "div").length, 1);
		const card = () => optionCards(page)[0];
		assert.equal(byText(card(), S("optionTitle", { n: 1 }), "span").length, 1);
		assert.equal(byText(card(), S("fieldKeywords"), "label").length, 0, "an option shows only what is set");
		addCondition(page, "fieldKeywords", card());
		change(field(card(), S("fieldKeywordsAny")), "X, Y");
		assert.deepEqual(plain(draftNode(page, "food").match.anyOf), [{ keywords: { anyOf: ["X", "Y"] } }]);
		click(one(page.app, S("addOption"), "button"));
		assert.equal(optionCards(page).length, 2);
		assert.equal(byText(page.app, S("optionOr"), "div").length, 1);
		click(all(optionCards(page)[1], el => el.getAttribute("data-tip") === S("removeOption"))[0]);
		click(all(card(), el => el.getAttribute("data-tip") === S("removeOption"))[0]);
		assert.equal("anyOf" in draftNode(page, "food").match, false);
		assert.equal(optionCards(page).length, 0);
	});

	test("existing alternatives open as cards; one with options of its own is read-only", () => {
		const nodes = state().tree.nodes;
		nodes[2].match = { anyOf: [{ keywords: ["A"] }, { slots: [46], anyOf: [{ slots: [49] }] }] };
		const page = editing("Museum", { tree: { preset: "x", nodes } });
		const cards = optionCards(page);
		assert.equal(cards.length, 2);
		assert.equal(field(cards[0], S("fieldKeywordsAll")).value, "A");
		assert.equal(byText(cards[1], S("optionNested"), "div").length, 1);
		assert.equal(byText(cards[1], S("addCondition"), "button").length, 0);
	});

	test("the keyword picker adds to the option it was opened from, and the summary previews an option as you type", () => {
		const nodes = state().tree.nodes;
		nodes[2].match = { anyOf: [{ keywords: ["A"] }, { keywords: ["B"] }] };
		const page = editing("Museum", { tree: { preset: "x", nodes } });
		const second = () => optionCards(page)[1];
		click(all(field(second(), S("fieldKeywordsAny")).parentNode, el => el.tagName === "BUTTON" && el.textContent === "+")[0]);
		page.receive({ type: "playerItems", items: [{ form: "Skyrim.esm|0x1", name: "Rock", count: 1 }] });
		click(one(dialog(page), "Rock", "span").parentNode);
		page.receive({ type: "itemKeywords", form: "Skyrim.esm|0x1", name: "Rock", keywords: ["K"] });
		click(one(dialog(page), "K", "span").parentNode);
		assert.deepEqual(plain(draftNode(page, "museum").match.anyOf), [{ keywords: ["A"] }, { keywords: { anyOf: ["K"], allOf: ["B"] } }]);
		const any = field(optionCards(page)[0], S("fieldKeywordsAny"));
		any.value = "Z";
		fire(any, "input");
		assert.ok(page.document.getElementById("match-summary").textContent.includes("Z"));
		assert.deepEqual(plain(draftNode(page, "museum").match.anyOf[0]), { keywords: ["A"] }, "typing alone leaves the rule");
	});

	test("ranges take min and max as numbers, and clearing both removes the range", () => {
		const page = editing("Food");
		addCondition(page, "fieldWeight");
		const inputs = () => one(page.app, S("fieldWeight"), "label").parentNode.children.filter(c => c.tagName === "INPUT");
		change(inputs()[0], "0.5");
		change(inputs()[1], "10");
		assert.deepEqual(plain(draftNode(page, "food").match.weight), { min: 0.5, max: 10 });
		assert.equal(inputs()[0].value, "0.5");
		change(inputs()[0], "");
		assert.deepEqual(plain(draftNode(page, "food").match.weight), { max: 10 });
		change(inputs()[1], "abc");
		assert.equal("weight" in draftNode(page, "food").match, false);
	});

	test("yes/no/either fields set, flip and clear a flag", () => {
		const page = editing("Food");
		addCondition(page, "fieldEnchanted");
		choose(page, field(page.app, S("fieldEnchanted")), S("triyes"));
		assert.equal(draftNode(page, "food").match.enchanted, true);
		choose(page, field(page.app, S("fieldEnchanted")), S("trino"));
		assert.equal(draftNode(page, "food").match.enchanted, false);
		assert.equal(field(page.app, S("fieldEnchanted")).children[0].textContent, S("trino"));
		choose(page, field(page.app, S("fieldEnchanted")), S("triany"));
		assert.equal("enchanted" in draftNode(page, "food").match, false);
	});

	test("name and plugin fields; rule-level specific items show read-only", () => {
		const nodes = state().tree.nodes;
		nodes[1].match.name = { regex: "^x" };
		nodes[1].match.formId = ["Skyrim.esm|0x1"];
		const page = editing("Food", { tree: { preset: "x", nodes } });
		change(field(page.app, S("fieldNameContains")), " bread ");
		assert.deepEqual(plain(draftNode(page, "food").match.name), { regex: "^x", contains: "bread" });
		change(field(page.app, S("fieldNameContains")), "");
		assert.deepEqual(plain(draftNode(page, "food").match.name), { regex: "^x" });
		addCondition(page, "fieldPlugin");
		change(field(page.app, S("fieldPlugin")), "Skyrim.esm, Update.esm");
		assert.deepEqual(plain(draftNode(page, "food").match.plugin), ["Skyrim.esm", "Update.esm"]);
		assert.equal(byText(one(page.app, S("fieldFormIds"), "label").parentNode, "Skyrim.esm|0x1", "span").length, 1);
	});

	test("items: add from the inventory, shown by name, removable, and the summary says so", () => {
		const page = editing("Museum", { itemNames: { "Skyrim.esm|0x12EB7": "Iron Sword" } });
		draftNode(page, "museum").items = ["Skyrim.esm|0x12EB7"];
		page.run("render()");
		assert.equal(byText(page.app, "Iron Sword", "span").length, 1);
		assert.equal(byText(one(page.app, "Iron Sword", "span"), "(Skyrim.esm|0x12EB7)", "span").length, 1);
		assert.equal(page.document.getElementById("match-summary").textContent, S("summaryItemsOnly"));
		const adds = all(page.app, el => el.tagName === "BUTTON" && el.textContent === S("itemAdd"));
		click(adds[0]);
		assert.deepEqual(page.last(), { op: "playerItems" });
		page.receive({ type: "playerItems", items: [{ form: "Skyrim.esm|0x13982", name: "Steel Sword", count: 1 }] });
		page.flush();
		click(page.document.getElementById("picker").children[0]);
		assert.deepEqual(plain(draftNode(page, "museum").items), ["Skyrim.esm|0x12EB7", "Skyrim.esm|0x13982"]);
		assert.equal(byText(page.app, "Steel Sword", "span").length, 1);
		assert.equal(page.g("ui.dirty"), true);
		click(one(one(page.app, "Iron Sword", "span").parentNode, S("remove"), "button"));
		click(one(one(page.app, "Steel Sword", "span").parentNode, S("remove"), "button"));
		assert.equal("items" in draftNode(page, "museum"), false);
		assert.equal(page.g("ui.dirty"), false, "back to the saved tree");
	});

	test("keyword +: pick an item you carry, then one of its keywords", () => {
		const page = editing("Food");
		const plus = all(field(page.app, S("fieldKeywordsAll")).parentNode, el => el.tagName === "BUTTON")[0];
		click(plus);
		assert.deepEqual(page.last(), { op: "playerItems" });
		assert.equal(byText(dialog(page), S("loading"), "div").length, 1);
		page.receive({ type: "playerItems", items: [{ form: "Skyrim.esm|0x64B2E", name: "Red Apple", count: 3 }, { form: "x", name: "Rock", count: 1 }] });
		assert.equal(byText(dialog(page), S("kwPickItemTitle"), "div").length, 1);
		const filter = all(dialog(page), el => el.getAttribute("placeholder") === S("keepFilter"))[0];
		filter.value = "ro";
		fire(filter, "input");
		assert.equal(all(dialog(page), el => el.getAttribute("placeholder") === S("keepFilter"))[0], filter, "typing keeps the same input, so it keeps focus");
		assert.deepEqual(all(page.document.getElementById("kw-item-list"), el => el.className === "name").map(el => el.textContent), ["Rock"]);
		filter.value = "";
		fire(filter, "input");
		click(one(dialog(page), "Red Apple", "span").parentNode);
		assert.deepEqual(page.last(), { op: "itemKeywords", form: "Skyrim.esm|0x64B2E" });
		page.receive({ type: "itemKeywords", form: "other", keywords: ["Nope"] });
		assert.equal(byText(dialog(page), "Nope", "span").length, 0);
		page.receive({ type: "itemKeywords", form: "Skyrim.esm|0x64B2E", name: "Red Apple", keywords: ["GiftChildSpecial", "VendorItemFood"] });
		assert.equal(byText(dialog(page), S("kwPickKeywordTitle", { name: "Red Apple" }), "div").length, 1);
		click(one(dialog(page), S("back"), "button"));
		assert.equal(byText(dialog(page), S("kwPickItemTitle"), "div").length, 1);
		click(one(dialog(page), "Red Apple", "span").parentNode);
		page.receive({ type: "itemKeywords", form: "Skyrim.esm|0x64B2E", name: "Red Apple", keywords: ["VendorItemFood"] });
		click(one(dialog(page), "VendorItemFood", "span").parentNode);
		assert.equal(dialog(page), null);
		assert.deepEqual(plain(draftNode(page, "food").match.keywords), { allOf: ["VendorItemFood"] });
		assert.equal(field(page.app, S("fieldKeywordsAll")).value, "VendorItemFood");
	});

	test("an item without keywords says so, and cancel leaves the rule alone", () => {
		const page = editing("Food");
		click(all(field(page.app, S("fieldKeywordsNone")).parentNode, el => el.tagName === "BUTTON")[0]);
		page.receive({ type: "playerItems", items: [{ form: "a", name: "Rock", count: 1 }] });
		click(one(dialog(page), "Rock", "span").parentNode);
		page.receive({ type: "itemKeywords", form: "a", keywords: [] });
		assert.equal(byText(dialog(page), S("kwPickNone"), "div").length, 1);
		click(one(dialog(page), S("cancel"), "button"));
		assert.equal(dialog(page), null);
		assert.equal("keywords" in draftNode(page, "food").match, false);
	});

	test("a plain-string name is edited as contains", () => {
		const nodes = state().tree.nodes;
		nodes[1].match.name = "bread";
		const page = editing("Food", { tree: { preset: "x", nodes } });
		assert.equal(field(page.app, S("fieldNameContains")).value, "bread");
		change(field(page.app, S("fieldNameContains")), "");
		assert.equal("name" in draftNode(page, "food").match, false);
	});

	test("Enter in the advanced JSON box replaces the selection with a line break", () => {
		const page = editing("Food");
		click(one(page.app, S("advancedShow"), "button"));
		const area = all(page.app, el => el.tagName === "TEXTAREA")[0];
		area.value = "{ab}";
		area.selectionStart = 2;
		area.selectionEnd = 3;
		const ev = fire(area, "keydown", { key: "Enter" });
		assert.ok(ev.prevented);
		assert.equal(area.value, "{a\n}");
		assert.equal(area.selectionStart, 3);
		assert.equal(area.selectionEnd, 3);
		assert.ok(!fire(area, "keydown", { key: "a" }).prevented);
	});

	test("advanced JSON starts collapsed, replaces the rule, and rejects bad JSON or non-objects", () => {
		const page = editing("Food");
		assert.equal(all(page.app, el => el.tagName === "TEXTAREA").length, 0);
		click(one(page.app, S("advancedShow"), "button"));
		assert.equal(byText(page.app, S("advancedHide"), "button").length, 1);
		const area = () => all(page.app, el => el.tagName === "TEXTAREA")[0];
		assert.equal(area().getAttribute("rows"), "12");
		assert.deepEqual(JSON.parse(area().value), { formType: ["Potion"], alchemyType: ["Food"] });
		area().value = '{"anyOf":[{"formType":"Key"}]}';
		click(one(page.app, S("advancedApply"), "button"));
		assert.deepEqual(plain(draftNode(page, "food").match), { anyOf: [{ formType: "Key" }] });
		assert.equal(page.g("ui.editorError"), "");
		for (const bad of ["{oops", "[1]", "null", "5"]) {
			area().value = bad;
			click(one(page.app, S("advancedApply"), "button"));
			assert.ok(page.g("ui.editorError").startsWith(S("advancedInvalid", { error: "" })), bad);
		}
		assert.ok(page.g("ui.editorError").includes(S("advancedNotObject")));
		assert.deepEqual(plain(draftNode(page, "food").match), { anyOf: [{ formType: "Key" }] });
	});

	test("a category from a mod says whether its mod is loaded", () => {
		const page = editing("Museum");
		assert.equal(byText(page.app, S("requiresMissing", { plugins: "DBM_RelicNotifications.esp" }), "div").length, 1);
		const active = editing("Museum", { inactive: [] });
		assert.equal(byText(active.app, S("requiresNote", { plugins: "DBM_RelicNotifications.esp" }), "div").length, 1);
	});

	test("Matches opens with one summary line that follows the keyword fields as you type", () => {
		const page = editing("Bows");
		assert.equal(byText(page.app, S("ruleWithin", { parent: "Weapons" }), "div").length, 1);
		const summary = () => page.document.getElementById("match-summary").textContent;
		assert.equal(summary(), S("fieldWeaponType") + ": " + S("weaponBow"));
		const any = field(page.app, S("fieldKeywordsAny"));
		any.value = "A, B";
		fire(any, "input");
		assert.equal(summary(), S("fieldWeaponType") + ": " + S("weaponBow") + " · " + S("kwHas") + " A " + S("kwOr") + " B");
		const spans = all(page.document.getElementById("match-summary"), el => el.className === "kw-any").map(el => el.textContent);
		assert.deepEqual(spans, ["A", "B"]);
		assert.equal("keywords" in draftNode(page, "weapons/bows").match, false);
	});

});

describe("settings tab", () => {
	function settings(overrides) {
		const page = opened(overrides);
		tab(page, "tabSettings");
		return page;
	}

	test("the sort prompt reflects the setting and changing it sends it", () => {
		const page = settings({ sortPrompt: "never" });
		const radios = all(page.app, el => el.getAttribute("type") === "radio");
		assert.equal(radios.length, 3);
		assert.deepEqual(radios.map(r => r.checked), [false, false, true]);
		change(radios[1], true);
		assert.deepEqual(page.last(), { op: "setSortPrompt", value: "always" });
	});

	test("keep on hand lists items, edits counts never below zero, and removes", () => {
		const page = settings({ keep: [{ form: "Skyrim.esm|0x3EADD", name: "Potion of Healing", count: 10 }] });
		const row = one(page.app, "Potion of Healing", "span").parentNode;
		const count = all(row, el => el.tagName === "INPUT")[0];
		assert.equal(count.value, "10");
		for (const [typed, want] of [["5", 5], ["-3", 0], ["", 0], ["7.9", 7]]) {
			change(count, typed);
			assert.deepEqual(page.last(), { op: "keepSet", form: "Skyrim.esm|0x3EADD", count: want }, typed);
		}
		click(one(row, S("remove"), "button"));
		assert.deepEqual(page.last(), { op: "keepSet", form: "Skyrim.esm|0x3EADD", count: 0 });
		assert.equal(byText(settings().app, S("keepNone"), "div").length, 2, "the player's list and the followers' one");
	});

	test("adding a kept item asks for the inventory, filters it, caps the list and picks", () => {
		const page = settings();
		const adds = () => all(page.app, el => el.tagName === "BUTTON" && el.textContent === S("itemAdd"));
		assert.equal(adds().length, 4, "keep and never store, for the player and for followers");
		click(adds()[0]);
		assert.deepEqual(page.last(), { op: "playerItems" });
		const items = [{ form: "a", name: "Iron Arrow", count: 40 }, { form: "b", name: "Lockpick", count: 0 }];
		for (let i = 0; i < 150; i++) {
			items.push({ form: "x" + i, name: "Junk " + i, count: 1 });
		}
		page.receive({ type: "playerItems", items });
		page.flush();
		const picker = () => page.document.getElementById("picker");
		assert.equal(picker().children.length, 100);
		const filter = all(page.app, el => el.getAttribute("placeholder") === S("keepFilter"))[0];
		filter.value = "LOCK";
		fire(filter, "input");
		assert.equal(picker().children.length, 1);
		click(picker().children[0]);
		assert.deepEqual(page.last(), { op: "keepSet", form: "b", count: 1 });
		filter.value = "arrow";
		fire(filter, "input");
		click(picker().children[0]);
		assert.deepEqual(page.last(), { op: "keepSet", form: "a", count: 40 });
		click(one(page.app, S("done"), "button"));
		assert.equal(page.document.getElementById("picker"), null);
	});

	test("never store shows quest items as fixed, lists the rest, removes and adds", () => {
		const page = settings();
		const quest = byText(page.app, S("neverQuestItems"), "span")[0].parentNode;
		assert.equal(byText(quest, S("neverAlways"), "span").length, 1);
		assert.equal(all(quest, el => el.tagName === "BUTTON").length, 0);
		assert.equal(byText(one(page.app, "Lockpick", "span"), "(Skyrim.esm|0xA)", "span").length, 1);
		page.receive(state({ neverStore: [{ form: "Gone.esp|0x801", name: "Gone.esp|0x801" }] }));
		assert.equal(all(one(page.app, "Gone.esp|0x801", "span"), el => el.className === "context").length, 0);
		page.receive(state());
		click(one(one(page.app, "Lockpick", "span").parentNode, S("remove"), "button"));
		assert.deepEqual(page.last(), { op: "neverStoreSet", form: "Skyrim.esm|0xA", on: false });
		click(all(page.app, el => el.tagName === "BUTTON" && el.textContent === S("itemAdd"))[1]);
		page.receive({ type: "playerItems", items: [{ form: "Mod.esp|0x801", name: "Lucky Coin", count: 1 }] });
		page.flush();
		click(page.document.getElementById("picker").children[0]);
		assert.deepEqual(page.last(), { op: "neverStoreSet", form: "Mod.esp|0x801", on: true });
	});

	test("follower rules: all followers first, then those nearby and those with their own rules; edits name who", () => {
		const followers = {
			present: [{ ref: "Skyrim.esm|0xA2C94", name: "Lydia" }],
			rules: {
				"@followers": { neverStore: [], keep: [{ form: "Skyrim.esm|0x3EADD", name: "Potion of Healing", count: 3 }] },
				"Skyrim.esm|0x1A694": { name: "Jenassa", neverStore: [{ form: "Skyrim.esm|0x1397E", name: "Iron Dagger" }], keep: [] },
			},
		};
		const page = settings({ followers });
		const who = () => field(page.app, S("followersRulesFor"));
		assert.deepEqual(optionLabels(page, who()), [S("followersAll"), "Lydia", "Jenassa"]);
		const potion = one(page.app, "Potion of Healing", "span").parentNode;
		click(one(potion, S("remove"), "button"));
		assert.deepEqual(page.last(), { op: "keepSet", who: "@followers", form: "Skyrim.esm|0x3EADD", count: 0 });
		assert.equal(byText(page.app, S("followerOwnHelp"), "div").length, 0);
		choose(page, who(), "Jenassa");
		assert.equal(byText(page.app, S("followerOwnHelp"), "div").length, 1);
		click(one(one(page.app, "Iron Dagger", "span").parentNode, S("remove"), "button"));
		assert.deepEqual(page.last(), { op: "neverStoreSet", who: "Skyrim.esm|0x1A694", form: "Skyrim.esm|0x1397E", on: false });
		choose(page, who(), "Lydia");
		assert.equal(byText(page.app, S("keepNone"), "div").length, 2, "Lydia has no rules of her own yet");
	});

	test("a follower list's picker offers the followers' items too, saying who carries each", () => {
		const followers = { present: [{ ref: "Skyrim.esm|0xA2C94", name: "Lydia" }], rules: {} };
		const page = settings({ followers });
		const adds = all(page.app, el => el.tagName === "BUTTON" && el.textContent === S("itemAdd"));
		click(adds[adds.length - 1]);
		assert.deepEqual(page.last(), { op: "playerItems", who: "@followers" });
		page.receive({ type: "playerItems", items: [{ form: "a", name: "Rock", count: 1, from: "" }, { form: "b", name: "Steel Sword", count: 2, from: "Lydia" }] });
		page.flush();
		const rows = page.document.getElementById("picker").children;
		assert.deepEqual(rows.map(r => r.children.map(c => c.textContent)), [["Rock", S("pickerYou"), "1"], ["Steel Sword", "Lydia", "2"]]);
		click(rows[1]);
		assert.deepEqual(page.last(), { op: "neverStoreSet", who: "@followers", form: "b", on: true });
		click(adds[0]);
		assert.deepEqual(page.last(), { op: "playerItems" }, "the player's own lists only offer the player's items");
	});

	test("the chest's look is chosen from the models the plugin offers, unless the settings file sets it", () => {
		const models = [{ id: "upper", name: "Upper-class chest" }, { id: "noble", name: "Noble chest" }];
		const page = settings({ chestModels: models, chestModel: "upper", chestModelFromIni: false });
		const pick = field(page.app, S("chestModelLabel"));
		assert.equal(pick.children[0].textContent, "Upper-class chest");
		choose(page, pick, "Noble chest");
		assert.deepEqual(page.last(), { op: "setChestModel", id: "noble" });
		const fromIni = settings({ chestModels: models, chestModel: "upper", chestModelFromIni: true });
		assert.equal(byText(fromIni.app, S("chestModelFromIni"), "div").length, 1);
		assert.equal(byText(fromIni.app, S("chestModelLabel"), "label").length, 0);
	});

	test("resort all asks in a dialog first", () => {
		const page = settings();
		click(one(page.app, S("resortButton"), "button"));
		assert.equal(byText(dialog(page), S("resortTitle"), "div").length, 1);
		assert.ok(!page.ops().includes("resortAll"));
		click(one(dialog(page), S("resortConfirm"), "button"));
		assert.deepEqual(page.last(), { op: "resortAll" });
	});

	test("reload settings file and return everything sit behind show advanced", () => {
		const page = settings();
		assert.equal(byText(page.app, S("reloadIniButton"), "button").length, 0);
		assert.equal(byText(page.app, S("returnButton"), "button").length, 0);
		click(one(page.app, S("advancedShow"), "button"));
		click(one(page.app, S("reloadIniButton"), "button"));
		assert.deepEqual(page.last(), { op: "reloadIni" });
		assert.equal(byText(page.app, S("returnButton"), "button").length, 1);
		click(one(page.app, S("advancedHide"), "button"));
		assert.equal(byText(page.app, S("reloadIniButton"), "button").length, 0);
	});

	test("return everything asks in a dialog and can be cancelled", () => {
		const page = settings();
		click(one(page.app, S("advancedShow"), "button"));
		click(one(page.app, S("returnButton"), "button"));
		assert.equal(byText(dialog(page), S("returnTitle"), "div").length, 1);
		click(one(dialog(page), S("cancel"), "button"));
		assert.ok(!page.ops().includes("returnAll"));
		click(one(page.app, S("returnButton"), "button"));
		click(one(dialog(page), S("returnConfirm"), "button"));
		assert.deepEqual(page.last(), { op: "returnAll" });
		assert.equal(dialog(page), null);
	});
});

describe("helpers", () => {
	const page = load();
	const call = (fn, ...args) => page.run(`${fn}(...${JSON.stringify(args)})`);

	test("t falls back to the key and fills every placeholder", () => {
		const bare = load({ strings: false });
		bare.run(`ui.strings = { greet: "{who} and {who} met {n}" }`);
		assert.equal(bare.run(`t("greet", { who: "A", n: 2 })`), "A and A met 2");
		assert.equal(bare.run(`t("missing")`), "missing");
		assert.equal(bare.run(`t("missing {x}", { x: 1 })`), "missing 1");
	});

	test("listOf accepts nothing, one value, a list or an anyOf object", () => {
		assert.deepEqual(plain(call("listOf")), []);
		assert.deepEqual(plain(call("listOf", null)), []);
		assert.deepEqual(plain(call("listOf", "A")), ["A"]);
		assert.deepEqual(plain(call("listOf", 0)), [0]);
		assert.deepEqual(plain(call("listOf", ["A", "B"])), ["A", "B"]);
		assert.deepEqual(plain(call("listOf", { anyOf: ["C"] })), ["C"]);
	});

	test("rangeText", () => {
		assert.equal(call("rangeText", { min: 1, max: 5 }), S("rangeBetween", { min: 1, max: 5 }));
		assert.equal(call("rangeText", { min: 0 }), S("rangeAtLeast", { min: 0 }));
		assert.equal(call("rangeText", { max: 0 }), S("rangeAtMost", { max: 0 }));
		assert.equal(call("rangeText", {}), "");
		assert.equal(call("rangeText", null), "");
	});

	test("setOrDelete removes empty values only", () => {
		const out = page.run(`(() => {
			const o = { a: 1, b: 1, c: 1, d: 1, e: 1, f: 1, g: 1, h: 1 };
			setOrDelete(o, "a", undefined); setOrDelete(o, "b", null); setOrDelete(o, "c", "");
			setOrDelete(o, "d", []); setOrDelete(o, "e", {}); setOrDelete(o, "f", 0);
			setOrDelete(o, "g", false); setOrDelete(o, "h", { x: 1 });
			return o; })()`);
		assert.deepEqual(plain(out), { f: 0, g: false, h: { x: 1 } });
	});

	test("splitList", () => {
		assert.deepEqual(plain(call("splitList", " a, b,,c , ")), ["a", "b", "c"]);
		assert.deepEqual(plain(call("splitList", "")), []);
	});

	test("findNode reports node, parent, index and depth", () => {
		page.run(`globalThis.tree = [{ id: "a", children: [{ id: "b" }, { id: "c", children: [{ id: "d" }] }] }, { id: "e" }]`);
		const d = page.run(`(() => { const f = findNode(tree, "d"); return { id: f.node.id, parent: f.parent.id, index: f.index, depth: f.depth }; })()`);
		assert.deepEqual(plain(d), { id: "d", parent: "c", index: 0, depth: 2 });
		const e = page.run(`(() => { const f = findNode(tree, "e"); return { parent: f.parent, index: f.index, depth: f.depth }; })()`);
		assert.deepEqual(plain(e), { parent: null, index: 1, depth: 0 });
		assert.equal(page.run(`findNode(tree, "zz")`), null);
		assert.equal(page.run(`findNode(undefined, "a")`), null);
	});
});

describe("rule summaries", () => {
	const page = load();
	const sum = m => page.run(`summarize(${JSON.stringify(m)})`);
	const dot = " · ";

	test("nothing set reads as everything", () => {
		assert.equal(sum(undefined), S("matchEverything"));
		assert.equal(sum({}), S("matchEverything"));
		assert.equal(sum({ formType: [] }), S("matchEverything"));
	});

	test("types and subtypes use their display names", () => {
		assert.equal(sum({ formType: ["Weapon", "Light"] }), S("typeWeapon") + ", " + S("typeLight"));
		assert.equal(sum({ formType: "Key" }), S("typeKey"));
		assert.equal(sum({ armorType: "Heavy" }), S("fieldArmorType") + ": " + S("armorHeavy"));
		assert.equal(sum({ alchemyType: ["Food", "Drink"] }), S("fieldAlchemyType") + ": " + S("alchFood") + ", " + S("alchDrink"));
	});

	test("keywords read as one sentence in every accepted shape", () => {
		const has = S("kwHas"), or = S("kwOr"), and = S("kwAnd");
		assert.equal(sum({ keywords: "A" }), `${has} A`);
		assert.equal(sum({ keywords: ["A", "B"] }), `${has} A ${and} B`);
		assert.equal(sum({ keywords: { anyOf: ["A", "B"], allOf: ["C", "D", "E"], noneOf: ["F"] } }),
			`${has} A ${or} B ${and} C, D, ${and} E ${S("kwButNot")} F`);
		assert.equal(sum({ keywords: { noneOf: ["F", "G"] } }), `${S("kwHasNone")} F ${or} G`);
		assert.equal(sum({ keywords: { anyOf: ["A", "B", "C"] } }), `${has} A, B, ${or} C`);
	});

	test("slots in every accepted shape", () => {
		assert.equal(sum({ slots: 32 }), S("summarySlotsAny", { slots: "32" }));
		assert.equal(sum({ slots: [46, 56] }), S("summarySlotsAny", { slots: "46, 56" }));
		assert.equal(sum({ slots: { allOf: [46, 49], noneOf: [52] } }), S("summarySlotsAll", { slots: "46, 49" }) + dot + S("summarySlotsNone", { slots: "52" }));
	});

	test("ranges, flags, names, plugins, items and lists", () => {
		assert.equal(sum({ weight: { max: 1 }, value: { min: 10, max: 20 }, valuePerWeight: { min: 5 } }),
			[S("fieldWeight") + " " + S("rangeAtMost", { max: 1 }), S("fieldValue") + " " + S("rangeBetween", { min: 10, max: 20 }), S("fieldValuePerWeight") + " " + S("rangeAtLeast", { min: 5 })].join(dot));
		assert.equal(sum({ enchanted: true, stolen: false }), S("fieldEnchanted").toLowerCase() + dot + S("not") + " " + S("fieldStolen").toLowerCase());
		assert.equal(sum({ name: "iron" }), S("summaryName", { text: "iron" }));
		assert.equal(sum({ name: { regex: "^a" } }), S("summaryRegex", { text: "^a" }));
		assert.equal(sum({ plugin: "Skyrim.esm" }), S("summaryPlugin", { plugins: "Skyrim.esm" }));
		assert.equal(sum({ formId: ["a", "b"] }), S("summaryForms", { count: 2 }));
		assert.equal(sum({ formId: "a" }), S("summaryForms", { count: 1 }));
		assert.equal(sum({ inList: "A.esp|0x1", notInList: "B.esp|0x2" }), S("summaryInList", { lists: "A.esp|0x1" }) + dot + S("summaryNotInList", { lists: "B.esp|0x2" }));
	});

	test("alternatives: one is inlined, several are joined", () => {
		assert.equal(sum({ anyOf: [{ formType: "Key" }] }), S("typeKey"));
		assert.equal(sum({ anyOf: [{ formType: "Key" }, { slots: 37 }] }), S("summaryEither") + " " + S("typeKey") + S("summaryOr") + S("summarySlotsAny", { slots: "37" }));
		assert.equal(sum({ anyOf: [{}, { anyOf: [{ formType: "Key" }] }] }), S("summaryEither") + " " + S("matchEverything") + S("summaryOr") + S("typeKey"));
		assert.equal(sum({ anyOf: [] }), S("matchEverything"));
	});
});
