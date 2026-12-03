<!--
SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>

SPDX-License-Identifier: GPL-3.0-or-later
-->

# Bottomless Chest

A Skyrim SE/AE SKSE mod: one craftable chest backed by unlimited storages, with items sorted into a
category tree by rules. The UI is a Prisma UI view; transfers use the vanilla container menu. The
Nexus page covers installing and playing. This file covers the code and the preset format.

## Layout

| path | what |
|---|---|
| `plugin/` | Spriggit YAML, the source of truth for `BottomlessChest.esp` |
| `native/` | `BottomlessChest.dll`, built against CommonLibSSE-NG |
| `native/src/core/` | rules and routing, search parsing, Store all and Take planning, the co-save state and the category suggestions, free of game types |
| `native/src/game/` | storages, the chest, events, the co-save and the Prisma bridge |
| `native/tests/` | native tests for `core/` |
| `native/ports/directxtk/` | vcpkg overlay port, see below |
| `PrismaUI/views/BottomlessChest/` | the chest's window |
| `SKSE/Plugins/BottomlessChest/` | presets and UI strings |
| `tools/` | `gen-presets.py` and `known-keywords.txt`, `package.py`, `preview/` |
| `tests/ui/` | tests for the window |

## Building

Clone with `--recursive`, or run `git submodule update --init`, for CommonLibSSE-NG.

`cmake --workflow --preset release` in `native/` cross-builds `BottomlessChest.dll` on Linux with
clang-cl and lld-link against an xwin splat. It expects under `~/Projects/.toolchains`:

- `vcpkg/`, a bootstrapped vcpkg checkout
- `fo4-mcp-msvc/clang-cl-win64.cmake`, the toolchain file pointing at the splat

CommonLibSSE-NG needs DirectXTK only for `SimpleMath.h`. The real DirectXTK port compiles HLSL
shaders with `fxc.exe`, which the splat lacks, and the fxc2 stand-in CommonLib suggests crashes
under Wine 11 (`advapi32.SystemFunction036` unimplemented). `native/ports/directxtk` builds the
same upstream release, `SimpleMath.cpp` only.

`python3 tools/package.py` builds the ESP with the Spriggit CLI from
`~/Projects/.toolchains/spriggit`, stages the mod as a Data tree in `build/stage` and zips it to
`build/BottomlessChest-<version>.zip`. The VS Code tasks **Build Native**, **Test** and
**Package Bottomless Chest** run the same steps.

### Previewing the window

`tools/preview/` shows the chest's window in a browser, with sample storages, categories and
settings standing in for the game. Serve the repository root and open the page:

```sh
python3 -m http.server 8000
```

then `http://localhost:8000/tools/preview/`. The buttons along the top switch between the chest
and the deposit spell, and toggle Lost & found and relic search. Add `#categories`, `#editor`,
`#editor-bottom`, `#settings` or `#deposit` to the address to open a view directly. The page logs
every request the window sends to the browser console, and uses the browser's fonts.

### Tests

```sh
cd native/tests && cmake --workflow --preset tests
```

