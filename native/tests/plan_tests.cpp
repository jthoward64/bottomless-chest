// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/Plan.h"

#include <tuple>

using namespace Fx;

namespace
{
	Node StorageNode(std::string a_id, bool a_quick)
	{
		Node n;
		n.id = a_id;
		n.name = std::move(a_id);
		n.storage = true;
		n.quickStore = a_quick;
		return n;
	}

	const Node kWeapons = StorageNode("weapons", false);
	const Node kPotions = StorageNode("potions", true);

	constexpr std::uint32_t kSword = 0x12EB7;
	constexpr std::uint32_t kPotion = 0x3EADD;
	constexpr std::uint32_t kRing = 0x1CB34;

	StoreStack S(std::uint32_t a_object, std::int32_t a_count, bool a_extra = false)
	{
		StoreStack s;
		s.object = a_object;
		s.count = a_count;
		s.hasExtra = a_extra;
		s.equippable = a_object != kPotion;
		return s;
	}

	StoreStack Protected(StoreStack a_s)
	{
		a_s.isProtected = true;
		return a_s;
	}

	RouteResult RouteOf(std::uint32_t a_object)
	{
		if (a_object == kSword) {
			return { &kWeapons, false };
		}
		if (a_object == kPotion) {
			return { &kPotions, true };
		}
		return {};
	}

	struct Planned
	{
		std::vector<Move>        moves;
		std::vector<std::size_t> routed;
	};

	Planned Store(const std::vector<StoreStack>& a_stacks, bool a_quick = false, std::map<std::uint32_t, std::int32_t> a_keep = {})
	{
		Planned out;
		out.moves = PlanStore(
			a_stacks, a_quick,
			[&](std::uint32_t o) { return a_keep.contains(o) ? a_keep.at(o) : 0; },
			[&](std::size_t i) {
				out.routed.push_back(i);
				return RouteOf(a_stacks[i].object);
			});
		return out;
	}

	// stack index to moved count
	std::map<std::size_t, std::int32_t> Counts(const std::vector<Move>& a_moves)
	{
		std::map<std::size_t, std::int32_t> out;
		for (const auto& m : a_moves) {
			out[m.stack] += m.count;
		}
		return out;
	}

	using CountMap = std::map<std::size_t, std::int32_t>;
}

TEST_CASE("plan: equippable kinds")
{
	for (const auto k : { ItemKind::kWeapon, ItemKind::kArmor, ItemKind::kAmmo, ItemKind::kLight }) {
		CHECK(IsEquippable(k));
	}
	for (const auto k : { ItemKind::kOther, ItemKind::kPotion, ItemKind::kIngredient, ItemKind::kBook, ItemKind::kScroll, ItemKind::kSoulGem, ItemKind::kMisc, ItemKind::kKey }) {
		CHECK(!IsEquippable(k));
	}
}

TEST_CASE("store: everything routable moves whole to its storage")
{
	const auto p = Store({ S(kSword, 2), S(kPotion, 5) });
	CHECK(Counts(p.moves) == (CountMap{ { 0, 2 }, { 1, 5 } }));
	for (const auto& m : p.moves) {
		CHECK(m.storage == (m.stack == 0 ? &kWeapons : &kPotions));
	}
}

TEST_CASE("store: items no category takes stay, and empty input plans nothing")
{
	CHECK(Store({ S(kRing, 1) }).moves.empty());
	CHECK(Store({}).moves.empty());
	CHECK(Store({ S(kSword, 0) }).moves.empty());
}

TEST_CASE("store: quick store moves only items whose path is flagged quick store")
{
	const auto p = Store({ S(kSword, 2), S(kPotion, 5) }, true);
	CHECK(Counts(p.moves) == (CountMap{ { 1, 5 } }));
}

TEST_CASE("store: excluded and protected stacks are never moved or even routed")
{
	auto gold = S(kPotion, 100);
	gold.excluded = true;
	const auto p = Store({ gold, Protected(S(kPotion, 1, true)), S(kPotion, 3) });
	CHECK(Counts(p.moves) == (CountMap{ { 2, 3 } }));
	CHECK(p.routed == std::vector<std::size_t>{ 2 });
}

TEST_CASE("store: a protected copy of an equippable item guards its plain stack but not its other extra-data copies")
{
	const auto p = Store({ Protected(S(kSword, 1, true)), S(kSword, 3), S(kSword, 1, true) });
	CHECK(Counts(p.moves) == (CountMap{ { 2, 1 } }));
}

TEST_CASE("store: a protected copy of a non-equippable item does not guard the rest")
{
	const auto p = Store({ Protected(S(kPotion, 1, true)), S(kPotion, 4) });
	CHECK(Counts(p.moves) == (CountMap{ { 1, 4 } }));
}

TEST_CASE("store: keep N leaves N with the player, taken from the plain stack first")
{
	const auto p = Store({ S(kPotion, 3, true), S(kPotion, 10) }, false, { { kPotion, 4 } });
	CHECK(Counts(p.moves) == (CountMap{ { 0, 3 }, { 1, 6 } }));
}

TEST_CASE("store: keep spills from the plain stack into extra-data stacks when needed")
{
	const auto p = Store({ S(kPotion, 3, true), S(kPotion, 2) }, false, { { kPotion, 4 } });
	CHECK(Counts(p.moves) == (CountMap{ { 0, 1 } }));
}

TEST_CASE("store: keep at or above what the player has moves nothing of that item")
{
	CHECK(Store({ S(kPotion, 5) }, false, { { kPotion, 5 } }).moves.empty());
	CHECK(Store({ S(kPotion, 5) }, false, { { kPotion, 50 } }).moves.empty());
}

