// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <charconv>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>

namespace BC::Core
{
	// "12EB7", "0x12EB7" or "0X12eb7"; nothing else, not even surrounding spaces
	[[nodiscard]] inline std::optional<std::uint32_t> ParseHexId(std::string_view a_text)
	{
		if (a_text.starts_with("0x") || a_text.starts_with("0X")) {
			a_text.remove_prefix(2);
		}
		std::uint32_t id = 0;
		const auto [ptr, ec] = std::from_chars(a_text.data(), a_text.data() + a_text.size(), id, 16);
		if (a_text.empty() || ec != std::errc{} || ptr != a_text.data() + a_text.size()) {
			return std::nullopt;
		}
		return id;
	}

	struct FormRef
	{
		std::string_view plugin;  // empty for a bare runtime form ID
		std::uint32_t    id{ 0 };  // local to plugin, or the runtime ID when plugin is empty
	};

	// "Plugin.esp|0x12EB7", or a bare hex runtime ID
	[[nodiscard]] inline std::optional<FormRef> ParseFormRef(std::string_view a_text)
	{
		const auto bar = a_text.find('|');
		if (bar == std::string_view::npos) {
			const auto id = ParseHexId(a_text);
			return id ? std::optional<FormRef>(FormRef{ {}, *id }) : std::nullopt;
		}
		const auto plugin = a_text.substr(0, bar);
		const auto id = ParseHexId(a_text.substr(bar + 1));
		if (plugin.empty() || !id) {
			return std::nullopt;
		}
		return FormRef{ plugin, *id };
	}

	[[nodiscard]] inline std::string FormatFormRef(std::string_view a_plugin, std::uint32_t a_id)
	{
		return a_plugin.empty() ? std::format("0x{:X}", a_id) : std::format("{}|0x{:X}", a_plugin, a_id);
	}

	// light plugins (0xFE index) own only the low 12 bits
	[[nodiscard]] constexpr std::uint32_t LocalId(std::uint32_t a_formID) noexcept
	{
		return (a_formID >> 24) == 0xFE ? (a_formID & 0xFFF) : (a_formID & 0xFFFFFF);
	}
}
