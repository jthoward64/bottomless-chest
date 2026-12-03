#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
#
# SPDX-License-Identifier: GPL-3.0-or-later

"""Writes the shipped presets into SKSE/Plugins/BottomlessChest/presets/; --check only verifies them."""

import json
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
OUT = TOOLS.parent / "SKSE" / "Plugins" / "BottomlessChest" / "presets"

# editor ID -> where it was found; every keyword a preset names must be listed
KNOWN = dict(line.split("\t", 1) for line in (TOOLS / "known-keywords.txt").read_text(encoding="utf-8").splitlines() if line and not line.startswith("#"))


def node(name, match=None, storage=False, quick=False, children=None, requires=None, node_id=None, crafting=False, items=None):
    n = {"name": name}
    if node_id:
        n["id"] = node_id
    if storage:
        n["storage"] = True
    if quick:
        n["quickStore"] = True
    if crafting:
        n["crafting"] = True
    if requires:
        n["requires"] = requires
    if items:
        n["items"] = items
    n["match"] = match or {}
    if children:
        n["children"] = children
    return n


def kw_any(*names):
    return {"keywords": {"anyOf": list(names)}}


# Coverage keywords from Advanced Nudity Detection first; without A.N.D. they stay unresolved and
# only the biped slot rules apply. Slot roles follow the CK wiki's Biped Object page and the
# modding consensus it links:
# https://ck.uesp.net/wiki/Biped_Object, https://ck.uesp.net/wiki/Skyrim_bodyparts_number
AND_TOP, AND_BOTTOM = "AND_ArmorTop", "AND_ArmorBottom"
CHEST, PELVIS_LEG = [46, 56], [49, 52, 53, 54]


def clothing_children(extra_head=(), extra_hands=(), extra_feet=()):
    return [
        node("Full outfits", {"anyOf": [
            {"keywords": ["AND_CoversAll"]},
            {"keywords": [AND_TOP, AND_BOTTOM]},
            {"slots": [32], "keywords": {"noneOf": [AND_TOP, AND_BOTTOM]}},
            {"slots": CHEST, "anyOf": [{"slots": PELVIS_LEG}]},
        ]}),
        node("Tops", {"anyOf": [{"keywords": [AND_TOP]}, {"slots": CHEST}]}),
        node("Bottoms", {"anyOf": [{"keywords": [AND_BOTTOM]}, {"slots": PELVIS_LEG}]}),
        node("Shoes", {"anyOf": [{"slots": [37]}, kw_any("ClothingFeet", *extra_feet)]}),
        node("Gloves", {"anyOf": [{"slots": [33]}, kw_any("ClothingHands", *extra_hands)]}),
        node("Headwear", {"anyOf": [{"slots": [30, 31, 41, 43]}, kw_any("ClothingHead", *extra_head)]}),
        node("Accessories"),
    ]


def campfire():
    return node("Camping gear", kw_any("isCampfireTentItem"), items=[
        "Campfire.esm|0x02564C",
        "Campfire.esm|0x02E68E",
        "Campfire.esm|0x02E68F",
        "Campfire.esm|0x02EC4A",
    ], storage=True, requires=["Campfire.esm"], node_id="campfire")


# the masters' VendorItemFoodRaw is wrong both ways; this is the set OCF's ABA_KW-OCF_ALCH_KID.ini gives it to
VANILLA_RAW_FOOD = [
    "Skyrim.esm|0x065C99", "Skyrim.esm|0x065C9A", "Skyrim.esm|0x065C9B", "Skyrim.esm|0x065C9C",
    "Skyrim.esm|0x065C9D", "Skyrim.esm|0x065C9E", "Skyrim.esm|0x065C9F", "Skyrim.esm|0x0669A2",
    "Skyrim.esm|0x0669A4", "Skyrim.esm|0x0EBA03", "Skyrim.esm|0x0EDB2E", "Skyrim.esm|0x0F2011",
    "Skyrim.esm|0x10211A", "HearthFires.esm|0x003540", "Dragonborn.esm|0x03BD14",
    "Dragonborn.esm|0x03BD15", "Dragonborn.esm|0x03D125",
]

