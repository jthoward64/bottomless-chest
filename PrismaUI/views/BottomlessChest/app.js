// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

"use strict";

const ui = {
	strings: {},
	data: null,
	tab: "storages",
	draft: null,
	selected: null,
	dirty: false,
	history: { base: "", at: "", undo: [], redo: [] },  // the draft as JSON: as saved, now, and the steps either side
	editorError: "",
	presetChoice: "",
	dialog: null,  // { title, body, confirm, onConfirm, cancel, onCancel, plain, closePrompt } over the window
	kwPick: null,  // { which, where, form, name, keywords, filter } while picking a keyword from a carried item
	movePick: null,  // the id of the category being moved with Move to
	menu: null,  // { x, y, minWidth, items, active } while a right-click menu or a dropdown's list is open
	advancedOpen: false,
	settingsAdvanced: false,
	scrollTo: null,  // a node id to bring into view after the next render
	query: "",
	results: [],
	searched: false,
	searchMeta: { total: 0, stacks: 0, fuzzy: false },
	exportName: "",
	followerWho: "@followers",
	searchOpts: { enchanted: false, stolen: false, category: "", sort: "name" },
	takeCounts: {},
	playerItems: null,
	pickerFor: null,  // which settings list the item picker adds to: "keep" or "never"
	pickerPick: null,
	pickerWho: "",  // the follower list the picker is for, empty for the player's
	pickedNames: {},  // names of items picked this session, until the plugin sends them back
	itemFilter: "",
	nextId: 1,
	addedConditions: [],  // "node id/where/key" of conditions added this session that have no value yet
	inactive: [],
	suggest: null,  // { parent, items, pending, error, filter } while the add-category panel is open
};

const FORM_TYPES = ["Weapon", "Armor", "Ammo", "Potion", "Ingredient", "Book", "Scroll", "SoulGem", "MiscItem", "Key", "Light"];
const ARMOR_TYPES = ["Light", "Heavy", "Clothing"];
const WEAPON_TYPES = ["Sword", "Dagger", "WarAxe", "Mace", "Greatsword", "Battleaxe", "Bow", "Crossbow", "Staff", "HandToHand"];
const CRAFTING_HELP = ["craftingHelpCell", "craftingHelpLocation", "craftingHelpAnywhere"];  // by iCraftingReach
const ALCH_TYPES = ["Potion", "Poison", "Food", "Drink"];
const BOOK_TYPES = ["Book", "SpellTome", "SkillBook", "Note"];

function t(key, vars) {
	let s = ui.strings[key] !== undefined ? ui.strings[key] : key;
	if (vars) {
		for (const k of Object.keys(vars)) {
			s = s.split("{" + k + "}").join(String(vars[k]));
		}
	}
	return s;
}

function send(op, extra) {
	if (typeof window.bcRequest === "function") {
		window.bcRequest(JSON.stringify(Object.assign({ op: op }, extra || {})));
	}
}

function h(tag, attrs) {
	const el = document.createElement(tag);
	if (attrs) {
		for (const k of Object.keys(attrs)) {
			const v = attrs[k];
			if (v === undefined || v === null || v === false) {
				continue;
			}
			if (k.startsWith("on")) {
				el.addEventListener(k.slice(2), v);
			} else if (k === "class") {
				el.className = v;
			} else if (k === "value") {
				el.value = v;
			} else if (k === "checked") {
				el.checked = !!v;
			} else {
				el.setAttribute(k, v === true ? "" : v);
			}
		}
	}
	for (let i = 2; i < arguments.length; i++) {
		append(el, arguments[i]);
	}
	return el;
}

function append(el, child) {
	if (child === undefined || child === null || child === false) {
		return;
	}
	if (Array.isArray(child)) {
		child.forEach(c => append(el, c));
	} else if (typeof child === "string" || typeof child === "number") {
		el.appendChild(document.createTextNode(String(child)));
	} else {
		el.appendChild(child);
	}
}

function clone(v) {
	return JSON.parse(JSON.stringify(v));
}

let toastTimer = null;
// storeAll, quickStore or storeFollowers; with confirmStore on, the plugin first says what would move
function storeAction(kind) {
	send(ui.data.confirmStore ? "previewStore" : kind, ui.data.confirmStore ? { kind: kind } : undefined);
}

function showStorePreview(p) {
	if (p.kind === "storeFollowers" && !p.followers) {
		toast(t("notifyNoFollowers"));
		return;
	}
	if (!p.items) {
		toast(t("storeNothing"));
		return;
	}
	const lines = (p.storages || []).map(s => t("storePreviewLine", { name: s.name, count: s.count }));
	const title = p.kind === "storeFollowers" ? t("storePreviewFollowersTitle", { count: p.items, names: p.followerNames }) : t("storePreviewTitle", { count: p.items });
	confirmDialog(title, lines, t("storeConfirm"), () => send(p.kind));
}

function toast(text) {
	const el = document.getElementById("toast");
	el.textContent = text;
	el.className = "show";
	clearTimeout(toastTimer);
	toastTimer = setTimeout(() => { el.className = ""; }, 2500);
}

// ---- tree helpers ----

function walk(nodes, fn, depth, parent) {
	(nodes || []).forEach((n, i) => {
		fn(n, depth || 0, parent || null, i);
		walk(n.children, fn, (depth || 0) + 1, n);
	});
}

function findNode(nodes, id) {
	let found = null;
	walk(nodes, (n, depth, parent, index) => {
		if (!found && n.id === id) {
			found = { node: n, parent: parent, index: index, depth: depth };
		}
	});
	return found;
}

// the name of the nearest category above a_id with a_key set, or null
function flagFrom(nodes, id, key) {
	let info = findNode(nodes, id);
	while (info && info.parent) {
		if (info.parent[key]) {
			return info.parent.name;
		}
		info = findNode(nodes, info.parent.id);
	}
	return null;
}

// a flag's tag on a row: solid when set there, dimmed when it comes from a category above
function flagTag(n, key, label) {
	if (n[key]) {
		return h("span", { class: "tag" }, label);
	}
	const from = flagFrom(ui.draft.nodes, n.id, key);
	return from ? h("span", { class: "tag inherited", "data-tip": t("tagInheritedHelp", { name: from }) }, label) : null;
}

function inheritedNote(n, key) {
	const from = n[key] ? null : flagFrom(ui.draft.nodes, n.id, key);
	return from ? h("div", { class: "help" }, t("inheritedFrom", { name: from })) : null;
}

function siblingsOf(info) {
	return info.parent ? info.parent.children : ui.draft.nodes;
}

function newId() {
	let id;
	do {
		id = "custom-" + Date.now().toString(36) + "-" + (ui.nextId++);
	} while (findNode(ui.draft.nodes, id));
	return id;
}

// ---- rule summaries ----

function listOf(v) {
	if (v === undefined || v === null) {
		return [];
	}
	if (Array.isArray(v)) {
		return v;
	}
	if (typeof v === "object" && v.anyOf) {
		return v.anyOf;
	}
	return [v];
}

function rangeText(r) {
	if (!r) {
		return "";
	}
	if (r.min !== undefined && r.max !== undefined) {
		return t("rangeBetween", { min: r.min, max: r.max });
	}
	if (r.min !== undefined) {
		return t("rangeAtLeast", { min: r.min });
	}
	if (r.max !== undefined) {
		return t("rangeAtMost", { max: r.max });
	}
	return "";
}

function keywordSets(m) {
	const kw = Array.isArray(m.keywords) || typeof m.keywords === "string" ? { allOf: listOf(m.keywords) } : (m.keywords || {});
	return { anyOf: listOf(kw.anyOf).slice(), allOf: listOf(kw.allOf).slice(), noneOf: listOf(kw.noneOf).slice() };
}

// "has A or B and C, D, and E but not F", each set in its own colour; empty when no keyword is set
function keywordPhrase(sets) {
	const out = [];
	const group = (list, cls, joiner) => list.forEach((k, i) => {
		if (i > 0) {
			out.push(list.length > 2 && i === list.length - 1 ? ", " + joiner + " " : list.length > 2 ? ", " : " " + joiner + " ");
		}
		out.push(h("span", { class: cls }, k));
	});
	if (!sets.anyOf.length && !sets.allOf.length && !sets.noneOf.length) {
		return out;
	}
	if (sets.anyOf.length || sets.allOf.length) {
		out.push(t("kwHas") + " ");
		group(sets.anyOf, "kw-any", t("kwOr"));
		if (sets.anyOf.length && sets.allOf.length) {
			out.push(" " + t("kwAnd") + " ");
		}
		group(sets.allOf, "kw-all", t("kwAnd"));
		if (sets.noneOf.length) {
			out.push(" " + t("kwButNot") + " ");
		}
	} else {
		out.push(t("kwHasNone") + " ");
	}
	group(sets.noneOf, "kw-none", t("kwOr"));
	return out;
}

