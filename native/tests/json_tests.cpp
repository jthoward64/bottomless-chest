// SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Fixtures.h"

#include "core/Json.h"

using namespace Fx;

TEST_CASE("lenient json: line and block comments")
{
	const auto j = ParseLenient("{\n// line\n\"a\": 1, /* block\n over lines */ \"b\": 2 // tail\n}");
	CHECK(j.at("a") == 1);
	CHECK(j.at("b") == 2);
}

TEST_CASE("lenient json: trailing commas in objects and arrays, nested, with whitespace before the bracket")
{
	const auto j = ParseLenient("{ \"a\": [1, 2, [3,\n\t],\r\n ], \"b\": { \"c\": {}, }, }");
	CHECK(j.at("a").size() == 3u);
	CHECK(j.at("a")[2].size() == 1u);
	CHECK(j.at("b").at("c").is_object());
}

TEST_CASE("lenient json: commas and brackets inside strings are left alone")
{
	const auto j = ParseLenient(R"({ "a": "x,]", "b": "y, }", "c": ",", })");
	CHECK(j.at("a") == "x,]");
	CHECK(j.at("b") == "y, }");
	CHECK(j.at("c") == ",");
}

TEST_CASE("lenient json: escaped quotes and backslashes keep string boundaries right")
{
	const auto j = ParseLenient(R"({ "q": "say \"hi\",}", "path": "C:\\", "after": [1,], })");
	CHECK(j.at("q") == "say \"hi\",}");
	CHECK(j.at("path") == "C:\\");
	CHECK(j.at("after").size() == 1u);
}

TEST_CASE("lenient json: a lone comma before a bracket is dropped too")
{
	CHECK(ParseLenient("[,]") == json::array());
	CHECK(ParseLenient("{ , }") == json::object());
}

TEST_CASE("lenient json: strict JSON passes through unchanged")
{
	const auto text = R"({"a":[1,2,{"b":null,"c":true,"d":"e"}],"f":-1.5e3})";
	CHECK(ParseLenient(text) == json::parse(text));
}

TEST_CASE("lenient json: still rejects what is not JSON")
{
	CHECK_THROWS(ParseLenient(""));
	CHECK_THROWS(ParseLenient("{"));
	CHECK_THROWS(ParseLenient("{ a: 1 }"));
	CHECK_THROWS(ParseLenient("{ \"a\": 1,, }"));
	CHECK_THROWS(ParseLenient("{\"a\": \"unterminated}"));
	CHECK_THROWS(ParseLenient("{} {}"));
}

TEST_CASE("lenient json: comment markers inside strings are text")
{
	const auto j = ParseLenient(R"({ "$schema": "https://example.com/a.json", "b": "/* not a comment */", })");
	CHECK(j.at("$schema") == "https://example.com/a.json");
	CHECK(j.at("b") == "/* not a comment */");
}

TEST_CASE("lenient json: a comment between a trailing comma and its bracket")
{
	const auto j = ParseLenient("{ \"a\": [1, 2, // last\n ], \"b\": 1, /* end */ }");
	CHECK(j.at("a").size() == 2u);
	CHECK(j.at("b") == 1);
}

TEST_CASE("lenient json: a UTF-8 byte order mark is skipped")
{
	CHECK(ParseLenient("\xEF\xBB\xBF{\"a\":1}").at("a") == 1);
}

TEST_CASE("lenient json: ignoring trailing content keeps only the first value, as InventoryInjector's reader does")
{
	const auto twice = std::string(R"({"rules":[{"x":1}]})") + "\n" + R"({"rules":[{"x":2},{"x":3}]})";
	CHECK_THROWS(ParseLenient(twice));
	const auto first = ParseLenient(twice, Trailing::kIgnore);
	REQUIRE(first.at("rules").size() == 1u);
	CHECK(first.at("rules")[0].at("x") == 1);
	CHECK(ParseLenient("[1,2,] trailing words", Trailing::kIgnore) == json::array({ 1, 2 }));
	CHECK_THROWS(ParseLenient("not json", Trailing::kIgnore));
	CHECK_THROWS(ParseLenient("", Trailing::kIgnore));
}
