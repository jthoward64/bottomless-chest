// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "core/Text.h"

namespace BC::Core
{
	std::string JoinNames(const std::vector<std::string>& a_names, std::string_view a_and)
	{
		std::string out;
		for (std::size_t i = 0; i < a_names.size(); ++i) {
			if (i > 0) {
				out += i + 1 == a_names.size() ? " " + std::string(a_and) + " " : ", ";
			}
			out += a_names[i];
		}
		return out;
	}
}