// Each condition of a match as a phrase: a string, or a list of strings and coloured spans
function summaryParts(m) {
	const parts = [];
	if (!m) {
		return parts;
	}
	const named = (key, prefix) => listOf(m[key]).map(x => t(prefix + x)).join(", ");
	if (listOf(m.formType).length) {
		parts.push(named("formType", "type"));
	}
	[["armorType", "armor", "fieldArmorType"], ["weaponType", "weapon", "fieldWeaponType"], ["alchemyType", "alch", "fieldAlchemyType"], ["bookType", "book", "fieldBookType"]]
		.forEach(([key, prefix, label]) => {
			if (listOf(m[key]).length) {
				parts.push(t(label) + ": " + named(key, prefix));
			}
		});
	const kw = keywordPhrase(keywordSets(m));
	if (kw.length) {
		parts.push(kw);
	}
	if (m.slots !== undefined) {
		const s = Array.isArray(m.slots) || typeof m.slots === "number" ? { anyOf: listOf(m.slots) } : m.slots;
		if (listOf(s.anyOf).length) {
			parts.push(t("summarySlotsAny", { slots: listOf(s.anyOf).join(", ") }));
		}
		if (listOf(s.allOf).length) {
			parts.push(t("summarySlotsAll", { slots: listOf(s.allOf).join(", ") }));
		}
		if (listOf(s.noneOf).length) {
			parts.push(t("summarySlotsNone", { slots: listOf(s.noneOf).join(", ") }));
		}
	}
	[["weight", "fieldWeight"], ["value", "fieldValue"], ["valuePerWeight", "fieldValuePerWeight"]].forEach(([key, label]) => {
		if (m[key]) {
			parts.push(t(label) + " " + rangeText(m[key]));
		}
	});
	["enchanted", "tempered", "stolen"].forEach(k => {
		if (m[k] !== undefined) {
			parts.push((m[k] ? "" : t("not") + " ") + t("field" + k[0].toUpperCase() + k.slice(1)).toLowerCase());
		}
	});
	if (m.name) {
		const n = typeof m.name === "string" ? { contains: m.name } : m.name;
		if (n.contains) {
			parts.push(t("summaryName", { text: n.contains }));
		}
		if (n.regex) {
			parts.push(t("summaryRegex", { text: n.regex }));
		}
	}
	if (listOf(m.plugin).length) {
		parts.push(t("summaryPlugin", { plugins: listOf(m.plugin).join(", ") }));
	}
	if (m.formId) {
		parts.push(t("summaryForms", { count: listOf(m.formId).length }));
	}
	if (m.inList) {
		parts.push(t("summaryInList", { lists: listOf(m.inList).join(", ") }));
	}
	if (m.notInList) {
		parts.push(t("summaryNotInList", { lists: listOf(m.notInList).join(", ") }));
	}
	if (m.anyOf && m.anyOf.length === 1) {
		summaryParts(m.anyOf[0]).forEach(x => parts.push(x));
	} else if (m.anyOf && m.anyOf.length) {
		parts.push(t("summaryEither") + " " + m.anyOf.map(a => summarize(a)).join(t("summaryOr")));
	}
	return parts;
}

function partText(part) {
	return Array.isArray(part) ? part.map(x => typeof x === "string" ? x : x.textContent).join("") : part;
}

function summarize(m) {
	const parts = summaryParts(m);
	return parts.length ? parts.map(partText).join(" \u00b7 ") : t("matchEverything");
}

// The rule as one line under Matches, coloured keywords included
function renderSummary(box, node) {
	box.innerHTML = "";
	const parts = summaryParts(node.match);
	if (!parts.length) {
		append(box, (node.items || []).length ? t("summaryItemsOnly") : t("matchEverything"));
		return;
	}
	parts.forEach((part, i) => {
		if (i > 0) {
			append(box, " \u00b7 ");
		}
		append(box, part);
	});
}

// ---- receiving ----

window.bcReceive = function (text) {
	let msg;
	try {
		msg = JSON.parse(text);
	} catch (e) {
		return;
	}
	switch (msg.type) {
	case "strings":
		ui.strings = msg.strings || {};
		break;
	case "state":
		// a settings-only refresh leaves out the storage counts and lost storages; keep the last ones
		ui.data = Object.assign({}, ui.data, msg);
		ui.inactive = msg.inactive || [];
		if (!ui.dirty || !ui.draft) {
			resetDraft(msg.tree);
		}
		if (msg.mode === "deposit") {
			ui.tab = "storages";
		}
		document.getElementById("app").className = msg.mode === "deposit" ? "deposit" : "";
		render();
		break;
	case "search":
		ui.results = msg.results || [];
		ui.searchMeta = { total: msg.total || 0, stacks: msg.stacks || 0, fuzzy: !!msg.fuzzy };
		ui.searched = true;
		renderResults();
		break;
	case "playerItems":
		ui.playerItems = msg.items || [];
		render();
		break;
	case "itemKeywords":
		if (ui.kwPick && ui.kwPick.form === msg.form) {
			ui.kwPick.keywords = msg.keywords || [];
			ui.kwPick.name = msg.name || msg.form;
			render();
		}
		break;
	case "toast":
		toast(msg.text);
		break;
	case "counts":
		ui.data.counts = Object.assign({}, ui.data.counts, msg.counts);
		ui.data.stackCounts = Object.assign({}, ui.data.stackCounts, msg.stackCounts);
		if (msg.lostAndFound) {
			ui.data.lostAndFound = msg.lostAndFound;
		}
		if (ui.tab === "storages" || ui.tab === "lost") {
			render();
		}
		break;
	case "storePreview":
		showStorePreview(msg);
		break;
	case "error":
		ui.editorError = msg.text;
		setDirty(true);
		render();
		break;
	case "escape":
		onEscape();
		break;
	case "suggestions":
		if (ui.suggest && msg.parent === ui.suggest.parent) {
			ui.suggest.pending = !!msg.pending;
			ui.suggest.items = msg.items || ui.suggest.items;
			ui.suggest.error = msg.error || "";
			if (ui.tab === "categories") {
				render();
			}
		}
		break;
	case "exportExists":
		confirmDialog(t("exportExistsTitle", { name: msg.name }), t("exportExistsBody"), t("exportOverwrite"), () => send("exportTree", { name: msg.name, overwrite: true }));
		break;
	case "closed":
		ui.dialog = null;
		ui.suggest = null;
		ui.kwPick = null;
		break;
	}
};

// ---- rendering ----

function render() {
	hideTip();
	const app = document.getElementById("app");
	if (!ui.data) {
		app.classList.add("hidden");
		return;
	}
	app.classList.remove("hidden");
	const scrolls = {};
	KEEP_SCROLL.forEach(id => {
		const el = document.getElementById(id);
		if (el) {
			scrolls[id] = el.scrollTop;
		}
	});
	app.innerHTML = "";
	const deposit = ui.data.mode === "deposit";

	app.appendChild(h("header", null, h("h1", null, t("title"))));

	if (!deposit) {
		const lost = ui.data.lostAndFound || [];
		if (ui.tab === "lost" && !lost.length) {
			ui.tab = "storages";
		}
		const tabs = [["storages", t("tabStorages")], ["search", t("tabSearch")], ["categories", t("tabCategories")], ["settings", t("tabSettings")]];
		if (lost.length) {
			tabs.push(["lost", t("tabLost")]);
		}
		app.appendChild(h("nav", null, tabs.map(([id, label]) =>
			h("button", {
				class: ui.tab === id ? "active" : "",
				onclick: () => {
					const go = () => { ui.tab = id; render(); if (id === "search") focusSearch(); };
					if (ui.tab === "categories" && id !== "categories") {
						leaveCategories(go);
					} else {
						go();
					}
				},
			}, label))));
		const main = h("main");
		app.appendChild(main);
		if (ui.tab === "storages") {
			renderStorages(main);
		} else if (ui.tab === "search") {
			renderSearch(main);
		} else if (ui.tab === "categories") {
			renderCategories(main);
		} else if (ui.tab === "lost") {
			renderLost(main);
		} else {
			renderSettings(main);
		}
	} else {
		app.appendChild(h("main", null, h("div", { class: "help" }, t("depositHelp"))));
	}

	app.appendChild(h("div", { class: "actions" },
		h("button", { class: "btn", onclick: () => send("openSorting") }, t("actionSortingChest")),
		h("button", { class: "btn", onclick: () => storeAction("storeAll") }, t("actionStoreAll")),
		h("button", { class: "btn", onclick: () => storeAction("quickStore") }, t("actionQuickStore")),
		!deposit ? h("button", { class: "btn", onclick: () => storeAction("storeFollowers") }, t("actionStoreFollowers")) : null,
		!deposit ? h("span", { class: "spacer" }) : null,
		!deposit && ui.data.placed ? h("button", { class: "btn", onclick: () => send("packUp") }, t("actionPackUp")) : null));

	renderDialog(app);
	renderMenu(app);
	Object.keys(scrolls).forEach(id => {
		const el = document.getElementById(id);
		if (el) {
			el.scrollTop = scrolls[id];
		}
	});
	if (ui.scrollTo) {
		const el = document.getElementById("node-" + ui.scrollTo);
		ui.scrollTo = null;
		if (el) {
			el.scrollIntoView({ block: "nearest" });
		}
	}
}

const KEEP_SCROLL = ["category-list", "editor", "storage-list", "settings"];

function confirmDialog(title, body, confirm, onConfirm) {
	ui.dialog = { title: title, body: body, confirm: confirm, onConfirm: onConfirm };
	render();
}

const MENU_MAX_HEIGHT = 300;

function menuHeight(items) {
	return Math.min(items.length * 30, MENU_MAX_HEIGHT) + 10;
}

// a right-click menu at the pointer; items are { label, checked, disabled, onclick }, null for a separator
function openMenu(e, items) {
	e.preventDefault();
	const maxY = window.innerHeight ? window.innerHeight - menuHeight(items) : Infinity;
	ui.menu = { x: e.clientX || 0, y: Math.max(0, Math.min(e.clientY || 0, maxY)), minWidth: 0, items: items, active: -1 };
	render();
}

// opens a_items as a menu under a_button, or above it when there is no room below
function openMenuAt(button, items, active) {
	const r = button.getBoundingClientRect ? button.getBoundingClientRect() : { left: 0, top: 0, bottom: 0, width: 0 };
	const below = !window.innerHeight || r.bottom + menuHeight(items) <= window.innerHeight;
	ui.menu = { x: r.left, y: below ? r.bottom : Math.max(0, r.top - menuHeight(items)), minWidth: r.width, items: items, active: active };
	render();
}

// a button that opens a menu of actions
function menuButton(label, items) {
	const button = h("button", {
		class: "btn small", onclick: e => { e.stopPropagation(); openMenuAt(button, items, -1); },
	}, label, h("span", { class: "caret" }));
	return button;
}