HEARTHFIRE_MATERIALS = [
    "HearthFires.esm|0x00300E", "HearthFires.esm|0x00300F", "HearthFires.esm|0x003011",
    "HearthFires.esm|0x003012", "HearthFires.esm|0x003035", "HearthFires.esm|0x00303F",
    "HearthFires.esm|0x003043", "HearthFires.esm|0x00306C", "HearthFires.esm|0x005A68",
    "HearthFires.esm|0x005A69",
]


def building_materials(*extra_keywords):
    return node("Building materials", kw_any(*extra_keywords) if extra_keywords else None, items=HEARTHFIRE_MATERIALS)


def potions():
    return node("Potions", {"formType": "Potion", "alchemyType": "Potion"}, storage=True, quick=True)


def gourmet_food_children():
    return [
        node("Drinks (Gourmet)", kw_any("MAG_FoodTypeAle", "MAG_FoodTypeWine"), requires=["Gourmet.esp"], node_id="food/gourmet-drinks"),
        node("Raw food (Gourmet)", kw_any("MAG_FoodItemRaw"), requires=["Gourmet.esp"], node_id="food/gourmet-raw"),
    ]


def weapons():
    return node("Weapons", {"formType": "Weapon"}, storage=True, children=[
        node("One-handed", {"weaponType": ["Sword", "Dagger", "WarAxe", "Mace"]}),
        node("Two-handed", {"weaponType": ["Greatsword", "Battleaxe"]}),
        node("Bows and crossbows", {"weaponType": ["Bow", "Crossbow"]}),
        node("Staves", {"weaponType": "Staff"}),
    ])


def armor():
    return node("Armor", {"formType": "Armor", "armorType": ["Light", "Heavy"]}, storage=True, children=[
        node("Shields", kw_any("ArmorShield")),
        node("Heavy armor", {"armorType": "Heavy"}),
        node("Light armor", {"armorType": "Light"}),
    ])


def boobies(*bases):
    """Each B.O.O.B.I.E.S. armor keyword with whichever of its Light and Heavy variants exist."""
    out = []
    for base in bases:
        found = [k for k in (base, base + "Light", base + "Heavy") if k in KNOWN]
        if not found:
            sys.exit(f"no keyword {base}, {base}Light or {base}Heavy in tools/known-keywords.txt")
        out += found
    return kw_any(*out)


def jewelry(*extra):
    return node("Jewelry", {"formType": "Armor", **kw_any("ArmorJewelry", "ClothingRing", "ClothingNecklace", "ClothingCirclet", *extra)}, storage=True)


def vanilla():
    nodes = [
        weapons(),
        node("Ammo", {"formType": "Ammo"}, storage=True),
        armor(),
        jewelry(),
        node("Clothing", {"formType": "Armor", "armorType": "Clothing"}, storage=True, children=clothing_children()),
        potions(),
        node("Poisons", {"formType": "Potion", "alchemyType": "Poison"}, storage=True, quick=True),
        node("Food and drink", {"formType": "Potion", "alchemyType": ["Food", "Drink"]}, crafting=True, storage=True, quick=True, node_id="food",
             children=gourmet_food_children() + [node("Raw meat and fish", items=VANILLA_RAW_FOOD, node_id="food/raw")]),
        node("Ingredients", {"formType": "Ingredient"}, crafting=True, storage=True, quick=True),
        campfire(),
        node("Crafting materials", crafting=True, match={"formType": "MiscItem", **kw_any("VendorItemOreIngot", "VendorItemAnimalHide", "VendorItemAnimalPart", "VendorItemGem", "VendorItemFireword")}, items=HEARTHFIRE_MATERIALS, storage=True, quick=True, children=[
                 building_materials(),
                 node("Ores and ingots", kw_any("VendorItemOreIngot")),
                 node("Hides and leather", kw_any("VendorItemAnimalHide")),
                 node("Gems", kw_any("VendorItemGem")),
             ]),
        node("Soul gems", {"formType": "SoulGem"}, crafting=True, storage=True, quick=True),
        node("Books", {"formType": "Book"}, storage=True, children=[
            node("Spell tomes", {"bookType": "SpellTome"}),
            node("Skill books", {"bookType": "SkillBook"}),
            node("Recipes", kw_any("VendorItemRecipe")),
            node("Notes and letters", {"bookType": "Note"}),
        ]),
        node("Scrolls", {"formType": "Scroll"}, storage=True),
        node("Keys", {"formType": "Key"}, storage=True),
        node("Miscellaneous", {"formType": ["MiscItem", "Light"]}, storage=True, children=[
            node("Tools", kw_any("VendorItemTool")),
            node("Clutter", kw_any("VendorItemClutter")),
        ]),
    ]
    return {
        "id": "vanilla",
        "name": "Vanilla",
        "description": "Sorted by the game's own keywords. Works with any load order.",
        "nodes": nodes,
    }


