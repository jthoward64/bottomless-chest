// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/Placement.h"

using namespace Fx;

TEST_CASE("placement: INI values map to levels and clamp")
{
	CHECK(PlacementFromIni(0) == Placement::kOwned);
	CHECK(PlacementFromIni(1) == Placement::kSafe);
	CHECK(PlacementFromIni(2) == Placement::kAnywhere);
	CHECK(PlacementFromIni(-5) == Placement::kOwned);
	CHECK(PlacementFromIni(9) == Placement::kAnywhere);
}

TEST_CASE("placement: owned allows only owned places")
{
	CHECK(MayPlace(Placement::kOwned, { .owned = true }));
	CHECK_FALSE(MayPlace(Placement::kOwned, { .gameSafe = true }));
	CHECK_FALSE(MayPlace(Placement::kOwned, {}));
}

TEST_CASE("placement: safe adds places the game treats as safe")
{
	CHECK(MayPlace(Placement::kSafe, { .owned = true }));
	CHECK(MayPlace(Placement::kSafe, { .gameSafe = true }));
	CHECK_FALSE(MayPlace(Placement::kSafe, {}));
}

TEST_CASE("placement: anywhere allows everything")
{
	CHECK(MayPlace(Placement::kAnywhere, {}));
}

TEST_CASE("placement: the chest limit, with zero or less meaning none")
{
	CHECK_FALSE(AtChestLimit(0, 1));
	CHECK(AtChestLimit(1, 1));
	CHECK_FALSE(AtChestLimit(2, 3));
	CHECK(AtChestLimit(4, 3));
	CHECK_FALSE(AtChestLimit(50, 0));
	CHECK_FALSE(AtChestLimit(50, -1));
}
