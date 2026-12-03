// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/Text.h"

using namespace Fx;

TEST_CASE("text: names join with commas and the word for and before the last")
{
	CHECK(JoinNames({}, "and") == "");
	CHECK(JoinNames({ "Lydia" }, "and") == "Lydia");
	CHECK(JoinNames({ "Lydia", "Serana" }, "and") == "Lydia and Serana");
	CHECK(JoinNames({ "Lydia", "Serana", "Jenassa" }, "and") == "Lydia, Serana and Jenassa");
}
