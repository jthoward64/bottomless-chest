// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

// Plays the plugin's part for the chest's window in a browser: answers every request with sample
// data, keeps what the window changes, and logs each request to the console.

"use strict";

(function () {
	const ROOT = "../../";
	const PRESET_FILES = ["vanilla", "detailed", "minimal", "ocf", "boobies"];

	const inventory = [
		{ form: "Skyrim.esm|0x12EB7", name: "Iron Sword", count: 1, keywords: ["VendorItemWeapon", "WeapMaterialIron", "WeapTypeSword"] },
		{ form: "Skyrim.esm|0x3EADD", name: "Potion of Minor Healing", count: 7, keywords: ["VendorItemPotion"] },
		{ form: "Skyrim.esm|0x64B2E", name: "Red Apple", count: 3, keywords: ["GiftChildSpecial", "VendorItemFood"] },
		{ form: "Skyrim.esm|0x34C5D", name: "Nord Mead", count: 2, keywords: ["VendorItemFood"] },
		{ form: "Skyrim.esm|0x5ACE4", name: "Iron Ingot", count: 12, keywords: ["VendorItemOreIngot"] },
		{ form: "Skyrim.esm|0xA", name: "Lockpick", count: 23, keywords: ["VendorItemTool"] },
		{ form: "Skyrim.esm|0xF", name: "Gold", count: 1450, keywords: [] },
		{ form: "Skyrim.esm|0x13989", name: "Leather Boots", count: 1, keywords: ["ArmorBoots", "ArmorLight", "ArmorMaterialLeather", "VendorItemArmor"] },
	];
	const stored = [
		{ storage: "weapons", form: "Skyrim.esm|0x13982", name: "Steel Sword", count: 2, value: 45, weight: 10 },
		{ storage: "weapons", form: "Skyrim.esm|0x13982", name: "Steel Sword of Embers", count: 1, value: 310, weight: 10, enchanted: true, stolen: true },
		{ storage: "weapons", form: "Skyrim.esm|0x139B5", name: "Elven Bow", count: 1, value: 470, weight: 12, tempered: true },
		{ storage: "armor", form: "Skyrim.esm|0x13961", name: "Steel Armor", count: 1, value: 275, weight: 35 },
		{ storage: "potions", form: "Skyrim.esm|0x3EADE", name: "Potion of Healing", count: 11, value: 36, weight: 0.5 },
		{ storage: "@sorting", form: "Skyrim.esm|0x1D4EC", name: "Silver Ring", count: 1, value: 30, weight: 0.2 },
	];
	const lost = [{ id: "old-clothing", name: "Old clothing (removed)", count: 37 }];

	const state = {
		type: "state",
		mode: "launcher",
		tree: { preset: "vanilla", nodes: [] },
		presets: [],
		sortPrompt: "ask",
		keep: [{ form: "Skyrim.esm|0x3EADD", name: "Potion of Minor Healing", count: 10 }],
		neverStore: [{ form: "Skyrim.esm|0xF", name: "Gold" }, { form: "Skyrim.esm|0xA", name: "Lockpick" }],
		here: { cellName: "Breezehome", cellAllowed: false, cellBuiltIn: true, locationName: "Whiterun", locationAllowed: false, locationBuiltIn: false, safe: true },
		placed: true,
		inactive: [],
		lostAndFound: [],
		relicSearch: false,
		editorOpen: false,
		itemNames: {},
		exports: [],
		hotkeys: {},
		confirmStore: true,
		followers: { present: [{ ref: "Skyrim.esm|0xA2C94", name: "Lydia" }], rules: { "@followers": { neverStore: [], keep: [] } } },
		binding: "",
	};
	let presetTrees = {};
	let strings = null;  // until the files load; the loader then sends them and the state

	// what the plugin does when it loads a preset: ids from names under the parent's id, and defaults
	function normalise(nodes, parentId) {
		return nodes.map(n => {
			const slug = n.name.toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-+|-+$/g, "") || "node";
			const id = n.id || (parentId ? parentId + "/" + slug : slug);
			return Object.assign({ storage: false, quickStore: false, match: {} }, n, { id: id, children: normalise(n.children || [], id) });
		});
	}

	// the player's lists, or a follower rule set in the same shape
	function rulesFor(who) {
		if (!who) {
			return state;
		}
		const all = state.followers.rules;
		if (!all[who]) {
			const p = state.followers.present.find(x => x.ref === who);
			all[who] = { name: p ? p.name : who, neverStore: [], keep: [] };
		}
		return all[who];
	}

	function reply(msg) {
		setTimeout(() => window.bcReceive(JSON.stringify(msg)), 30);
	}

	function toast(text) {
		reply({ type: "toast", text: "[preview] " + text });
	}

	function nameOf(form) {
		const hit = inventory.concat(stored).find(i => i.form === form);
		return hit ? hit.name : form;
	}

	function sendState() {
		const names = {};
		(function walk(nodes) {
			nodes.forEach(n => {
				(n.items || []).forEach(ref => { names[ref] = nameOf(ref); });
				walk(n.children || []);
			});
		})(state.tree.nodes);
		state.itemNames = names;
		state.counts = {};
		state.stackCounts = { weapons: 24 };
		stored.forEach(i => { state.counts[i.storage] = (state.counts[i.storage] || 0) + i.count; });
		reply(state);
	}

	// every preset category as a suggestion, with a made-up but stable count
	function suggestions(parent) {
		const out = [];
		const seen = {};
		Object.keys(presetTrees).forEach(id => {
			(function walk(nodes) {
				nodes.forEach(n => {
					const key = n.name + JSON.stringify(n.match);
					if (!seen[key]) {
						seen[key] = true;
						let count = 0;
						for (const c of key) {
							count = (count * 31 + c.charCodeAt(0)) % 997;
						}
						out.push({ name: n.name, source: presetTrees[id].name, count: count + 3, owned: count % 4 === 0 ? 0 : count % 9, match: n.match || {} });
					}
					walk(n.children || []);
				});
			})(presetTrees[id].nodes);
		});
		out.sort((a, b) => b.owned - a.owned || b.count - a.count);
		return out.slice(0, parent ? 40 : 120);
	}

	function handle(req) {
		console.log("[preview] request", req);
		switch (req.op) {
		case "ready":
			if (strings) {
				reply({ type: "strings", strings: strings });
				sendState();
			}
			break;
		case "close":
			toast("the window would close here");
			break;
		case "saveTree":
			state.tree = req.tree;
			toast("categories saved");
			sendState();
			break;
		case "applyPreset":
			if (presetTrees[req.id]) {
				state.tree = { preset: req.id, nodes: normalise(presetTrees[req.id].nodes, "") };
			}
			sendState();
			break;
		case "setSortPrompt":
			state.sortPrompt = req.value;
			sendState();
			break;
		case "setEditorOpen":
			state.editorOpen = req.open;
			break;
		case "keepSet": {
			const rules = rulesFor(req.who);
			rules.keep = rules.keep.filter(k => k.form !== req.form);
			if (req.count > 0) {
				rules.keep.push({ form: req.form, name: nameOf(req.form), count: req.count });
			}
			sendState();
			break;
		}
		case "neverStoreSet": {
			const rules = rulesFor(req.who);
			rules.neverStore = rules.neverStore.filter(n => n.form !== req.form);
			if (req.on) {
				rules.neverStore.push({ form: req.form, name: nameOf(req.form) });
			}
			sendState();
			break;
		}
		case "previewStore":
			reply({ type: "storePreview", kind: req.kind, items: 42, followers: 1,
				storages: [{ name: "Ingredients", count: 23 }, { name: "Potions", count: 11 }, { name: "Weapons", count: 8 }] });
			break;
		case "setConfirmStore":
			state.confirmStore = req.on;
			sendState();
			break;
		case "storeFollowers":
			toast("stored what Lydia carries");
			break;
		case "allow":
			state.here[req.location ? "locationAllowed" : "cellAllowed"] = req.allow;
			sendState();
			break;
		case "playerItems":
			reply({ type: "playerItems", items: inventory.map(i => ({ form: i.form, name: i.name, count: i.count })) });
			break;
		case "itemKeywords": {
			const item = inventory.find(i => i.form === req.form);
			reply({ type: "itemKeywords", form: req.form, name: item ? item.name : req.form, keywords: item ? item.keywords : [] });
			break;
		}
		case "suggest":
			reply({ type: "suggestions", parent: req.parent, pending: true });
			setTimeout(() => reply({ type: "suggestions", parent: req.parent, items: suggestions(req.parent) }), 400);
			break;
		case "search": {
			const q = (req.query || "").toLowerCase();
			const key = { name: "name", value: "value", weight: "weight" }[req.sort] || "name";
			const results = stored.filter(s => s.name.toLowerCase().indexOf(q) >= 0)
				.filter(s => (!req.enchanted || s.enchanted) && (!req.tempered || s.tempered) && (!req.stolen || s.stolen))
				.map(s => Object.assign({ storageName: s.storage }, s))
				.sort((a, b) => key === "name" ? a.name.localeCompare(b.name) : b[key] - a[key]);
			reply({ type: "search", results: results, total: results.reduce((n, r) => n + r.count, 0), stacks: results.length, fuzzy: false });
			break;
		}
		case "bindHotkey":
			state.binding = req.action;
			sendState();
			setTimeout(() => {
				state.hotkeys[req.action] = "K";
				state.binding = "";
				toast("pretended K was pressed");
				sendState();
			}, 1000);
			break;
		case "clearHotkey":
			delete state.hotkeys[req.action];
			sendState();
			break;
		case "exportTree": {
			const id = req.name.replace(/[^A-Za-z0-9 _-]/g, "").trim().replace(/ +/g, "-");
			if (state.exports.some(x => x.id === id) && !req.overwrite) {
				reply({ type: "exportExists", name: req.name });
				break;
			}
			state.exports = state.exports.filter(x => x.id !== id).concat([{ id: id, name: req.name }]);
			toast("exported " + id + ".json");
			sendState();
			break;
		}
		case "rehome":
			state.lostAndFound = state.lostAndFound.filter(l => l.id !== req.storage);
			toast("moved into the sorting chest");
			sendState();
			break;
		default:
			toast(req.op + (req.storage ? " " + req.storage : ""));
		}
	}

	window.bcRequest = text => handle(JSON.parse(text));

	// after every script has run, so the window's own code is there to receive
	window.addEventListener("load", () => Promise.all([
		fetch(ROOT + "SKSE/Plugins/BottomlessChest/strings/en.json").then(r => r.json()),
		...PRESET_FILES.map(id => fetch(ROOT + "SKSE/Plugins/BottomlessChest/presets/" + id + ".json").then(r => r.json())),
	]).then(([s, ...presets]) => {
		strings = s;
		presets.forEach(p => { presetTrees[p.id] = p; });
		state.presets = presets.map(p => ({ id: p.id, name: p.name, description: p.description }));
		state.tree = { preset: "vanilla", nodes: normalise(presetTrees.vanilla.nodes, "") };
		state.inactive = [];
		(function walk(nodes, off) {
			nodes.forEach(n => {
				const missing = off || (n.requires || []).length > 0;
				if (missing) {
					state.inactive.push(n.id);
				}
				walk(n.children || [], missing);
			});
		})(state.tree.nodes, false);
		const view = location.hash.slice(1);
		if (view === "editor" || view === "editor-bottom") {
			state.editorOpen = true;
		}
		if (view === "deposit") {
			state.mode = "deposit";
		}
		window.bcReceive(JSON.stringify({ type: "strings", strings: strings }));
		sendState();
		// a starting view for screenshots: #categories, #editor (Clothing selected, Advanced open),
		// #editor-bottom (the same, scrolled to the end), #settings, #search or #deposit
		setTimeout(() => {
			if (view === "categories" || view.startsWith("editor")) {
				ui.tab = "categories";
				if (view.startsWith("editor")) {
					ui.selected = "clothing";
					ui.advancedOpen = true;
				}
				render();
				if (view === "editor-bottom") {
					document.getElementById("editor").scrollTop = 100000;
				}
			} else if (view === "settings") {
				ui.tab = "settings";
				render();
			} else if (view === "search") {
				ui.tab = "search";
				ui.query = "s";
				render();
				runSearch();
			}
		}, 100);
	}).catch(e => {
		document.body.insertAdjacentHTML("beforeend", "<p style='color:#fff;font:16px sans-serif;padding:60px'>Could not load the strings or presets (" + e +
			"). Serve the repository root: <code>python3 -m http.server</code>, then open <code>http://localhost:8000/tools/preview/</code>.</p>");
	}));

	document.addEventListener("click", e => {
		const mode = e.target.getAttribute && e.target.getAttribute("data-mode");
		if (mode) {
			state.mode = mode;
			sendState();
		} else if (e.target.id === "preview-lost") {
			state.lostAndFound = state.lostAndFound.length ? [] : lost.slice();
			sendState();
		} else if (e.target.id === "preview-relics") {
			state.relicSearch = !state.relicSearch;
			sendState();
		}
	});
})();
