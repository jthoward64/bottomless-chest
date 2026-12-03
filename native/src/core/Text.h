// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace BC::Core
{
	// "A", "A and B", "A, B and C", with a_and as the last joiner
	[[nodiscard]] std::string JoinNames(const std::vector<std::string>& a_names, std::string_view a_and);
}