def ocf():
    nodes = [
        weapons(),
        node("Ammo", {"formType": "Ammo"}, storage=True, children=[
            node("Arrows", kw_any("OCF_AmmoTypeArrow")),
            node("Bolts", kw_any("OCF_AmmoTypeBolt")),
        ]),
        armor(),
        jewelry("OCF_AccessoryJewelry"),
        node("Clothing", {"formType": "Armor", "armorType": "Clothing"}, storage=True, children=[
            node("Bags and backpacks", kw_any("OCF_AccessoryBag", "OCF_AccessoryBag_Backpack", "CampfireBackpack")),
            node("Underwear", kw_any("OCF_BodyTypeUnderwear", "OCF_BodyTypeUnderwearF_Top", "OCF_BodyTypeUnderwearF_Bottom", "OCF_BodyTypeUnderwearF_Full", "OCF_BodyTypeUnderwearM")),
            node("Cloaks", kw_any("OCF_BodyTypeCloak")),
        ] + clothing_children(extra_head=["OCF_ArmorTypeHead"], extra_hands=["OCF_ArmorTypeHands"], extra_feet=["OCF_ArmorTypeFeet"])),
        potions(),
        node("Poisons", {"formType": "Potion", "alchemyType": "Poison"}, storage=True, quick=True),
        node("Food and drink", {"formType": "Potion", "alchemyType": ["Food", "Drink"]}, crafting=True, storage=True, quick=True, node_id="food", children=[
            node("Drinks", {"anyOf": [{"alchemyType": "Drink"}, kw_any("OCF_AlchDrink", "OCF_AlchDrinkAlcohol", "OCF_AlchDrinkSoft")]}, node_id="food/drinks"),
            node("Raw food", kw_any("OCF_AlchFood_MeatRaw", "OCF_AlchFood_FishRaw", "OCF_AlchFood_SeafoodRaw", "OCF_AlchFood_EggRaw", "OCF_AlchFood_IngredientRaw"), node_id="food/raw"),
            node("Cooking ingredients", kw_any("OCF_AlchFood_Ingredient", "OCF_AlchFood_IngredientWet", "OCF_AlchFood_IngredientDry"), node_id="food/cooking"),
        ] + gourmet_food_children()),
        node("Ingredients", {"formType": "Ingredient"}, crafting=True, storage=True, quick=True, children=[
            node("Plants and fungi", kw_any("OCF_IngrPlant")),
            node("Animal parts", kw_any("OCF_IngrRemains")),
        ]),
        campfire(),
        node("Crafting materials", crafting=True, match={"formType": "MiscItem", **kw_any(
                "OCF_MiscMaterial", "OCF_MiscMaterialSmithing", "OCF_MiscMaterialGeneral", "OCF_MiscMaterial_Ingot", "OCF_MiscMaterial_Ore",
                "OCF_AnimalHideLeather", "OCF_AnimalHideFurPlate", "OCF_AnimalHideStrip", "OCF_AnimalHideNetch",
                "VendorItemOreIngot", "VendorItemAnimalHide", "VendorItemAnimalPart", "VendorItemGem")}, items=HEARTHFIRE_MATERIALS, storage=True, quick=True, children=[
                 building_materials("OCF_MiscMaterial_Metal", "OCF_MiscMaterial_Stone"),
                 node("Ores and ingots", kw_any("OCF_MiscMaterial_Ingot", "OCF_MiscMaterial_Ore", "OCF_MiscMaterial_Scrap", "VendorItemOreIngot")),
                 node("Hides and leather", kw_any("OCF_AnimalHideLeather", "OCF_AnimalHideFurPlate", "OCF_AnimalHideStrip", "OCF_AnimalHideNetch", "VendorItemAnimalHide")),
                 node("Gems", kw_any("VendorItemGem")),
             ]),
        node("Soul gems", {"formType": "SoulGem"}, crafting=True, storage=True, quick=True),
        node("Books", {"formType": "Book"}, storage=True, children=[
            node("Spell tomes", {"bookType": "SpellTome"}),
            node("Skill books", {"bookType": "SkillBook"}),
            node("Recipes", kw_any("OCF_BookTextRecipe", "OCF_BookTextRecipe_Alchemy", "OCF_BookTextRecipe_Cooking", "OCF_BookTextRecipe_Crafting", "VendorItemRecipe")),
            node("Maps", kw_any("OCF_BookTextMap")),
            node("Notes and letters", {"bookType": "Note"}),
        ]),
        node("Scrolls", {"formType": "Scroll"}, storage=True),
        node("Keys", {"formType": "Key"}, storage=True, children=[
            node("Home keys", kw_any("OCF_KeyPlayerHome")),
        ]),
        node("Miscellaneous", {"formType": ["MiscItem", "Light"]}, storage=True, children=[
            node("Tools", kw_any("OCF_Tool", "VendorItemTool")),
            node("Treasure", kw_any("OCF_MiscTreasure")),
            node("Tableware and clutter", kw_any("OCF_MiscTableware", "OCF_MiscPottery", "VendorItemClutter")),
        ]),
    ]
    return {
        "id": "ocf",
        "name": "Object Categorization Framework",
        "description": "Finer categories from OCF's keywords. Needs OCF.",
        "requires": ["OCF.esp"],
        "nodes": nodes,
    }


