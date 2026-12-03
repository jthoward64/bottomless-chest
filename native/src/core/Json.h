// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <nlohmann/json.hpp>

#include <sstream>
#include <string>
#include <string_view>

namespace BC::Core
{
	enum class Trailing
	{
		kReject,
		kIgnore,  // what follows the first value is ignored, as JsonCpp's default reader does
	};

	namespace Detail
	{
		// copies a_text with // and /* */ comments outside strings removed
		inline std::string StripComments(std::string_view a_text)
		{
			std::string out;
			out.reserve(a_text.size());
			bool inString = false;
			for (std::size_t i = 0; i < a_text.size(); ++i) {
				const char c = a_text[i];
				if (inString) {
					out.push_back(c);
					if (c == '\\' && i + 1 < a_text.size()) {
						out.push_back(a_text[++i]);
					} else if (c == '"') {
						inString = false;
					}
				} else if (c == '"') {
					inString = true;
					out.push_back(c);
				} else if (c == '/' && i + 1 < a_text.size() && a_text[i + 1] == '/') {
					while (i < a_text.size() && a_text[i] != '\n') {
						++i;
					}
					out.push_back('\n');
				} else if (c == '/' && i + 1 < a_text.size() && a_text[i + 1] == '*') {
					const auto end = a_text.find("*/", i + 2);
					i = end == std::string_view::npos ? a_text.size() : end + 1;
					out.push_back(' ');
				} else {
					out.push_back(c);
				}
			}
			return out;
		}

		// copies a_text without commas that directly precede a closing bracket
		inline std::string DropTrailingCommas(std::string_view a_text)
		{
			std::string out;
			out.reserve(a_text.size());
			bool inString = false;
			for (std::size_t i = 0; i < a_text.size(); ++i) {
				const char c = a_text[i];
				if (inString) {
					out.push_back(c);
					if (c == '\\' && i + 1 < a_text.size()) {
						out.push_back(a_text[++i]);
					} else if (c == '"') {
						inString = false;
					}
					continue;
				}
				if (c == '"') {
					inString = true;
				} else if (c == ',') {
					const auto next = a_text.find_first_not_of(" \t\r\n", i + 1);
					if (next != std::string_view::npos && (a_text[next] == '}' || a_text[next] == ']')) {
						continue;
					}
				}
				out.push_back(c);
			}
			return out;
		}
	}

	// Accepts comments, trailing commas and a UTF-8 byte order mark, as hand-written mod JSON often has them
	[[nodiscard]] inline nlohmann::json ParseLenient(std::string_view a_text, Trailing a_trailing = Trailing::kReject)
	{
		if (a_text.starts_with("\xEF\xBB\xBF")) {
			a_text.remove_prefix(3);
		}
		const auto text = Detail::DropTrailingCommas(Detail::StripComments(a_text));
		if (a_trailing == Trailing::kReject) {
			return nlohmann::json::parse(text);
		}
		std::istringstream in(text);
		nlohmann::json     out;
		in >> out;
		return out;
	}
}
