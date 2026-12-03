// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

namespace BC::Suggestions
{
	// Answers through a_send with suggested categories for a new one under a_parent (empty: the top level) of
	// a_tree. The first call starts indexing the load order's items; until that finishes it answers "pending"
	// and answers the latest request again once ready. Main thread only.
	void Request(std::string a_parent, const nlohmann::json& a_tree, std::function<void(const nlohmann::json&)> a_send);
}