def minimal():
    nodes = [
        node("Equipment", {"formType": ["Weapon", "Armor", "Ammo", "Light"]}, storage=True),
        node("Consumables", {"formType": ["Potion", "Ingredient", "Scroll"]}, storage=True, quick=True),
        node("Materials", crafting=True, match={"anyOf": [
            {"formType": "SoulGem"},
            {"formType": "MiscItem", **kw_any("VendorItemOreIngot", "VendorItemAnimalHide", "VendorItemAnimalPart", "VendorItemGem", "VendorItemFireword")},
        ]}, items=HEARTHFIRE_MATERIALS, storage=True, quick=True),
        node("Books and notes", {"formType": "Book"}, storage=True),
        node("Everything else", storage=True),
    ]
    return {
        "id": "minimal",
        "name": "Minimal",
        "description": "Five big storages: equipment, consumables, materials, books and everything else.",
        "nodes": nodes,
    }


def material(name, *keywords):
    return node(name, kw_any(*keywords))


def with_storage(nodes):
    for n in nodes:
        n["storage"] = True
        with_storage(n.get("children", []))
    return nodes


def detailed():
    nodes = with_storage([
        node("Daedric artifacts", kw_any("DaedricArtifact")),
        node("Weapons", {"formType": "Weapon"}, children=[
            node("Staves", {"weaponType": "Staff"}),
            material("Iron", "WeapMaterialIron"),
            material("Steel", "WeapMaterialSteel"),
            material("Imperial", "WeapMaterialImperial"),
            material("Orcish", "WeapMaterialOrcish"),
            material("Dwarven", "WeapMaterialDwarven"),
            material("Elven", "WeapMaterialElven"),
            material("Glass", "WeapMaterialGlass"),
            material("Ebony", "WeapMaterialEbony"),
            material("Daedric", "WeapMaterialDaedric"),
            material("Dragonbone", "DLC1WeapMaterialDragonbone"),
            material("Stalhrim", "DLC2WeaponMaterialStalhrim"),
            material("Nordic", "DLC2WeaponMaterialNordic"),
            material("Ancient Nord", "WeapMaterialDraugr", "WeapMaterialDraugrHoned"),
            material("Falmer", "WeapMaterialFalmer", "WeapMaterialFalmerHoned"),
            material("Silver", "WeapMaterialSilver"),
            material("Wood", "WeapMaterialWood"),
        ]),
        node("Ammo", {"formType": "Ammo"}),
        node("Armor", {"formType": "Armor", "armorType": ["Light", "Heavy"]}, children=[
            node("Shields", kw_any("ArmorShield")),
            material("Hide and fur", "ArmorMaterialHide"),
            material("Leather", "ArmorMaterialLeather"),
            material("Studded and scaled", "ArmorMaterialStudded", "ArmorMaterialScaled"),
            material("Iron", "ArmorMaterialIron", "ArmorMaterialIronBanded"),
            material("Steel", "ArmorMaterialSteel", "ArmorMaterialSteelPlate"),
            material("Imperial", "ArmorMaterialImperialLight", "ArmorMaterialImperialStudded", "ArmorMaterialImperialHeavy"),
            material("Stormcloak", "ArmorMaterialStormcloak", "ArmorMaterialBearStormcloak"),
            material("Forsworn", "ArmorMaterialForsworn", "ArmorMaterialMS02Forsworn"),
            material("Orcish", "ArmorMaterialOrcish"),
            material("Dwarven", "ArmorMaterialDwarven"),
            material("Elven", "ArmorMaterialElven", "ArmorMaterialElvenGilded"),
            material("Glass", "ArmorMaterialGlass"),
            material("Ebony", "ArmorMaterialEbony"),
            material("Dragonscale", "ArmorMaterialDragonscale"),
            material("Dragonplate", "ArmorMaterialDragonplate"),
            material("Daedric", "ArmorMaterialDaedric"),
            material("Falmer", "ArmorMaterialFalmer", "DLC1ArmorMaterialFalmerHardened"),
            material("Nordic", "DLC2ArmorMaterialNordicLight", "DLC2ArmorMaterialNordicHeavy"),
            material("Stalhrim", "DLC2ArmorMaterialStalhrimLight", "DLC2ArmorMaterialStalhrimHeavy"),
            material("Chitin", "DLC2ArmorMaterialChitinLight", "DLC2ArmorMaterialChitinHeavy"),
            material("Bonemold", "DLC2ArmorMaterialBonemoldLight", "DLC2ArmorMaterialBonemoldHeavy"),
            material("Guild and faction", "ArmorMaterialThievesGuild", "ArmorMaterialThievesGuildLeader", "ArmorDarkBrotherhood",
                     "ArmorNightingale", "ArmorMaterialBlades", "ArmorMaterialPenitus", "DLC1ArmorMaterialDawnguard",
                     "DLC1ArmorMaterialVampire", "DLC1ArmorMaterialHunter", "DLC2ArmorMaterialMoragTong"),
        ]),
        node("Jewelry", {"formType": "Armor", **kw_any("ArmorJewelry", "ClothingRing", "ClothingNecklace", "ClothingCirclet")}, children=[
            node("Rings", kw_any("ClothingRing")),
            node("Necklaces", kw_any("ClothingNecklace")),
            node("Circlets", kw_any("ClothingCirclet")),
        ]),
        node("Clothing", {"formType": "Armor", "armorType": "Clothing"}, children=clothing_children()),
        potions(),
        node("Poisons", {"formType": "Potion", "alchemyType": "Poison"}, quick=True),
        node("Food and drink", {"formType": "Potion", "alchemyType": ["Food", "Drink"]}, crafting=True, quick=True, node_id="food",
             children=gourmet_food_children() + [
                 node("Drinks", {"alchemyType": "Drink"}, node_id="food/drinks"),
                 node("Raw meat and fish", items=VANILLA_RAW_FOOD, node_id="food/raw"),
             ]),
        node("Ingredients", {"formType": "Ingredient"}, crafting=True, quick=True),
        campfire(),
        node("Crafting materials", crafting=True, match={"formType": "MiscItem", **kw_any("VendorItemOreIngot", "VendorItemAnimalHide", "VendorItemAnimalPart", "VendorItemGem", "VendorItemFireword")}, items=HEARTHFIRE_MATERIALS, quick=True, children=[
            building_materials(),
            node("Ores and ingots", kw_any("VendorItemOreIngot")),
            node("Hides and leather", kw_any("VendorItemAnimalHide")),
            node("Gems", kw_any("VendorItemGem")),
            node("Animal parts", kw_any("VendorItemAnimalPart")),
            node("Firewood", kw_any("VendorItemFireword")),
        ]),
        node("Soul gems", {"formType": "SoulGem"}, crafting=True, quick=True),
        node("Books", {"formType": "Book"}, children=[
            node("Spell tomes", {"bookType": "SpellTome"}),
            node("Skill books", {"bookType": "SkillBook"}),
            node("Recipes", kw_any("VendorItemRecipe")),
            node("Notes and letters", {"bookType": "Note"}),
        ]),
        node("Scrolls", {"formType": "Scroll"}),
        node("Keys", {"formType": "Key"}),
        node("Miscellaneous", {"formType": ["MiscItem", "Light"]}, children=[
            node("Tools", kw_any("VendorItemTool")),
            node("Clutter", kw_any("VendorItemClutter")),
        ]),
    ])
    return {
        "id": "detailed",
        "name": "Detailed vanilla",
        "description": "The game's own keywords taken further, with a storage for every subcategory: weapons and armor by material, jewelry by kind, drinks apart from food.",
        "nodes": nodes,
    }


