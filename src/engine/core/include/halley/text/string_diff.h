#pragma once

#include "halleystring.h"
#include "string_converter.h"

namespace Halley {
    enum class StringDiffType {
        Common,
        Delete,
        Add
    };

	template <>
	struct EnumNames<StringDiffType> {
		constexpr auto operator()() const {
			return std::to_array({
				"common",
				"delete",
				"add"
			});
		}
	};

    struct StringDiffEntry {
        StringDiffType type;
        String str;
    };

    struct StringDiffOptions {
        bool collapseSmall = false; // Collapse small common strings to preceding ones. e.g. +"Hello" -"Hi" c" " -> +"Hello " -"Hi "
        bool makeWhitespaceVisible = false; // Make whitespace only changes visible
        bool mergeAdjacentAddsAndRemoves = true; // Merge adds and deletes as long as they don't go over a "common"
    };

    class StringDiff {
    public:
        static Vector<StringDiffEntry> makeDiff(std::string_view a, std::string_view b, StringDiffOptions options = {});
        static Vector<StringDiffEntry> makeWordDiff(std::string_view a, std::string_view b, StringDiffOptions options = {});
        static Vector<StringDiffEntry> makeDiff(std::u32string_view a, std::u32string_view b, StringDiffOptions options = {});
    };
}
