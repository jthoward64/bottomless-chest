// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

import assert from "node:assert/strict";
import { readdirSync, readFileSync } from "node:fs";
import { join } from "node:path";
import { test } from "node:test";

import { load, ROOT, STRINGS } from "./harness.mjs";

const APP = readFileSync(join(ROOT, "PrismaUI/views/BottomlessChest/app.js"), "utf8");

function nativeSources(dir) {
	return readdirSync(dir, { withFileTypes: true }).flatMap(e =>
		e.isDirectory() ? nativeSources(join(dir, e.name)) : e.name.endsWith(".cpp") ? [readFileSync(join(dir, e.name), "utf8")] : []);
}

const NATIVE = nativeSources(join(ROOT, "native/src")).join("\n");

function literalKeys(text, pattern) {
	return [...text.matchAll(pattern)].map(m => m[1]);
}

function uiKeys() {
	const page = load();
	const keys = new Set(literalKeys(APP, /\bt\(\s*"([A-Za-z0-9_]+)"\s*[,)]/g));
	for (const m of APP.matchAll(/\bt\([^;]*?\?\s*"([A-Za-z0-9_]+)"\s*:\s*"([A-Za-z0-9_]+)"/g)) {
		keys.add(m[1]);
		keys.add(m[2]);
	}
	page.g("FORM_TYPES").forEach(x => keys.add("type" + x));
	page.g("ARMOR_TYPES").forEach(x => keys.add("armor" + x));
	page.g("WEAPON_TYPES").forEach(x => keys.add("weapon" + x));
	page.g("ALCH_TYPES").forEach(x => keys.add("alch" + x));
	page.g("CRAFTING_HELP").forEach(x => keys.add(x));
	page.g("BOOK_TYPES").forEach(x => keys.add("book" + x));
	["any", "yes", "no"].forEach(x => keys.add("tri" + x));
	["ask", "always", "never"].forEach(x => keys.add("sortPrompt_" + x));
	["Enchanted", "Tempered", "Stolen"].forEach(x => keys.add("field" + x));
	return keys;
}

function nativeKeys() {
	return new Set(literalKeys(NATIVE, /\bStr\(\s*"([A-Za-z0-9_]+)"/g));
}

test("every string the window asks for exists", () => {
	const missing = [...uiKeys()].filter(k => !(k in STRINGS));
	assert.deepEqual(missing, []);
});

test("every string the plugin asks for exists", () => {
	const keys = nativeKeys();
	assert.ok(keys.size > 5, "found the plugin's Str() calls");
	assert.deepEqual([...keys].filter(k => !(k in STRINGS)), []);
});

test("no string is unused", () => {
	const used = new Set([...uiKeys(), ...nativeKeys()]);
	assert.deepEqual(Object.keys(STRINGS).filter(k => !used.has(k)), []);
});

test("every string is non-empty text, and placeholders are well formed", () => {
	for (const [k, v] of Object.entries(STRINGS)) {
		assert.equal(typeof v, "string", k);
		assert.ok(v.trim().length > 0, k);
		assert.equal((v.match(/\{/g) || []).length, (v.match(/\}/g) || []).length, k);
		assert.ok(!/\u2014/.test(v), `${k} has an em-dash`);
	}
});

test("the type lists cover every value the plugin accepts", () => {
	const page = load();
	assert.deepEqual([...page.g("FORM_TYPES")], ["Weapon", "Armor", "Ammo", "Potion", "Ingredient", "Book", "Scroll", "SoulGem", "MiscItem", "Key", "Light"]);
	assert.deepEqual([...page.g("ARMOR_TYPES")], ["Light", "Heavy", "Clothing"]);
	assert.deepEqual([...page.g("ALCH_TYPES")], ["Potion", "Poison", "Food", "Drink"]);
	assert.deepEqual([...page.g("BOOK_TYPES")], ["Book", "SpellTome", "SkillBook", "Note"]);
	assert.equal(page.g("WEAPON_TYPES").length, 10);
});