This configures a host build with vcpkg's `x64-linux` triplet and the manifest's `tests` feature
(which adds [Catch2](https://github.com/catchorg/Catch2)), then builds and runs three suites:

- `core`: the game-free C++ in `native/src/core` built for the host, from `native/tests`, as
  Catch2 test cases. Rules, routing and its cache, search, the InventoryInjector import, lenient
  JSON, the co-save state, Store all and Take planning, and every shipped preset routing real
  items. Each case is its own ctest entry; `build/tests/core_tests "<name pattern>"` runs a subset.
- `ui`: `app.js` loaded into a small fake DOM with Node's built-in test runner, from `tests/ui`.
  It also checks that every string key the window and the plugin use exists in `en.json`, and that
  none is unused. Node is pinned in `mise.toml`.
- `presets-generated`: `tools/gen-presets.py --check`, which fails when the preset JSON files no
  longer match the generator.

`native/src/game` hands its decisions to `core` and keeps only the calls into Skyrim.

## Presets

Presets live in `SKSE/Plugins/BottomlessChest/presets/*.json`. Anyone can add one:

```json
{
  "id": "my-preset",
  "name": "My preset",
  "description": "Shown in the editor",
  "requires": ["SomeMod.esp"],
  "nodes": [
    {
      "name": "Clothes",
      "storage": true,
      "quickStore": false,
      "requires": ["OptionalMod.esp"],
      "items": ["Skyrim.esm|0x12EB7"],
      "match": { "formType": "Armor", "armorType": "Clothing" },
      "children": [
        { "name": "Shoes", "storage": true, "match": { "slots": [37] } }
      ]
    }
  ]
}
```

`id` on a node is optional; the mod derives it from the names. `items` lists items a category
takes whatever its `match` says, and with an otherwise empty `match`, only those. A preset or node
with `requires` only appears while every plugin it lists is loaded.

Routing:

- A category only sees items its parent matched.
- Among siblings, the first that matches wins.
- An item goes to the deepest matching category that owns a storage.
- Quick store takes items whose matched path includes a category flagged Quick store.

A category's rule is a `match` object. Every condition present must hold.

| field | value |
|---|---|
| `formType` | `Weapon`, `Armor`, `Ammo`, `Potion`, `Ingredient`, `Book`, `Scroll`, `SoulGem`, `MiscItem`, `Key`, `Light` (one or a list) |
| `keywords` | a list (all must be present), or `{ "allOf": [], "anyOf": [], "noneOf": [] }`, by editor ID |
| `weaponType` | `Sword`, `Dagger`, `WarAxe`, `Mace`, `Greatsword`, `Battleaxe` (also warhammers), `Bow`, `Crossbow`, `Staff`, `HandToHand` |
| `armorType` | `Light`, `Heavy`, `Clothing` |
| `slots` | biped slots 30 to 61: a list (any of), or `{ "allOf", "anyOf", "noneOf" }` |
| `alchemyType` | `Potion`, `Poison`, `Food`, `Drink`; a drink is food whose consume sound is `ITMPotionUse`, as SkyUI decides |
| `bookType` | `Book`, `SpellTome`, `SkillBook`, `Note` |
| `weight`, `value`, `valuePerWeight` | `{ "min": 0, "max": 5 }` |
| `enchanted`, `tempered`, `stolen` | `true` or `false` |
| `name` | text it contains, or `{ "contains": "", "regex": "" }`, case-insensitive |
| `plugin` | the plugin a base form comes from |
| `formId` | `"Plugin.esp\|0x12EB7"`, one or a list |
| `inList`, `notInList` | form lists, `"Plugin.esp\|0x123"`; read fresh before each sort |
| `anyOf` | a list of `match` objects, at least one of which must hold |

Saving refuses a misspelt field at any level, or a `name.regex` that doesn't compile. You can put
`$comment` on a category or in a `match`; the mod ignores it.

The mod looks keywords up by editor ID after the game loads, so keywords that Keyword Item
Distributor creates at runtime (most of OCF and all of B.O.O.B.I.E.S.) work. A keyword that doesn't
exist makes an `allOf` fail, drops out of an `anyOf`, and has no effect in a `noneOf`. A preset can
use that to prefer a mod's keywords and fall back to vanilla ones.

### Shipped presets

`tools/gen-presets.py` writes the shipped presets. List every keyword it uses in
`tools/known-keywords.txt`, along with where it exists: a master, or the mod file that holds its
record or a Keyword Item Distributor rule that assigns it. A keyword that only an InventoryInjector
icon file mentions doesn't exist in the game.

Raw meat is the set OCF's own fixes tag as raw. The masters' `VendorItemFoodRaw` is on some cooked
meat and missing from most raw meat.

The clothing split follows the Creation Kit wiki's
[Biped Object](https://ck.uesp.net/wiki/Biped_Object) slots and the modding consensus on
[unused slots](https://ck.uesp.net/wiki/Skyrim_bodyparts_number):

- full outfit: slot 32, or a chest slot (46, 56) together with a pelvis or leg slot (49, 52, 53, 54)
- tops: 46 or 56
- bottoms: 49, 52, 53 or 54

Mods that put a top or a skirt on slot 32 count as full outfits unless A.N.D. tags them.

### InventoryInjector import

InventoryInjector rule files become category suggestions, one per icon label within each item type.
The mod reads them the way InventoryInjector's source does:

- only `SKSE/Plugins/InventoryInjector/<plugin>.json` for each active plugin, in load order, loose
  or in an archive
- comments and trailing commas allowed, anything after the first JSON value ignored
- within a rule, a list keeps only its last entry, since each entry replaces the one before
- `{"anyOf": [...]}` gives alternatives, and fields starting with `$` are comments
- `subType` and `weightClass` follow SkyUI: drinks apart from food, warhammers apart from
  battleaxes by `WeapTypeWarhammer`, clothing and jewelry by `VendorItemClothing` and
  `VendorItemJewelry`
- the last matching rule names an item, so within each item type the mod tries later rules'
  categories first

The mod leaves out rules with a condition it can't check exactly, rather than widening them: magic
effect keywords, spell schools, potion types that depend on the potion's effect, `WarAxe` (SkyUI
excludes pickaxes and wood axes from it) and `iconColor`. It names labels from loose
`Interface/Translations/*_ENGLISH.txt` files where they exist.