def boobies_preset():
    nodes = [
        node("Weapons", {"formType": "Weapon"}, storage=True, children=[
            node("Polearms", kw_any("BoobiesWeapTypeSpear", "BoobiesWeapTypePike", "BoobiesWeapTypeHalberd", "BoobiesWeapTypeGlaive",
                                    "BoobiesWeapTypeLance", "BoobiesWeapTypeTrident", "BoobiesWeapTypeScythe",
                                    "BoobiesWeapTypeQuarterstaff", "BoobiesWeapTypeBladeStaff")),
            node("Eastern blades", kw_any("BoobiesWeapTypeKatana", "BoobiesWeapTypeWakizashi", "BoobiesWeapTypeTanto", "BoobiesWeapTypeNodachi")),
            node("Rapiers and sabres", kw_any("BoobiesWeapTypeRapier", "BoobiesWeapTypeSaber")),
            node("Fist weapons", {"anyOf": [kw_any("BoobiesWeapTypeClaws", "BoobiesWeapTypeKnuckles"), {"weaponType": "HandToHand"}]}),
            node("Guns", kw_any("BoobiesWeapTypeGun")),
            node("One-handed", {"weaponType": ["Sword", "Dagger", "WarAxe", "Mace"]}),
            node("Two-handed", {"weaponType": ["Greatsword", "Battleaxe"]}),
            node("Bows and crossbows", {"weaponType": ["Bow", "Crossbow"]}),
            node("Staves", {"weaponType": "Staff"}),
        ]),
        node("Ammo", {"formType": "Ammo"}, storage=True),
        node("Armor", {"formType": "Armor", "armorType": ["Light", "Heavy"]}, storage=True, children=[
            node("Shields", kw_any("ArmorShield")),
            node("Armor parts", boobies("BoobiesArmorPauldron", "BoobiesArmorShoulderPad", "BoobiesArmorGreaves", "BoobiesArmorCuisse",
                                        "BoobiesArmorTasset", "BoobiesArmorSpineGuard", "BoobiesArmorAbs",
                                        "BoobiesArmorArmlets", "BoobiesArmorHarness")),
            node("Heavy armor", {"armorType": "Heavy"}),
            node("Light armor", {"armorType": "Light"}),
        ]),
        jewelry(*boobies("BoobiesArmorRing", "BoobiesArmorEarrings", "BoobiesArmorPiercing", "BoobiesArmorChoker")["keywords"]["anyOf"]),
        node("Clothing", {"formType": "Armor", "armorType": "Clothing"}, storage=True, children=[
            node("Underwear", boobies("BoobiesArmorBra", "BoobiesArmorPanties", "BoobiesArmorUnderwear", "BoobiesArmorBikini")),
            node("Cloaks", boobies("BoobiesArmorCloak")),
            node("Bags and pouches", boobies("BoobiesArmorPouch", "BoobiesArmorPouchPotion", "BoobiesArmorBandolier")),
            node("Masks", boobies("BoobiesArmorEyemask", "BoobiesArmorFacemask", "BoobiesArmorFullmask", "BoobiesArmorDragonMask")),
            node("Belts", boobies("BoobiesArmorBelt")),
            node("Skirts", boobies("BoobiesArmorSkirt")),
            node("Trousers", boobies("BoobiesArmorTrousers")),
            node("Stockings", boobies("BoobiesArmorStockings")),
            node("Hats and headgear", boobies("BoobiesArmorHat", "BoobiesArmorHeadGear", "BoobiesArmorHorns", "BoobiesArmorEars")),
        ] + clothing_children()),
        potions(),
        node("Poisons", {"formType": "Potion", "alchemyType": "Poison"}, storage=True, quick=True),
        node("Food and drink", {"formType": "Potion", "alchemyType": ["Food", "Drink"]}, crafting=True, storage=True, quick=True, node_id="food",
             children=gourmet_food_children() + [node("Raw meat and fish", items=VANILLA_RAW_FOOD, node_id="food/raw")]),
        node("Ingredients", {"formType": "Ingredient"}, crafting=True, storage=True, quick=True),
        campfire(),
        node("Crafting materials", crafting=True, match={"formType": "MiscItem", **kw_any("VendorItemOreIngot", "VendorItemAnimalHide", "VendorItemAnimalPart", "VendorItemGem", "VendorItemFireword")}, items=HEARTHFIRE_MATERIALS, storage=True, quick=True, children=[
            building_materials(),
            node("Ores and ingots", kw_any("VendorItemOreIngot")),
            node("Hides and leather", kw_any("VendorItemAnimalHide")),
            node("Gems", kw_any("VendorItemGem")),
        ]),
        node("Soul gems", {"formType": "SoulGem"}, crafting=True, storage=True, quick=True),
        node("Books", {"formType": "Book"}, storage=True, children=[
            node("Spell tomes", {"bookType": "SpellTome"}, children=[
                node(school, kw_any("BoobiesBookTypeSpell" + school))
                for school in ("Alteration", "Conjuration", "Destruction", "Illusion", "Restoration")
            ]),
            node("Skill books", {"bookType": "SkillBook"}),
            node("Recipes", kw_any("VendorItemRecipe", "BookTypeRecipe", "BoobiesBookTypeRecipe")),
            node("Crafting manuals", kw_any("BookTypeCrafting", "BoobiesBookTypeCrafting")),
            node("Journals", kw_any("BookTypeJournal", "BoobiesBookTypeJournal")),
            node("Notes and letters", {"anyOf": [{"bookType": "Note"}, kw_any("BookTypeNote", "BookTypeMissive", "BoobiesBookTypeMissive")]}),
        ]),
        node("Scrolls", {"formType": "Scroll"}, storage=True),
        node("Keys", {"formType": "Key"}, storage=True),
        node("Miscellaneous", {"formType": ["MiscItem", "Light"]}, storage=True, children=[
            node("Tools", kw_any("VendorItemTool")),
            node("Clutter", kw_any("VendorItemClutter")),
        ]),
    ]
    return {
        "id": "boobies",
        "name": "B.O.O.B.I.E.S.",
        "description": "Vanilla categories refined by B.O.O.B.I.E.S. keywords: weapon kinds, armor parts, garments, and spell tomes by school. Needs B.O.O.B.I.E.S.",
        "requires": ["BOOBIES_ImmersiveIcons.esp"],
        "nodes": nodes,
    }