// a dropdown: a button showing the chosen option that lists the others in a menu
// a_options: [value, label] pairs
function dropdown(value, options, onchange, tip) {
	const chosen = options.find(o => o[0] === value) || options[0];
	const button = h("button", {
		class: "dropdown", "data-tip": tip,
		onclick: e => {
			e.stopPropagation();
			openMenuAt(button, options.map(([v, label]) => ({ label: label, checked: v === value, onclick: () => onchange(v) })), options.indexOf(chosen));
		},
	}, h("span", { class: "dropdown-label" }, chosen ? chosen[1] : ""), h("span", { class: "caret" }));
	return button;
}

// arrow keys and Enter in an open menu; true when the key was used
function menuKey(key) {
	const m = ui.menu;
	const usable = i => m.items[i] && !m.items[i].disabled;
	if (key === "ArrowDown" || key === "ArrowUp") {
		const step = key === "ArrowDown" ? 1 : -1;
		let i = m.active < 0 && step < 0 ? m.items.length : m.active;
		for (let n = 0; n < m.items.length; n++) {
			i = (i + step + m.items.length) % m.items.length;
			if (usable(i)) {
				m.active = i;
				break;
			}
		}
		render();
		return true;
	}
	if (key === "Enter" && usable(m.active)) {
		const item = m.items[m.active];
		ui.menu = null;
		item.onclick();
		render();
		return true;
	}
	return false;
}

function closeMenu() {
	ui.menu = null;
	render();
}

function renderMenu(app) {
	const m = ui.menu;
	if (!m) {
		return;
	}
	app.appendChild(h("div", { class: "menu-backdrop", onmousedown: closeMenu, oncontextmenu: e => e.preventDefault() }));
	const box = h("div", { class: "menu", style: "left:" + m.x + "px;top:" + m.y + "px" + (m.minWidth ? ";min-width:" + m.minWidth + "px" : ""), oncontextmenu: e => e.preventDefault() },
		m.items.map((item, i) => item ? h("div", {
			class: "menu-item" + (item.disabled ? " disabled" : "") + (i === m.active ? " active" : ""),
			onclick: () => {
				if (!item.disabled) {
					ui.menu = null;
					item.onclick();
					render();
				}
			},
		}, h("span", { class: item.checked ? "check on" : "check" }), h("span", null, item.label)) : h("div", { class: "menu-sep" })));
	app.appendChild(box);
	if (m.active > 0) {
		box.scrollTop = Math.max(0, m.active * 30 - MENU_MAX_HEIGHT / 2);
	}
}

function renderDialog(app) {
	if (!ui.dialog && !ui.suggest && !ui.kwPick && !ui.movePick) {
		return;
	}
	const box = h("div", { class: "dialog" });
	app.appendChild(h("div", { class: "overlay" }, box));
	if (ui.suggest) {
		renderSuggestions(box);
		return;
	}
	if (ui.kwPick) {
		renderKeywordPicker(box);
		return;
	}
	if (ui.movePick) {
		renderMovePicker(box);
		return;
	}
	const d = ui.dialog;
	box.appendChild(h("div", { class: "section-title" }, d.title));
	box.appendChild(h("div", { class: "dialog-body" }, (Array.isArray(d.body) ? d.body : [d.body]).filter(x => x).map(text => h("div", { class: "help" }, text))));
	box.appendChild(h("div", { class: "toolbar end" },
		h("button", { class: "btn small", onclick: () => { ui.dialog = null; if (d.onCancel) d.onCancel(); render(); } }, d.cancel || t("cancel")),
		h("button", { class: d.plain ? "btn small" : "btn small danger", onclick: () => { ui.dialog = null; d.onConfirm(); render(); } }, d.confirm)));
}

const SPLIT_STACKS = 20;

function renderStorages(main) {
	const col = h("div", { class: "column" });
	main.appendChild(col);
	const list = h("div", { id: "storage-list", class: "scroll", style: "flex:1" });
	col.appendChild(list);
	const counts = ui.data.counts || {};
	const countOf = id => counts[id] || 0;
	const countTag = n => h("span", { class: "meta count" }, n === 1 ? t("storageCountOne") : t("storageCount", { count: n }));
	list.appendChild(h("div", { class: "row", onclick: () => send("open", { storage: "@sorting" }) },
		h("span", { class: "twisty" }),
		h("span", { class: "name" }, t("sortingChestName")),
		h("span", { class: "meta" }, t("sortingChestMeta")),
		countTag(countOf("@sorting"))));
	const active = n => ui.inactive.indexOf(n.id) < 0;
	const hasStorage = n => active(n) && (n.storage || (n.children || []).some(hasStorage));
	const collapsed = ui.data.collapsed || [];
	const storeButton = (n, branch) => h("button", {
		class: "btn small", "data-tip": t(branch ? "storeBranchHelp" : "storeIntoHelp"),
		onclick: e => { e.stopPropagation(); send("storeInto", { storage: n.id, branch: branch }); },
	}, t("store"));
	// PrismaUI passes on raw button presses but never raises contextmenu
	const menuFor = (n, branch) => e => {
		if (e.button !== 2) {
			return;
		}
		openMenu(e, [
			{ label: t(branch ? "menuOpenAll" : "menuOpen"), onclick: () => send(branch ? "openBranch" : "open", { storage: n.id }) },
			{ label: t("store"), onclick: () => send("storeInto", { storage: n.id, branch: branch }) },
			null,
			(ui.data.stackCounts || {})[n.id] >= SPLIT_STACKS ? { label: t("split"), onclick: () => { ui.tab = "categories"; openSuggestions(n.id); } } : false,
			{ label: t("menuEditCategory"), onclick: () => { ui.tab = "categories"; ui.selected = n.id; setEditorOpen(true); } },
		].filter(item => item !== false));
	};
	// the row that opens a category's own storage
	const ownRow = (n, name, depth) => h("div", {
		class: "row", style: "padding-left:" + (10 + depth * 22) + "px",
		onclick: () => send("open", { storage: n.id }), onmousedown: menuFor(n, false), oncontextmenu: e => e.preventDefault(),
	},
		h("span", { class: "twisty" }),
		h("span", { class: "name" }, name),
		countTag(countOf(n.id)),
		storeButton(n, false));
	const toggle = n => {
		const shut = collapsed.indexOf(n.id) < 0;
		ui.data.collapsed = shut ? collapsed.concat([n.id]) : collapsed.filter(id => id !== n.id);
		send("setCollapsed", { storage: n.id, collapsed: shut });
		render();
	};
	let any = false;
	(function rows(nodes, depth) {
		nodes.filter(hasStorage).forEach(n => {
			any = true;
			const below = (n.children || []).filter(hasStorage);
			if (!below.length) {
				list.appendChild(ownRow(n, n.name, depth));
				return;
			}
			let total = 0;
			walk([n], c => { total += countOf(c.id); });
			const shut = collapsed.indexOf(n.id) >= 0;
			list.appendChild(h("div", {
				class: "row", style: "padding-left:" + (10 + depth * 22) + "px",
				onclick: () => send("openBranch", { storage: n.id }), onmousedown: menuFor(n, true), oncontextmenu: e => e.preventDefault(),
			},
				h("span", { class: shut ? "twisty shut" : "twisty open", "data-tip": t(shut ? "expandHelp" : "collapseHelp"), onclick: e => { e.stopPropagation(); toggle(n); } }),
				h("span", { class: "name" }, n.name),
				countTag(total),
				storeButton(n, true)));
			if (shut) {
				return;
			}
			rows(below, depth + 1);
			if (n.storage) {
				list.appendChild(ownRow(n, t("otherCategory", { name: otherName(n.name) }), depth + 1));
			}
		});
	})(ui.data.tree.nodes, 0);
	if (!any) {
		list.appendChild(h("div", { class: "empty" }, t("noStorages")));
	}
	const keep = ui.data.keep || [];
	col.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small", disabled: !keep.length, "data-tip": t("restockHelp"), onclick: () => send("restock") }, t("actionRestock"))));
}

// "Food and drink" reads "food and drink" after "Other"; names starting with an acronym stay as they are
function otherName(name) {
	return name.length > 1 && name[1] === name[1].toLowerCase() ? name[0].toLowerCase() + name.slice(1) : name;
}

function renderLost(main) {
	const col = h("div", { class: "column scroll" });
	main.appendChild(col);
	col.appendChild(h("div", { class: "help" }, t("lostHelp")));
	(ui.data.lostAndFound || []).forEach(l => {
		col.appendChild(h("div", { class: "row" },
			h("span", { class: "name" }, l.name),
			h("span", { class: "meta" }, t("lostCount", { count: l.count })),
			h("button", { class: "btn small", onclick: () => send("open", { storage: l.id }) }, t("lostOpen")),
			h("button", { class: "btn small", onclick: () => send("rehome", { storage: l.id }) }, t("lostMove"))));
	});
}

function focusSearch() {
	setTimeout(() => {
		const input = document.getElementById("search-input");
		if (input) {
			input.focus();
		}
	}, 0);
}