TEST_CASE("store: copies that stay anyway count towards keep")
{
	auto excluded = S(kPotion, 2, true);
	excluded.excluded = true;
	const auto p = Store({ Protected(S(kPotion, 3, true)), excluded, S(kPotion, 10) }, false, { { kPotion, 4 } });
	CHECK(Counts(p.moves) == (CountMap{ { 2, 10 } }));
	const auto q = Store({ Protected(S(kPotion, 3, true)), S(kPotion, 10) }, false, { { kPotion, 5 } });
	CHECK(Counts(q.moves) == (CountMap{ { 1, 8 } }));
}

TEST_CASE("store: keep applies in quick store too")
{
	const auto p = Store({ S(kPotion, 10) }, true, { { kPotion, 4 } });
	CHECK(Counts(p.moves) == (CountMap{ { 0, 6 } }));
}

TEST_CASE("store: keep applies per item, zero or negative keep keeps nothing")
{
	const auto p = Store({ S(kPotion, 5), S(kSword, 2) }, false, { { kPotion, 2 }, { kSword, -3 } });
	CHECK(Counts(p.moves) == (CountMap{ { 0, 3 }, { 1, 2 } }));
	const auto none = PlanStore(std::vector{ S(kPotion, 5) }, false, nullptr, [](std::size_t) { return RouteOf(kPotion); });
	CHECK(Counts(none) == (CountMap{ { 0, 5 } }));
}

TEST_CASE("store: never plans a zero-count move")
{
	for (const auto& m : Store({ S(kPotion, 3), S(kPotion, 2, true) }, false, { { kPotion, 3 } }).moves) {
		CHECK(m.count > 0);
	}
}

TEST_CASE("take: plain stacks first, then extra-data stacks, up to the count")
{
	const std::vector<Stack> stacks{ { kSword, true, 1 }, { kPotion, false, 9 }, { kSword, false, 2 }, { kSword, true, 1 } };
	auto moves = PlanTake(stacks, kSword, 3);
	CHECK(Counts(moves) == (CountMap{ { 2, 2 }, { 0, 1 } }));
	CHECK(moves.front().stack == 2u);
	moves = PlanTake(stacks, kSword, 1);
	CHECK(Counts(moves) == (CountMap{ { 2, 1 } }));
	moves = PlanTake(stacks, kSword, 100);
	CHECK(Counts(moves) == (CountMap{ { 0, 1 }, { 2, 2 }, { 3, 1 } }));
}

TEST_CASE("take: nothing for a missing item, a zero or negative count, or empty stacks")
{
	const std::vector<Stack> stacks{ { kSword, false, 2 }, { kRing, false, 0 } };
	CHECK(PlanTake(stacks, kPotion, 5).empty());
	CHECK(PlanTake(stacks, kSword, 0).empty());
	CHECK(PlanTake(stacks, kSword, -1).empty());
	CHECK(PlanTake(stacks, kRing, 1).empty());
	CHECK(PlanTake({}, kSword, 1).empty());
}

TEST_CASE("retire: storages whose category is gone or no longer owns a storage")
{
	const auto tree = TreeOf(R"({"nodes":[{"name":"A","storage":true,"children":[{"name":"B"},{"name":"C","storage":true}]}]})");
	const std::vector<std::string> existing{ "a", "a/b", "a/c", "gone", "a/c/d" };
	CHECK(StoragesToRetire(tree, existing) == (std::vector<std::string>{ "a/b", "gone", "a/c/d" }));
	CHECK(StoragesToRetire(tree, std::vector<std::string>{ "a", "a/c" }).empty());
	CHECK(StoragesToRetire(tree, {}).empty());
	CHECK(StoragesToRetire(TreeOf(R"({"nodes":[]})"), existing).size() == existing.size());
}

TEST_CASE("restock: takes what is wanted from the containers in order, plain stacks first")
{
	const std::vector<std::vector<Stack>> containers{
		{ { kPotion, true, 2 }, { kSword, false, 1 } },
		{ { kPotion, false, 3 }, { kPotion, true, 4 } },
	};
	const std::vector<Want> wants{ { kPotion, 6 }, { kSword, 1 } };
	const auto              moves = PlanRestock(wants, containers);
	std::vector<std::tuple<std::size_t, std::size_t, std::int32_t>> got;
	for (const auto& m : moves) {
		got.emplace_back(m.container, m.stack, m.count);
	}
	CHECK(got == std::vector<std::tuple<std::size_t, std::size_t, std::int32_t>>{ { 0, 0, 2 }, { 1, 0, 3 }, { 1, 1, 1 }, { 0, 1, 1 } });
}

TEST_CASE("restock: stops when the want is met, takes what exists when short, and ignores nothing wanted")
{
	const std::vector<std::vector<Stack>> containers{ { { kPotion, false, 10 } }, { { kPotion, false, 10 } } };
	auto moves = PlanRestock(std::vector<Want>{ { kPotion, 4 } }, containers);
	REQUIRE(moves.size() == 1u);
	CHECK(moves[0].count == 4);
	moves = PlanRestock(std::vector<Want>{ { kPotion, 50 } }, containers);
	CHECK(moves.size() == 2u);
	CHECK(moves[0].count + moves[1].count == 20);
	CHECK(PlanRestock(std::vector<Want>{ { kPotion, 0 }, { kPotion, -3 }, { kRing, 5 } }, containers).empty());
	CHECK(PlanRestock(std::vector<Want>{ { kPotion, 5 } }, {}).empty());
}
