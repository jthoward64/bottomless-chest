// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import vm from "node:vm";

export const ROOT = join(dirname(fileURLToPath(import.meta.url)), "..", "..");
const APP = readFileSync(join(ROOT, "PrismaUI/views/BottomlessChest/app.js"), "utf8");
export const STRINGS = JSON.parse(readFileSync(join(ROOT, "SKSE/Plugins/BottomlessChest/strings/en.json"), "utf8"));

class Node {
	constructor(doc) {
		this.ownerDocument = doc;
		this.parentNode = null;
		this.children = [];
	}
	appendChild(child) {
		child.parentNode = this;
		this.children.push(child);
		return child;
	}
	get textContent() {
		return this.children.map(c => c.textContent).join("");
	}
	set textContent(v) {
		this.children = [];
		if (v !== "") {
			this.appendChild(new Text(this.ownerDocument, String(v)));
		}
	}
}

class Text extends Node {
	constructor(doc, text) {
		super(doc);
		this.text = text;
	}
	get textContent() {
		return this.text;
	}
}

class Element extends Node {
	constructor(doc, tag) {
		super(doc);
		this.tagName = tag.toUpperCase();
		this.attributes = {};
		this.listeners = {};
		this.className = "";
		this.value = "";
		this.checked = false;
		this.focused = false;
		const el = this;
		this.classList = {
			add: c => { if (!el.className.split(" ").includes(c)) el.className = (el.className + " " + c).trim(); },
			remove: c => { el.className = el.className.split(" ").filter(x => x && x !== c).join(" "); },
			contains: c => el.className.split(" ").includes(c),
		};
	}
	setAttribute(k, v) {
		this.attributes[k] = String(v);
	}
	getAttribute(k) {
		return k in this.attributes ? this.attributes[k] : null;
	}
	get id() {
		return this.getAttribute("id") || "";
	}
	get disabled() {
		return "disabled" in this.attributes;
	}
	get selected() {
		return "selected" in this.attributes;
	}
	addEventListener(type, fn) {
		(this.listeners[type] = this.listeners[type] || []).push(fn);
	}
	set innerHTML(v) {
		if (v !== "") {
			throw new Error("the fake DOM only clears innerHTML");
		}
		this.children = [];
	}
	focus() {
		this.focused = true;
	}
	scrollIntoView() {
		this.scrolled = true;
	}
}

function walk(node, fn) {
	fn(node);
	node.children.forEach(c => walk(c, fn));
}

export function all(root, pred) {
	const out = [];
	walk(root, n => { if (n instanceof Element && pred(n)) out.push(n); });
	return out;
}

// elements of a tag whose own text (not a descendant's) is exactly a_text
export function byText(root, text, tag) {
	return all(root, el => (!tag || el.tagName === tag.toUpperCase()) && el.children.some(c => c instanceof Text && c.text.trim() === text));
}

export function one(root, text, tag) {
	const found = byText(root, text, tag);
	if (found.length !== 1) {
		throw new Error(`expected one ${tag || "element"} reading "${text}", found ${found.length}`);
	}
	return found[0];
}

export function fire(el, type, extra) {
	const event = Object.assign({ target: el, key: undefined, button: 0, stopPropagation() { this.stopped = true; }, preventDefault() { this.prevented = true; } }, extra || {});
	(el.listeners[type] || []).forEach(fn => fn(event));
	return event;
}

export function click(el) {
	if (el.disabled) {
		throw new Error("clicked a disabled " + el.tagName);
	}
	return fire(el, "click");
}

export function change(el, value) {
	if (el.getAttribute("type") === "checkbox" || el.getAttribute("type") === "radio") {
		el.checked = value;
	} else {
		el.value = value;
	}
	return fire(el, "change");
}

// The field whose <label> reads a_label, as the editor lays them out
export function field(root, label) {
	const lab = one(root, label, "label");
	const box = lab.parentNode;
	return box.children.find(c => c !== lab && c instanceof Element && (c.tagName === "INPUT" || c.tagName === "TEXTAREA" || c.tagName === "DIV" || c.className === "dropdown")) || null;
}

// Loads app.js into a fresh page; returns the page, its globals and what it sent
export function load(options) {
	const opts = Object.assign({ bridge: true }, options || {});
	const document = {
		body: null,
		listeners: {},
		createElement: tag => new Element(document, tag),
		createTextNode: text => new Text(document, text),
		getElementById: id => {
			let found = null;
			walk(document.body, n => { if (!found && n instanceof Element && n.id === id) found = n; });
			return found;
		},
		addEventListener: (type, fn) => { (document.listeners[type] = document.listeners[type] || []).push(fn); },
	};
	document.body = new Element(document, "body");
	const app = document.body.appendChild(new Element(document, "div"));
	app.setAttribute("id", "app");
	app.className = "hidden";
	document.body.appendChild(new Element(document, "div")).setAttribute("id", "toast");

	const sent = [];
	const timers = [];
	const window = {};
	if (opts.bridge) {
		window.bcRequest = text => sent.push(JSON.parse(text));
	}
	const context = vm.createContext({
		window,
		document,
		console,
		setTimeout: (fn, ms) => { timers.push({ fn, ms }); return timers.length; },
		clearTimeout: () => {},
	});
	vm.runInContext(APP, context, { filename: "app.js" });

	const page = {
		document,
		window,
		sent,
		timers,
		app,
		g: name => vm.runInContext(name, context),
		run: code => vm.runInContext(code, context),
		receive: msg => window.bcReceive(typeof msg === "string" ? msg : JSON.stringify(msg)),
		// runs the timers queued so far; ones they queue wait for the next flush
		flush: () => {
			timers.splice(0).forEach(t => t.fn());
		},
		ops: () => sent.map(m => m.op),
		last: () => sent[sent.length - 1],
		key: k => (document.listeners.keydown || []).forEach(fn => fn({ key: k })),
	};
	if (opts.strings !== false) {
		page.receive({ type: "strings", strings: STRINGS });
	}
	return page;
}

export function S(key, vars) {
	let s = STRINGS[key];
	if (s === undefined) {
		throw new Error("no string " + key);
	}
	for (const k of Object.keys(vars || {})) {
		s = s.split("{" + k + "}").join(String(vars[k]));
	}
	return s;
}

export function state(overrides) {
	return Object.assign({
		type: "state",
		mode: "launcher",
		tree: {
			preset: "vanilla",
			nodes: [
				{ id: "weapons", name: "Weapons", storage: true, quickStore: false, match: { formType: ["Weapon"] }, children: [
					{ id: "weapons/bows", name: "Bows", storage: false, quickStore: false, match: { weaponType: ["Bow"] }, children: [] },
				] },
				{ id: "food", name: "Food", storage: true, quickStore: true, match: { formType: ["Potion"], alchemyType: ["Food"] }, children: [] },
				{ id: "museum", name: "Museum", storage: true, quickStore: false, requires: ["DBM_RelicNotifications.esp"], match: {}, children: [] },
			],
		},
		presets: [{ id: "vanilla", name: "Vanilla", description: "Vanilla keywords" }, { id: "ocf", name: "OCF", description: "OCF keywords" }],
		sortPrompt: "ask",
		keep: [],
		placed: true,
		inactive: ["museum"],
		editorOpen: true,
		relicSearch: false,
		neverStore: [{ form: "Skyrim.esm|0xF", name: "Gold" }, { form: "Skyrim.esm|0xA", name: "Lockpick" }],
		itemNames: {},
		lostAndFound: [],
	}, overrides || {});
}