def keywords_in(value):
    if isinstance(value, dict):
        for k, v in value.items():
            if k == "keywords":
                yield from ([v] if isinstance(v, str) else v if isinstance(v, list) else [x for xs in v.values() for x in ([xs] if isinstance(xs, str) else xs)])
            else:
                yield from keywords_in(v)
    elif isinstance(value, list):
        for v in value:
            yield from keywords_in(v)


def presets():
    out = (minimal(), vanilla(), detailed(), ocf(), boobies_preset())
    unknown = sorted({k for p in out for k in keywords_in(p["nodes"]) if k not in KNOWN})
    if unknown:
        sys.exit("keywords not in tools/known-keywords.txt: " + ", ".join(unknown))
    return out


def main():
    check = sys.argv[1:] == ["--check"]
    stale = []
    OUT.mkdir(parents=True, exist_ok=True)
    for preset in presets():
        path = OUT / f"{preset['id']}.json"
        text = json.dumps(preset, indent=2) + "\n"
        if check:
            if not path.exists() or path.read_text(encoding="utf-8") != text:
                stale.append(path)
            continue
        path.write_text(text, encoding="utf-8")
        print(path)
    if stale:
        sys.exit("out of date; run tools/gen-presets.py: " + ", ".join(str(p) for p in stale))


if __name__ == "__main__":
    main()