function renderSearch(main) {
	const col = h("div", { class: "column" });
	main.appendChild(col);
	const input = h("input", {
		type: "text", id: "search-input", value: ui.query, placeholder: t("searchPlaceholder"),
		oninput: e => { ui.query = e.target.value; },
		onkeydown: e => { if (e.key === "Enter") { runSearch(); } },
	});
	col.appendChild(h("div", { class: "search-bar" }, input, h("button", { class: "btn", onclick: runSearch }, t("searchButton"))));
	col.appendChild(h("div", { class: "help" }, t("searchHelp") + (ui.data.relicSearch ? " " + t("searchHelpRelics") : "")));
	const o = ui.searchOpts;
	const rerun = () => { if (ui.searched) { runSearch(); } };
	const flag = (key, label) => h("label", { class: "check" },
		h("input", { type: "checkbox", checked: o[key], onchange: e => { o[key] = e.target.checked; rerun(); } }), label);
	const categories = [["", t("searchAllStorages")]];
	const active = n => ui.inactive.indexOf(n.id) < 0;
	const hasStorage = n => active(n) && (n.storage || (n.children || []).some(hasStorage));
	(function add(nodes, depth) {
		nodes.filter(hasStorage).forEach(n => {
			categories.push([n.id, "\u00a0\u00a0".repeat(depth) + n.name]);
			add(n.children || [], depth + 1);
		});
	})(ui.data.tree.nodes, 0);
	col.appendChild(h("div", { class: "search-filters" },
		flag("enchanted", t("searchEnchanted")),
		flag("stolen", t("searchStolen")),
		dropdown(o.category, categories, v => { o.category = v; rerun(); }, t("searchCategoryHelp")),
		dropdown(o.sort, [["name", t("sortName")], ["value", t("sortValue")], ["weight", t("sortWeight")], ["mod", t("sortMod")]], v => { o.sort = v; rerun(); }, t("searchSortHelp"))));
	col.appendChild(h("div", { id: "results-bar" }));
	col.appendChild(h("div", { class: "column scroll", id: "results" }));
	renderResults();
}

function runSearch() {
	ui.takeCounts = {};
	send("search", Object.assign({ query: ui.query }, ui.searchOpts));
}

function renderResults() {
	const box = document.getElementById("results");
	if (!box) {
		return;
	}
	box.innerHTML = "";
	const bar = document.getElementById("results-bar");
	if (bar) {
		bar.innerHTML = "";
	}
	if (!ui.searched) {
		return;
	}
	if (!ui.results.length) {
		box.appendChild(h("div", { class: "empty" }, t("searchNone")));
		return;
	}
	const meta = ui.searchMeta;
	if (bar) {
		bar.appendChild(h("div", { class: "toolbar" },
			meta.fuzzy ? h("span", { class: "help" }, t("searchFuzzy")) : null,
			ui.results.length < meta.stacks ? h("span", { class: "help" }, t("searchShowing", { shown: ui.results.length, stacks: meta.stacks })) : null,
			h("span", { class: "spacer", style: "flex:1" }),
			h("button", {
				class: "btn small",
				onclick: () => confirmDialog(t("takeAllResultsTitle"), t("takeAllResultsBody", { count: meta.total, stacks: meta.stacks }), t("take"), () => send("takeAllResults")),
			}, t("takeAllResults", { count: meta.total }))));
	}
	ui.results.forEach(r => {
		const key = r.storage + "|" + r.form;
		const qty = h("input", {
			type: "number", min: "1", max: String(r.count), value: String(ui.takeCounts[key] || 1),
			onclick: e => e.stopPropagation(),
			oninput: e => { ui.takeCounts[key] = Math.max(1, Math.min(r.count, parseInt(e.target.value, 10) || 1)); },
		});
		const take = count => send("take", { storage: r.storage, form: r.form, count: count, name: r.name, enchanted: !!r.enchanted, tempered: !!r.tempered, stolen: !!r.stolen });
		box.appendChild(h("div", { class: "row", onclick: () => send("open", { storage: r.storage }) },
			h("span", { class: "name" }, r.name + (r.count > 1 ? " (" + r.count + ")" : "")),
			r.enchanted ? h("span", { class: "tag" }, t("tagEnchanted")) : null,
			r.tempered ? h("span", { class: "tag" }, t("tagTempered")) : null,
			r.stolen ? h("span", { class: "tag" }, t("tagStolen")) : null,
			h("span", { class: "meta" }, t("searchValueWeight", { value: r.value || 0, weight: Math.round((r.weight || 0) * 10) / 10 })),
			h("span", { class: "meta" }, r.storageName),
			h("span", { class: "meta" }, qty),
			h("button", { class: "btn small", onclick: e => { e.stopPropagation(); take(ui.takeCounts[key] || 1); } }, t("take")),
			h("button", { class: "btn small", onclick: e => { e.stopPropagation(); take(r.count); } }, t("takeAll"))));
	});
}

// ---- category editor ----

// call after each change to the draft; records the step for undo
function markDirty() {
	const now = JSON.stringify(ui.draft);
	if (now !== ui.history.at) {
		ui.history.undo.push(ui.history.at);
		ui.history.redo = [];
		ui.history.at = now;
	}
	setDirty(now !== ui.history.base);
	ui.editorError = "";
}

// the plugin closes the window on Escape itself unless the draft has unsaved changes
function setDirty(on) {
	if (ui.dirty !== on) {
		ui.dirty = on;
		send("setDirty", { on: on });
	}
}

function resetDraft(tree) {
	ui.draft = clone(tree);
	const json = JSON.stringify(ui.draft);
	ui.history = { base: json, at: json, undo: [], redo: [] };
	setDirty(false);
}

function saveDraft() {
	setDirty(false);
	send("saveTree", { tree: ui.draft });
}

function stepDraft(redo) {
	const from = redo ? ui.history.redo : ui.history.undo;
	if (!from.length) {
		return;
	}
	(redo ? ui.history.undo : ui.history.redo).push(ui.history.at);
	ui.history.at = from.pop();
	ui.draft = JSON.parse(ui.history.at);
	if (ui.selected && !findNode(ui.draft.nodes, ui.selected)) {
		ui.selected = null;
	}
	setDirty(ui.history.at !== ui.history.base);
	ui.editorError = "";
	render();
}

// with unsaved category changes, asks Save or Later before a_then
function leaveCategories(then) {
	if (!ui.dirty) {
		then();
		return;
	}
	ui.menu = null;
	ui.dialog = {
		title: t("unsavedTitle"), body: t("unsavedHelp"), closePrompt: true, plain: true,
		cancel: t("later"), onCancel: then,
		confirm: t("save"), onConfirm: () => { saveDraft(); then(); },
	};
	render();
}

function requestClose() {
	leaveCategories(() => send("close"));
}

let lastEscape = 0;
// Escape can arrive twice, from the page and from the plugin
function onEscape() {
	const now = Date.now();
	if (now - lastEscape < 150) {
		return;
	}
	lastEscape = now;
	if (ui.menu) {
		closeMenu();
	} else if (ui.dialog && ui.dialog.closePrompt) {
		ui.dialog = null;
		render();
	} else {
		requestClose();
	}
}

function renderCategories(main) {
	const open = !!ui.data.editorOpen;
	const split = h("div", { class: "split" + (open ? " editor-open" : "") });
	main.appendChild(split);

	const treeCol = h("div", { class: "tree" });
	split.appendChild(treeCol);

	const presets = ui.data.presets || [];
	if (!ui.presetChoice && presets.length) {
		ui.presetChoice = ui.data.tree.preset || presets[0].id;
	}
	const chosen = presets.find(p => p.id === ui.presetChoice);
	treeCol.appendChild(h("div", { class: "section-title" }, t("presetTitle")));
	treeCol.appendChild(h("div", { class: "field" },
		dropdown(ui.presetChoice, presets.map(p => [p.id, p.name]), v => { ui.presetChoice = v; }),
		h("button", {
			class: "btn small", disabled: !chosen,
			onclick: () => confirmDialog(t("presetDialogTitle", { name: chosen.name }), [chosen.description, t("presetWarning")], t("presetConfirm"), () => {
				setDirty(false);
				ui.selected = null;
				send("applyPreset", { id: chosen.id });
			}),
		}, t("presetApply"))));
	if (chosen) {
		treeCol.appendChild(h("div", { class: "help" }, chosen.description));
	}

	treeCol.appendChild(h("div", { class: "section-title" }, t("categoriesTitle")));
	treeCol.appendChild(h("div", { class: "help" }, t("categoriesHint")));
	const list = h("div", { id: "category-list", class: "scroll", style: "flex:1" });
	treeCol.appendChild(list);
	walk(ui.draft.nodes, (n, depth, parent, index) => {
		const sibs = parent ? parent.children : ui.draft.nodes;
		const rowButton = (label, title, disabled, fn) => h("button", {
			class: "btn tiny", "data-tip": title, disabled: disabled,
			onclick: e => { e.stopPropagation(); fn(e); },
		}, label);
		list.appendChild(h("div", {
			id: "node-" + n.id,
			class: "row" + (ui.selected === n.id ? " selected" : "") + (n.storage && ui.inactive.indexOf(n.id) < 0 ? "" : " inactive"),
			style: "padding-left:" + (10 + depth * 20) + "px",
			onclick: () => { ui.selected = n.id; render(); },
			ondblclick: () => setEditorOpen(!open),
			onmousedown: e => { if (e.button === 2) categoryMenu(e, n); },
			oncontextmenu: e => e.preventDefault(),
		},
		h("span", { class: "name" }, n.name),
		h("span", { class: "row-buttons" },
			rowButton("\u2191", t("moveUp"), index === 0, e => moveNode(findNode(ui.draft.nodes, n.id), e.shiftKey ? -index : -1)),
			rowButton("\u2193", t("moveDown"), index === sibs.length - 1, e => moveNode(findNode(ui.draft.nodes, n.id), e.shiftKey ? sibs.length - 1 - index : 1)),
			rowButton("+", t("addChild"), false, () => openSuggestions(n.id)),
			rowButton("\u00d7", t("delete"), false, () => confirmDialog(t("deleteTitle", { name: n.name }), t("deleteWarning"), t("deleteConfirm"),
				() => removeNode(findNode(ui.draft.nodes, n.id))))),
		n.storage ? h("span", { class: "tag" }, t("tagStorage")) : null,
		flagTag(n, "quickStore", t("tagQuick")),
		flagTag(n, "crafting", t("tagCraft")),
		n.priority ? h("span", { class: "tag", "data-tip": t("priorityTagHelp") }, (n.priority > 0 ? "+" : "") + n.priority) : null,
		n.requires && n.requires.length ? h("span", { class: "tag" }, t("tagOptional")) : null));
	});
	treeCol.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small", onclick: () => openSuggestions("") }, t("addTopLevel")),
		h("span", { class: "spacer", style: "flex:1" }),
		h("button", { class: "btn small", "data-tip": t("undoHelp"), disabled: !ui.history.undo.length, onclick: () => stepDraft(false) }, t("undo")),
		h("button", { class: "btn small", "data-tip": t("redoHelp"), disabled: !ui.history.redo.length, onclick: () => stepDraft(true) }, t("redo")),
		h("button", { class: "btn small", disabled: !ui.dirty, onclick: () => { resetDraft(ui.data.tree); ui.editorError = ""; render(); } }, t("revert")),
		h("button", { class: "btn small", disabled: !ui.dirty, onclick: saveDraft }, t("save"))));

	split.appendChild(h("button", {
		class: "flyout-toggle", "data-tip": open ? t("editorHide") : t("editorShow"),
		onclick: () => setEditorOpen(!open),
	}, open ? "\u203a" : "\u2039"));
	if (!open) {
		return;
	}
	const detail = h("div", { id: "editor", class: "detail scroll" });
	split.appendChild(detail);
	if (ui.editorError) {
		detail.appendChild(h("div", { class: "error" }, ui.editorError));
	}
	const info = ui.selected ? findNode(ui.draft.nodes, ui.selected) : null;
	if (!info) {
		detail.appendChild(h("div", { class: "help" }, t("editorHelp")));
		return;
	}
	renderNodeEditor(detail, info);
}

function setEditorOpen(open) {
	ui.data.editorOpen = open;
	send("setEditorOpen", { open: open });
	render();
}

function categoryMenu(e, n) {
	ui.selected = n.id;
	const info = findNode(ui.draft.nodes, n.id);
	const flag = (label, key) => ({ label: label, checked: !!n[key], onclick: () => { n[key] = !n[key]; markDirty(); } });
	openMenu(e, [
		flag(t("menuStorage"), "storage"),
		flag(t("menuQuickStore"), "quickStore"),
		flag(t("menuCraft"), "crafting"),
		null,
		(ui.data.stackCounts || {})[n.id] >= SPLIT_STACKS ? { label: t("split"), onclick: () => openSuggestions(n.id) } : false,
		{ label: t("menuPromote"), disabled: !info.parent, onclick: () => promoteNode(info) },
		{ label: t("menuMoveTo"), onclick: () => { ui.movePick = n.id; } },
	].filter(item => item !== false));
}

// out of its parent, to just after it
function promoteNode(info) {
	const parent = findNode(ui.draft.nodes, info.parent.id);
	info.parent.children.splice(info.index, 1);
	siblingsOf(parent).splice(parent.index + 1, 0, info.node);
	markDirty();
}

// to the end of a_parentId's children, or of the top level when it is empty
function moveNodeInto(id, parentId) {
	const info = findNode(ui.draft.nodes, id);
	siblingsOf(info).splice(info.index, 1);
	if (parentId) {
		const target = findNode(ui.draft.nodes, parentId).node;
		target.children = target.children || [];
		target.children.push(info.node);
	} else {
		ui.draft.nodes.push(info.node);
	}
	ui.selected = id;
	ui.scrollTo = id;
	markDirty();
}

function renderMovePicker(box) {
	const info = findNode(ui.draft.nodes, ui.movePick);
	const close = () => { ui.movePick = null; render(); };
	const pick = parentId => { ui.movePick = null; moveNodeInto(info.node.id, parentId); render(); };
	const inside = [];
	walk([info.node], c => inside.push(c.id));
	const currentParent = info.parent ? info.parent.id : "";
	box.appendChild(h("div", { class: "section-title" }, t("moveToTitle", { name: info.node.name })));
	const list = h("div", { class: "scroll dialog-list" });
	box.appendChild(list);
	if (currentParent) {
		list.appendChild(h("div", { class: "row", onclick: () => pick("") }, h("span", { class: "name" }, t("moveToTop"))));
	}
	walk(ui.draft.nodes, (c, depth) => {
		if (inside.indexOf(c.id) < 0 && c.id !== currentParent) {
			list.appendChild(h("div", { class: "row", style: "padding-left:" + (10 + depth * 20) + "px", onclick: () => pick(c.id) },
				h("span", { class: "name" }, c.name)));
		}
	});
	box.appendChild(h("div", { class: "toolbar end" }, h("button", { class: "btn small", onclick: close }, t("cancel"))));
}

function openSuggestions(parentId) {
	ui.suggest = { parent: parentId, items: [], pending: true, error: "", filter: "" };
	send("suggest", { parent: parentId, tree: ui.draft });
	render();
}

function renderSuggestions(detail) {
	const s = ui.suggest;
	const parent = s.parent ? findNode(ui.draft.nodes, s.parent) : null;
	detail.appendChild(h("div", { class: "section-title" }, parent ? t("suggestUnder", { parent: parent.node.name }) : t("suggestTitle")));
	detail.appendChild(h("div", { class: "help" }, t("suggestHelp")));
	detail.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small", onclick: () => addNode(s.parent || null) }, t("suggestBlank")),
		h("span", { class: "spacer", style: "flex:1" }),
		h("button", { class: "btn small", onclick: () => { ui.suggest = null; render(); } }, t("cancel"))));
	if (s.error) {
		detail.appendChild(h("div", { class: "error" }, s.error));
	}
	detail.appendChild(h("div", { class: "search-bar" },
		h("input", { type: "text", value: s.filter, placeholder: t("suggestFilter"), oninput: e => { s.filter = e.target.value; renderSuggestionList(); } })));
	detail.appendChild(h("div", { id: "suggestion-list", class: "column" }));
	renderSuggestionList();
}

function renderSuggestionList() {
	const box = document.getElementById("suggestion-list");
	const s = ui.suggest;
	if (!box || !s) {
		return;
	}
	box.innerHTML = "";
	if (s.pending && !s.items.length) {
		box.appendChild(h("div", { class: "empty" }, t("suggestPending")));
		return;
	}
	const f = s.filter.trim().toLowerCase();
	const shown = s.items.filter(i => !f || [i.name, i.context || "", i.source].some(x => x.toLowerCase().indexOf(f) >= 0));
	if (!shown.length) {
		box.appendChild(h("div", { class: "empty" }, t("suggestNone")));
		return;
	}
	shown.forEach(i => {
		box.appendChild(h("div", { class: "row", onclick: () => addNode(s.parent || null, i) },
			h("span", { class: "name" }, i.name, i.context ? h("span", { class: "context" }, " (" + i.context + ")") : null),
			h("span", { class: "meta", "data-tip": t("suggestCountHelp", { owned: i.owned || 0, count: i.count }) }, t("suggestCount", { owned: i.owned || 0, count: i.count })),
			h("span", { class: "tag" }, i.source)));
	});
}

function addNode(parentId, suggestion) {
	const node = {
		id: newId(), name: suggestion ? suggestion.name : t("newCategory"), storage: true, quickStore: false, crafting: false, priority: 0,
		match: suggestion ? clone(suggestion.match) : {}, children: [],
	};
	ui.suggest = null;
	ui.scrollTo = node.id;
	if (parentId) {
		const info = findNode(ui.draft.nodes, parentId);
		info.node.children = info.node.children || [];
		info.node.children.push(node);
	} else {
		ui.draft.nodes.push(node);
	}
	ui.selected = node.id;
	markDirty();
	render();
}

function moveNode(info, delta) {
	const sibs = siblingsOf(info);
	const to = info.index + delta;
	if (to < 0 || to >= sibs.length) {
		return;
	}
	sibs.splice(info.index, 1);
	sibs.splice(to, 0, info.node);
	markDirty();
	render();
}

function removeNode(info) {
	siblingsOf(info).splice(info.index, 1);
	if (ui.selected && !findNode(ui.draft.nodes, ui.selected)) {
		ui.selected = info.parent ? info.parent.id : null;
	}
	markDirty();
	render();
}

function setOrDelete(obj, key, value) {
	const empty = value === undefined || value === null || value === "" ||
		(Array.isArray(value) && !value.length) ||
		(typeof value === "object" && !Array.isArray(value) && !Object.keys(value).length);
	if (empty) {
		delete obj[key];
	} else {
		obj[key] = value;
	}
}

function splitList(text) {
	return text.split(",").map(s => s.trim()).filter(s => s.length);
}

function checkGroup(m, key, options, labelPrefix) {
	const current = listOf(m[key]);
	return h("div", { class: "checks" }, options.map(opt =>
		h("label", null,
			h("input", {
				type: "checkbox", checked: current.indexOf(opt) >= 0,
				onchange: e => {
					const next = listOf(m[key]).filter(x => x !== opt);
					if (e.target.checked) {
						next.push(opt);
					}
					setOrDelete(m, key, next);
					markDirty();
					render();
				},
			}),
			" " + t(labelPrefix + opt))));
}

function textField(label, value, onCommit, placeholder) {
	return h("div", { class: "field" },
		h("label", null, label),
		h("input", { type: "text", value: value, placeholder: placeholder || "", onchange: e => { onCommit(e.target.value); markDirty(); render(); } }));
}

function rangeField(m, key, label) {
	const r = m[key] || {};
	const commit = (which, text) => {
		const next = Object.assign({}, m[key] || {});
		const num = parseFloat(text);
		if (isNaN(num)) {
			delete next[which];
		} else {
			next[which] = num;
		}
		setOrDelete(m, key, next);
		markDirty();
		render();
	};
	return h("div", { class: "field" },
		h("label", null, label),
		h("input", { type: "number", value: r.min !== undefined ? String(r.min) : "", placeholder: t("min"), onchange: e => commit("min", e.target.value) }),
		h("input", { type: "number", value: r.max !== undefined ? String(r.max) : "", placeholder: t("max"), onchange: e => commit("max", e.target.value) }));
}

function triField(m, key, label) {
	const v = m[key] === undefined ? "any" : (m[key] ? "yes" : "no");
	return h("div", { class: "field" },
		h("label", null, label),
		dropdown(v, ["any", "yes", "no"].map(o => [o, t("tri" + o)]), x => {
			setOrDelete(m, key, x === "any" ? undefined : x === "yes");
			markDirty();
		}));
}

function renderNodeEditor(detail, info) {
	const n = info.node;
	n.match = n.match || {};
	const m = n.match;

	detail.appendChild(h("div", { class: "section-title" }, t("nodeTitle")));
	detail.appendChild(textField(t("fieldName"), n.name, v => { n.name = v.trim() || n.name; }));
	detail.appendChild(h("div", { class: "field" },
		h("label", null, t("fieldOwnsStorage")),
		h("input", { type: "checkbox", checked: n.storage, onchange: e => { n.storage = e.target.checked; markDirty(); render(); } }),
		h("span", { class: "help" }, t("ownsStorageHelp"))));
	detail.appendChild(h("div", { class: "field" },
		h("label", null, t("fieldQuickStore")),
		h("input", { type: "checkbox", checked: n.quickStore, onchange: e => { n.quickStore = e.target.checked; markDirty(); render(); } }),
		h("span", { class: "help" }, t("quickStoreHelp"))));
	const quickNote = inheritedNote(n, "quickStore");
	if (quickNote) {
		detail.appendChild(quickNote);
	}
	detail.appendChild(h("div", { class: "field" },
		h("label", null, t("fieldCrafting")),
		h("input", { type: "checkbox", checked: !!n.crafting, onchange: e => { n.crafting = e.target.checked; markDirty(); render(); } }),
		h("span", { class: "help" }, t(CRAFTING_HELP[ui.data.craftingReach] || CRAFTING_HELP[1]))));
	const craftNote = inheritedNote(n, "crafting");
	if (craftNote) {
		detail.appendChild(craftNote);
	}
	detail.appendChild(h("div", { class: "field" },
		h("label", null, t("fieldPriority")),
		h("input", { type: "number", step: "1", value: String(n.priority || 0), onchange: e => { n.priority = parseInt(e.target.value, 10) || 0; markDirty(); render(); } }),
		h("span", { class: "help" }, t("priorityHelp"))));
	if (n.requires && n.requires.length) {
		detail.appendChild(h("div", { class: "help" }, t(ui.inactive.indexOf(n.id) >= 0 ? "requiresMissing" : "requiresNote", { plugins: n.requires.join(", ") })));
	}

	renderItems(detail, n);

	detail.appendChild(h("div", { class: "section-title" }, t("ruleTitle")));
	if (info.parent) {
		detail.appendChild(h("div", { class: "help" }, t("ruleWithin", { parent: info.parent.name })));
	}
	const summary = h("div", { id: "match-summary", class: "summary" });
	detail.appendChild(summary);
	renderSummary(summary, n);

	detail.appendChild(h("div", { class: "subsection-title" }, t("conditionsAll")));
	const ctx = { node: n, summary: summary, types: effectiveTypes(info) };
	renderConditions(detail, m, Object.assign({ where: -1 }, ctx));
	renderOptions(detail, m, ctx);
	renderAdvanced(detail, n, m);
}

// the rule a_where points at: the category's own conditions when -1, else that option
function matchAt(node, where) {
	return where < 0 ? node.match : node.match.anyOf[where];
}

function writeKeywords(m, sets) {
	const next = {};
	setOrDelete(next, "anyOf", sets.anyOf);
	setOrDelete(next, "allOf", sets.allOf);
	setOrDelete(next, "noneOf", sets.noneOf);
	setOrDelete(m, "keywords", next);
}

function keywordsField(m, ctx) {
	const sets = keywordSets(m);
	// typing previews the summary on a copy; the rule changes when the field commits
	const preview = () => {
		const copy = clone(ctx.node);
		writeKeywords(matchAt(copy, ctx.where), sets);
		renderSummary(ctx.summary, copy);
	};
	const row = (which, label, cls, placeholder) => h("div", { class: "field sub" },
		h("label", { class: cls }, label),
		h("input", {
			type: "text", value: sets[which].join(", "), placeholder: placeholder || "",
			oninput: e => { sets[which] = splitList(e.target.value); preview(); },
			onchange: e => { sets[which] = splitList(e.target.value); writeKeywords(m, sets); markDirty(); render(); },
		}),
		h("button", {
			class: "btn tiny", "data-tip": t("kwPickHelp"),
			onclick: () => { ui.kwPick = { which: which, where: ctx.where, form: null, name: "", keywords: null, filter: "" }; ui.playerItems = null; send("playerItems"); render(); },
		}, "+"));
	return h("div", null,
		h("div", { class: "field" }, h("label", null, t("fieldKeywords"))),
		row("anyOf", t("fieldKeywordsAny"), "kw-any", t("keywordPlaceholder")),
		row("allOf", t("fieldKeywordsAll"), "kw-all"),
		row("noneOf", t("fieldKeywordsNone"), "kw-none"));
}

function slotsField(m) {
	const slots = Array.isArray(m.slots) || typeof m.slots === "number" ? { anyOf: listOf(m.slots) } : (m.slots || {});
	return textField(t("fieldSlots"), (slots.anyOf || []).join(", "), v => {
		const next = Object.assign({}, slots);
		setOrDelete(next, "anyOf", splitList(v).map(x => parseInt(x, 10)).filter(x => x >= 30 && x <= 61));
		setOrDelete(m, "slots", next);
	}, "32, 46");
}

function nameField(m) {
	const name = typeof m.name === "string" ? { contains: m.name } : (m.name || {});
	return textField(t("fieldNameContains"), name.contains || "", v => {
		const next = Object.assign({}, name);
		setOrDelete(next, "contains", v.trim());
		setOrDelete(m, "name", next);
	});
}

const checkField = (options, prefix) => (m, ctx, c) => h("div", { class: "field" }, h("label", null, c.label()), checkGroup(m, c.key, options, prefix));

// what a set of conditions can hold; type limits a condition to rules for that item type
const CONDITIONS = [
	{ key: "formType", label: () => t("fieldFormType"), always: true, draw: checkField(FORM_TYPES, "type") },
	{ key: "armorType", label: () => t("fieldArmorType"), type: "Armor", draw: checkField(ARMOR_TYPES, "armor") },
	{ key: "weaponType", label: () => t("fieldWeaponType"), type: "Weapon", draw: checkField(WEAPON_TYPES, "weapon") },
	{ key: "alchemyType", label: () => t("fieldAlchemyType"), type: "Potion", draw: checkField(ALCH_TYPES, "alch") },
	{ key: "bookType", label: () => t("fieldBookType"), type: "Book", draw: checkField(BOOK_TYPES, "book") },
	{ key: "keywords", label: () => t("fieldKeywords"), always: true, draw: keywordsField },
	{ key: "slots", label: () => t("fieldSlots"), type: "Armor", draw: slotsField },
	{ key: "weight", label: () => t("fieldWeight"), draw: m => rangeField(m, "weight", t("fieldWeight")) },
	{ key: "value", label: () => t("fieldValue"), draw: m => rangeField(m, "value", t("fieldValue")) },
	{ key: "valuePerWeight", label: () => t("fieldValuePerWeight"), draw: m => rangeField(m, "valuePerWeight", t("fieldValuePerWeight")) },
	{ key: "enchanted", label: () => t("fieldEnchanted"), draw: m => triField(m, "enchanted", t("fieldEnchanted")) },
	{ key: "tempered", label: () => t("fieldTempered"), draw: m => triField(m, "tempered", t("fieldTempered")) },
	{ key: "stolen", label: () => t("fieldStolen"), draw: m => triField(m, "stolen", t("fieldStolen")) },
	{ key: "name", label: () => t("fieldNameContains"), draw: nameField },
	{ key: "plugin", label: () => t("fieldPlugin"), draw: m => textField(t("fieldPlugin"), listOf(m.plugin).join(", "), v => setOrDelete(m, "plugin", splitList(v)), "e.g. Skyrim.esm") },
];

// one set of conditions: those set or just added, each removable, and a menu adding the rest
// a_ctx: { node, summary, types, where }; the category's own conditions always show type and keywords
function renderConditions(box, m, ctx) {
	const types = listOf(m.formType).length ? listOf(m.formType) : ctx.types;
	const tag = key => ctx.node.id + "/" + ctx.where + "/" + key;
	const shown = c => m[c.key] !== undefined || ui.addedConditions.indexOf(tag(c.key)) >= 0 || (c.always && ctx.where < 0);
	CONDITIONS.filter(shown).forEach(c => {
		const el = c.draw(m, ctx, c);
		if (m[c.key] !== undefined || !c.always || ctx.where >= 0) {
			(el.firstChild && el.firstChild.className === "field" ? el.firstChild : el).appendChild(h("button", {
				class: "btn tiny", "data-tip": t("removeCondition"),
				onclick: () => {
					delete m[c.key];
					ui.addedConditions = ui.addedConditions.filter(x => x !== tag(c.key));
					markDirty();
					render();
				},
			}, "\u00d7"));
		}
		box.appendChild(el);
	});
	const fixed = (label, value) => box.appendChild(h("div", { class: "field" }, h("label", null, label), h("span", { class: "value" }, value)));
	if (m.formId) {
		fixed(t("fieldFormIds"), listOf(m.formId).join(", "));
	}
	if (m.inList) {
		fixed(t("fieldInList"), listOf(m.inList).join(", "));
	}
	if (m.notInList) {
		fixed(t("fieldNotInList"), listOf(m.notInList).join(", "));
	}
	const more = CONDITIONS.filter(c => !shown(c) && (!c.type || types.indexOf(c.type) >= 0));
	if (more.length) {
		box.appendChild(h("div", { class: "toolbar" }, menuButton(t("addCondition"), more.map(c => ({
			label: c.label(), onclick: () => ui.addedConditions.push(tag(c.key)),
		})))));
	}
}

// the alternatives: an item must also match any one of them
function renderOptions(detail, m, ctx) {
	const options = m.anyOf || [];
	if (options.length) {
		detail.appendChild(h("div", { class: "subsection-title" }, t("optionsTitle")));
	}
	options.forEach((option, i) => {
		if (i > 0) {
			detail.appendChild(h("div", { class: "option-or" }, t("optionOr")));
		}
		const card = h("div", { class: "option" }, h("div", { class: "option-head" },
			h("span", null, t("optionTitle", { n: i + 1 })),
			h("button", {
				class: "btn tiny", "data-tip": t("removeOption"),
				onclick: () => {
					m.anyOf.splice(i, 1);
					if (!m.anyOf.length) {
						delete m.anyOf;
					}
					markDirty();
					render();
				},
			}, "\u00d7")));
		if (option.anyOf) {
			card.appendChild(h("div", { class: "value" }, summarize(option)));
			card.appendChild(h("div", { class: "help" }, t("optionNested")));
		} else {
			renderConditions(card, option, Object.assign({}, ctx, { where: i }));
		}
		detail.appendChild(card);
	});
	detail.appendChild(h("div", { class: "toolbar" }, h("button", {
		class: "btn small", "data-tip": t("addOptionHelp"),
		onclick: () => {
			m.anyOf = m.anyOf || [];
			m.anyOf.push({});
			markDirty();
			render();
		},
	}, t("addOption"))));
}

// Choose a carried item, then one of its keywords, for the keyword set ui.kwPick.which of the selected category
function renderKeywordPicker(box) {
	const k = ui.kwPick;
	const close = () => { ui.kwPick = null; render(); };
	if (!k.form) {
		box.appendChild(h("div", { class: "section-title" }, t("kwPickItemTitle")));
		box.appendChild(h("div", { class: "search-bar" },
			h("input", { type: "text", value: k.filter, placeholder: t("keepFilter"), oninput: e => { k.filter = e.target.value; renderKeywordItems(); } })));
		box.appendChild(h("div", { id: "kw-item-list", class: "scroll dialog-list" }));
		renderKeywordItems();
		box.appendChild(h("div", { class: "toolbar end" }, h("button", { class: "btn small", onclick: close }, t("cancel"))));
		return;
	}
	box.appendChild(h("div", { class: "section-title" }, t("kwPickKeywordTitle", { name: k.name })));
	const list = h("div", { class: "scroll dialog-list" });
	box.appendChild(list);
	if (k.keywords === null) {
		list.appendChild(h("div", { class: "empty" }, t("loading")));
	} else if (!k.keywords.length) {
		list.appendChild(h("div", { class: "empty" }, t("kwPickNone")));
	} else {
		k.keywords.forEach(kwd => {
			list.appendChild(h("div", {
				class: "row", onclick: () => {
					const info = ui.selected ? findNode(ui.draft.nodes, ui.selected) : null;
					const target = info ? matchAt(info.node, k.where === undefined ? -1 : k.where) : null;
					if (target) {
						const sets = keywordSets(target);
						if (sets[k.which].indexOf(kwd) < 0) {
							sets[k.which].push(kwd);
						}
						writeKeywords(target, sets);
						markDirty();
					}
					close();
				},
			}, h("span", { class: "name" }, kwd)));
		});
	}
	box.appendChild(h("div", { class: "toolbar end" },
		h("button", { class: "btn small", onclick: () => { k.form = null; render(); } }, t("back")),
		h("button", { class: "btn small", onclick: close }, t("cancel"))));
}

// the carried items in the keyword picker, redrawn alone so typing in its filter keeps focus
function renderKeywordItems() {
	const list = document.getElementById("kw-item-list");
	const k = ui.kwPick;
	if (!list || !k) {
		return;
	}
	list.innerHTML = "";
	if (ui.playerItems === null) {
		list.appendChild(h("div", { class: "empty" }, t("loading")));
		return;
	}
	const f = k.filter.trim().toLowerCase();
	ui.playerItems.filter(i => !f || i.name.toLowerCase().indexOf(f) >= 0).slice(0, 200).forEach(i => {
		list.appendChild(h("div", { class: "row", onclick: () => { k.form = i.form; k.name = i.name; k.keywords = null; send("itemKeywords", { form: i.form }); render(); } },
			h("span", { class: "name" }, i.name)));
	});
}

// a_name is a_form itself when the plugin could not find it
function formLabel(name, form) {
	return h("span", { class: "name" }, name, name === form ? null : h("span", { class: "context" }, " (" + form + ")"));
}

// Items the category always takes, whatever its conditions say
function renderItems(detail, n) {
	n.items = n.items || [];
	detail.appendChild(h("div", { class: "section-title" }, t("itemsTitle")));
	detail.appendChild(h("div", { class: "help" }, t("itemsHelp")));
	const names = ui.data.itemNames || {};
	n.items.forEach(ref => {
		detail.appendChild(h("div", { class: "row" },
			formLabel(names[ref] || ui.pickedNames[ref] || ref, ref),
			h("button", {
				class: "btn small", onclick: () => {
					n.items = n.items.filter(x => x !== ref);
					if (!n.items.length) {
						delete n.items;
					}
					markDirty();
					render();
				},
			}, t("remove"))));
	});
	if (!n.items.length) {
		delete n.items;
	}
	renderItemPicker(detail, "items:" + n.id, i => {
		n.items = n.items || [];
		if (n.items.indexOf(i.form) < 0) {
			n.items.push(i.form);
		}
		ui.pickedNames[i.form] = i.name;
		markDirty();
		render();
	});
}

function effectiveTypes(info) {
	let types = listOf(info.node.match && info.node.match.formType);
	let cur = info;
	while (!types.length && cur && cur.parent) {
		cur = findNode(ui.draft.nodes, cur.parent.id);
		types = listOf(cur.node.match && cur.node.match.formType);
	}
	return types;
}

function renderAdvanced(detail, n, m) {
	detail.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small", onclick: () => { ui.advancedOpen = !ui.advancedOpen; render(); } },
			ui.advancedOpen ? t("advancedHide") : t("advancedShow"))));
	if (!ui.advancedOpen) {
		return;
	}
	detail.appendChild(h("div", { class: "help" }, t("advancedHelp")));
	// Enter types no line break in PrismaUI, so the box adds it
	const area = h("textarea", {
		spellcheck: "false", rows: "12",
		onkeydown: e => {
			if (e.key === "Enter") {
				e.preventDefault();
				const at = area.selectionStart;
				area.value = area.value.slice(0, at) + "\n" + area.value.slice(area.selectionEnd);
				area.selectionStart = area.selectionEnd = at + 1;
			}
		},
	});
	area.value = JSON.stringify(m, null, 2);
	detail.appendChild(area);
	detail.appendChild(h("div", { class: "toolbar" },
		h("button", {
			class: "btn small", onclick: () => {
				try {
					const parsed = JSON.parse(area.value);
					if (typeof parsed !== "object" || Array.isArray(parsed) || parsed === null) {
						throw new Error(t("advancedNotObject"));
					}
					n.match = parsed;
					markDirty();
				} catch (e) {
					ui.editorError = t("advancedInvalid", { error: e.message });
				}
				render();
			},
		}, t("advancedApply"))));
}

// ---- settings ----

function renderSettings(main) {
	const col = h("div", { id: "settings", class: "column scroll" });
	main.appendChild(col);
	const d = ui.data;

	col.appendChild(h("div", { class: "section-title" }, t("settingSortPrompt")));
	col.appendChild(h("div", { class: "checks" }, ["ask", "always", "never"].map(v =>
		h("label", null,
			h("input", { type: "radio", name: "sortPrompt", checked: d.sortPrompt === v, onchange: () => send("setSortPrompt", { value: v }) }),
			" " + t("sortPrompt_" + v)))));

	col.appendChild(h("div", { class: "section-title" }, t("settingStoring")));
	col.appendChild(h("div", { class: "checks" },
		h("label", null,
			h("input", { type: "checkbox", checked: d.confirmStore !== false, onchange: e => send("setConfirmStore", { on: e.target.checked }) }),
			" " + t("settingConfirmStore"))));

	col.appendChild(h("div", { class: "section-title" }, t("settingKeep")));
	col.appendChild(h("div", { class: "help" }, t("keepHelp")));
	renderKeep(col, d.keep || [], "");
	col.appendChild(h("div", { class: "section-title" }, t("settingNever")));
	col.appendChild(h("div", { class: "help" }, t("neverHelp")));
	renderNever(col, d.neverStore || [], "");

	renderFollowerRules(col, d.followers || { present: [], rules: {} });

	col.appendChild(h("div", { class: "section-title" }, t("settingChestModel")));
	if (d.chestModelFromIni) {
		col.appendChild(h("div", { class: "help" }, t("chestModelFromIni")));
	} else {
		col.appendChild(h("div", { class: "field" },
			h("label", null, t("chestModelLabel")),
			dropdown(d.chestModel, (d.chestModels || []).map(m => [m.id, m.name]), id => send("setChestModel", { id: id }))));
	}

	col.appendChild(h("div", { class: "section-title" }, t("settingHotkeys")));
	col.appendChild(h("div", { class: "help" }, t("hotkeysHelp")));
	[["quickStore", t("hotkeyQuickStore")], ["storeAll", t("hotkeyStoreAll")], ["open", t("hotkeyOpen")]].forEach(([action, label]) => {
		const bound = (d.hotkeys || {})[action];
		const waiting = d.binding === action;
		col.appendChild(h("div", { class: "row" },
			h("span", { class: "name" }, label),
			h("span", { class: "meta" }, waiting ? t("hotkeyWaiting") : bound || t("hotkeyNone")),
			waiting ? null : h("button", { class: "btn small", onclick: () => send("bindHotkey", { action: action }) }, t("hotkeySet")),
			bound && !waiting ? h("button", { class: "btn small", onclick: () => send("clearHotkey", { action: action }) }, t("hotkeyClear")) : null));
	});

	col.appendChild(h("div", { class: "section-title" }, t("settingShare")));
	col.appendChild(h("div", { class: "help" }, t("shareHelp")));
	const exportNow = () => {
		if (ui.exportName.trim()) {
			send("exportTree", { name: ui.exportName.trim() });
		}
	};
	col.appendChild(h("div", { class: "search-bar" },
		h("input", { type: "text", value: ui.exportName, placeholder: t("exportPlaceholder"),
			oninput: e => { ui.exportName = e.target.value; }, onkeydown: e => { if (e.key === "Enter") { exportNow(); } } }),
		h("button", { class: "btn small", onclick: exportNow }, t("exportButton"))));
	(d.exports || []).forEach(x => {
		col.appendChild(h("div", { class: "row" },
			h("span", { class: "name" }, x.name),
			h("button", {
				class: "btn small",
				onclick: () => confirmDialog(t("importTitle", { name: x.name }), t("presetWarning"), t("importConfirm"), () => send("importTree", { id: x.id })),
			}, t("importButton"))));
	});
	if (!(d.exports || []).length) {
		col.appendChild(h("div", { class: "help" }, t("noExports")));
	}

	col.appendChild(h("div", { class: "section-title" }, t("settingResort")));
	col.appendChild(h("div", { class: "help" }, t("resortHelp")));
	col.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small", onclick: () => confirmDialog(t("resortTitle"), t("resortHelp"), t("resortConfirm"), () => send("resortAll")) }, t("resortButton"))));

	col.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small", onclick: () => { ui.settingsAdvanced = !ui.settingsAdvanced; render(); } },
			ui.settingsAdvanced ? t("advancedHide") : t("advancedShow"))));
	if (!ui.settingsAdvanced) {
		return;
	}
	col.appendChild(h("div", { class: "section-title" }, t("settingReloadIni")));
	col.appendChild(h("div", { class: "help" }, t("reloadIniHelp")));
	col.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small", onclick: () => send("reloadIni") }, t("reloadIniButton"))));
	col.appendChild(h("div", { class: "section-title" }, t("settingReturn")));
	col.appendChild(h("div", { class: "help" }, t("returnHelp")));
	col.appendChild(h("div", { class: "toolbar" },
		h("button", { class: "btn small danger", onclick: () => confirmDialog(t("returnTitle"), t("returnHelp"), t("returnConfirm"), () => send("returnAll")) }, t("returnButton"))));
}

// the "Add" button for a list of items, or the filterable list of what the player carries once it is open
// a_who: empty for the player, "@followers" for every follower, or one follower's reference
function rulesMessage(op, who, fields) {
	send(op, who ? Object.assign({ who: who }, fields) : fields);
}

function renderKeep(col, keep, who) {
	if (!keep.length) {
		col.appendChild(h("div", { class: "empty" }, t("keepNone")));
	}
	keep.forEach(k => {
		col.appendChild(h("div", { class: "row" },
			formLabel(k.name, k.form),
			h("input", { type: "number", min: "1", value: String(k.count), onchange: e => rulesMessage("keepSet", who, { form: k.form, count: Math.max(0, parseInt(e.target.value, 10) || 0) }) }),
			h("button", { class: "btn small", onclick: () => rulesMessage("keepSet", who, { form: k.form, count: 0 }) }, t("remove"))));
	});
	renderItemPicker(col, "keep" + who, i => rulesMessage("keepSet", who, { form: i.form, count: Math.max(1, i.count) }), who);
}

function renderNever(col, never, who) {
	col.appendChild(h("div", { class: "row" },
		h("span", { class: "name" }, t("neverQuestItems")),
		h("span", { class: "meta" }, t("neverAlways"))));
	never.forEach(n => {
		col.appendChild(h("div", { class: "row" },
			formLabel(n.name, n.form),
			h("button", { class: "btn small", onclick: () => rulesMessage("neverStoreSet", who, { form: n.form, on: false }) }, t("remove"))));
	});
	renderItemPicker(col, "never" + who, i => rulesMessage("neverStoreSet", who, { form: i.form, on: true }), who);
}

function renderFollowerRules(col, f) {
	const all = "@followers";
	const choices = [[all, t("followersAll")]];
	f.present.forEach(p => choices.push([p.ref, p.name]));
	Object.keys(f.rules).filter(ref => ref !== all && !f.present.some(p => p.ref === ref)).forEach(ref => choices.push([ref, f.rules[ref].name || ref]));
	if (!choices.some(c => c[0] === ui.followerWho)) {
		ui.followerWho = all;
	}
	const who = ui.followerWho;
	const rules = f.rules[who] || { neverStore: [], keep: [] };
	col.appendChild(h("div", { class: "section-title" }, t("settingFollowers")));
	col.appendChild(h("div", { class: "help" }, t("followersHelp")));
	col.appendChild(h("div", { class: "field" },
		h("label", null, t("followersRulesFor")),
		dropdown(who, choices, ref => { ui.followerWho = ref; })));
	if (who !== all) {
		col.appendChild(h("div", { class: "help" }, t("followerOwnHelp")));
	}
	col.appendChild(h("div", { class: "subsection-title" }, t("settingKeep")));
	renderKeep(col, rules.keep || [], who);
	col.appendChild(h("div", { class: "subsection-title" }, t("settingNever")));
	renderNever(col, rules.neverStore || [], who);
}

// a_who: for a follower's list, which followers' items to offer beside the player's
function renderItemPicker(col, which, onPick, who) {
	if (ui.pickerFor !== which || ui.playerItems === null) {
		col.appendChild(h("div", { class: "toolbar" }, h("button", {
			class: "btn small", onclick: () => { ui.pickerFor = which; ui.pickerWho = who || ""; ui.itemFilter = ""; send("playerItems", who ? { who: who } : undefined); },
		}, t("itemAdd"))));
		return;
	}
	col.appendChild(h("div", { class: "search-bar" },
		h("input", { type: "text", value: ui.itemFilter, placeholder: t("keepFilter"), oninput: e => { ui.itemFilter = e.target.value; renderPicker(); } }),
		h("button", { class: "btn small", onclick: () => { ui.playerItems = null; ui.pickerFor = null; render(); } }, t("done"))));
	col.appendChild(h("div", { id: "picker", class: "scroll", style: "max-height:200px" }));
	ui.pickerPick = onPick;
	setTimeout(renderPicker, 0);
}

function renderPicker() {
	const box = document.getElementById("picker");
	if (!box || !ui.playerItems) {
		return;
	}
	box.innerHTML = "";
	const f = ui.itemFilter.toLowerCase();
	ui.playerItems.filter(i => !f || i.name.toLowerCase().indexOf(f) >= 0).slice(0, 100).forEach(i => {
		box.appendChild(h("div", { class: "row", onclick: () => ui.pickerPick(i) },
			h("span", { class: "name" }, i.name),
			ui.pickerWho ? h("span", { class: "meta" }, i.from || t("pickerYou")) : null,
			h("span", { class: "meta" }, String(i.count))));
	});
}

// ---- startup ----

// ---- tooltips: PrismaUI draws none for title attributes, so data-tip gets this box instead ----

const TIP_DELAY_MS = 400;
let tipFor = null;  // the element whose tip is pending or shown

function tipOf(el) {
	while (el) {
		if (el.getAttribute && el.getAttribute("data-tip")) {
			return el;
		}
		el = el.parentNode;
	}
	return null;
}

function hideTip() {
	tipFor = null;
	const box = document.getElementById("tooltip");
	if (box) {
		box.className = "";
	}
}

document.addEventListener("mouseover", e => {
	const el = tipOf(e.target);
	if (el === tipFor) {
		return;
	}
	hideTip();
	if (!el) {
		return;
	}
	tipFor = el;
	const x = e.clientX || 0;
	const y = e.clientY || 0;
	setTimeout(() => {
		if (tipFor !== el) {
			return;
		}
		let box = document.getElementById("tooltip");
		if (!box) {
			box = document.createElement("div");
			box.setAttribute("id", "tooltip");
			document.body.appendChild(box);
		}
		box.textContent = el.getAttribute("data-tip");
		const width = window.innerWidth || 1920;
		box.setAttribute("style", (x > width - 380 ? "right:" + (width - x + 12) : "left:" + (x + 14)) + "px;top:" + (y + 18) + "px");
		box.className = "show";
	}, TIP_DELAY_MS);
});

document.addEventListener("mouseout", e => {
	if (!e.relatedTarget || tipOf(e.relatedTarget) !== tipFor) {
		hideTip();
	}
});

document.addEventListener("mousedown", hideTip);

document.addEventListener("keydown", e => {
	if (e.key === "Escape") {
		onEscape();
		return;
	}
	if (ui.menu && menuKey(e.key)) {
		e.preventDefault && e.preventDefault();
		return;
	}
	const typing = e.target && (e.target.tagName === "INPUT" || e.target.tagName === "TEXTAREA" || e.target.tagName === "SELECT");
	if (ui.tab === "categories" && e.ctrlKey && !typing && !ui.menu && !ui.dialog && !ui.suggest && !ui.kwPick && !ui.movePick) {
		const key = (e.key || "").toLowerCase();
		if (key === "z" && !e.shiftKey) {
			stepDraft(false);
		} else if (key === "y" || (key === "z" && e.shiftKey)) {
			stepDraft(true);
		}
	}
});

(function handshake() {
	if (typeof window.bcRequest === "function") {
		send("ready");
	} else {
		setTimeout(handshake, 100);
	}
})();
