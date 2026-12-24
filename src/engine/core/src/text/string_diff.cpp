#include "halley/text/string_diff.h"
#include "../../../contrib/dtl/dtl.hpp"
#include "halley/utils/algorithm.h"

using namespace Halley;

namespace {
	bool isVisible(const String& str)
	{
		for (auto c: std::string_view(str)) {
			if (c != ' ' && c != '\n' && c != '\t') {
				return true;
			}
		}
		return false;
	}

	String makeVisible(const String& str)
	{
		return str.replaceAll(u8" ", u8"·").replaceAll(u8"\t", u8"\\t").replaceAll(u8"\n", u8"\\n");
	}

	Vector<StringDiffEntry> postProcess(Vector<StringDiffEntry> src, StringDiffOptions options)
	{
		size_t n = src.size();

		if (options.collapseSmall) {
			for (size_t i = 0; i < n; ++i) {
				if (i >= 2 && src[i].type == StringDiffType::Common) {
					const auto t0 = src[i - 2].type;
					const auto t1 = src[i - 1].type;
					if ((t0 == StringDiffType::Add && t1 == StringDiffType::Delete) || (t0 == StringDiffType::Delete && t1 == StringDiffType::Add)) {
						if (String::getUTF32Len(src[i].str) <= 2) {
							src[i - 2].str += src[i].str;
							src[i - 1].str += src[i].str;
							src.erase(src.begin() + i);
							--i;
							--n;
						}
					}
				}
			}
		}

		if (options.mergeAdjacentAddsAndRemoves) {
			std::optional<size_t> lastAdd;
			std::optional<size_t> lastDel;
			for (size_t i = 0; i < n; ++i) {
				if (src[i].type == StringDiffType::Common) {
					lastAdd = lastDel = std::nullopt;
					continue;
				}

				auto& lastIdx = src[i].type == StringDiffType::Add ? lastAdd : lastDel;
				if (lastIdx) {
					src[*lastIdx].str += src[i].str;
					src.erase(src.begin() + i);
					--i;
					--n;
				} else {
					lastIdx = i;
				}
			}
		}

		
		if (options.makeWhitespaceVisible) {
			for (auto& e: src) {
				if (e.type == StringDiffType::Add || e.type == StringDiffType::Delete) {
					if (!isVisible(e.str)) {
						e.str = makeVisible(e.str);
					}
				}
			}
		}

		return src;
	}

	void append(String& dst, char c)
	{
		dst += c;
	}

	void append(String& dst, char32_t c)
	{
		StringUTF32 s;
		s += c;
		dst += String(s);
	}

	void append(String& dst, const String& src)
	{
		dst += src;
	}

	void append(String& dst, const StringUTF32& src)
	{
		dst += String(src);
	}

	template <typename E, typename S>
	Vector<StringDiffEntry> doMakeDiff(const S& a, const S& b, StringDiffOptions options)
	{
		Vector<StringDiffEntry> result;

		auto diff = dtl::Diff<E, S>(a, b);
		diff.compose();

		for (const auto& e: diff.getSes().getSequence()) {
			StringDiffEntry entry;
			switch (e.second.type) {
			case dtl::SES_DELETE:
				entry.type = StringDiffType::Delete;
				break;
			case dtl::SES_COMMON:
				entry.type = StringDiffType::Common;
				break;
			case dtl::SES_ADD:
				entry.type = StringDiffType::Add;
				break;
			default:
				continue;
			}

			if (result.empty() || result.back().type != entry.type) {
				result += entry;
			}
			append(result.back().str, e.first);
		}

		return postProcess(result, options);
	}

	template<typename T>
	bool isSeparator(T c)
	{
		constexpr char delims[] = " ,;.?!:\"[]{}()\n\t";
		return std::find(std::begin(delims), std::end(delims), c) != std::end(delims);
	}

	template<typename StrType, typename StrViewType>
	Vector<StrType> splitInWords(StrViewType str)
	{
		Vector<StrType> result;

		size_t curStart = 0;
		for (size_t i = 0; i < str.size(); ++i) {
			const auto c = str[i];
			if (isSeparator(c)) {
				if (i > curStart) {
					result += StrType(str.substr(curStart, i - curStart));
				}
				result += StrType(str.substr(i, 1));
				curStart = i + 1;
			}
		}
		if (str.size() > curStart) {
			result += StrType(str.substr(curStart));
		}

		return result;
	}

	Vector<StringDiffEntry> makeTrivial(std::string_view str, StringDiffType type)
	{
		Vector<StringDiffEntry> result;
		result += StringDiffEntry{ type, str };
		return result;
	}

	Vector<StringDiffEntry> makeTrivial(std::u32string_view str, StringDiffType type)
	{
		Vector<StringDiffEntry> result;
		result += StringDiffEntry{ type, String(str) };
		return result;
	}
}

Vector<StringDiffEntry> StringDiff::makeDiff(std::string_view a, std::string_view b, StringDiffOptions options)
{
	if (a == b) {
		return makeTrivial(a, StringDiffType::Common);
	} else if (a.empty()) {
		return makeTrivial(b, StringDiffType::Add);
	} else if (b.empty()) {
		return makeTrivial(a, StringDiffType::Delete);
	}

	return doMakeDiff<char, std::string_view>(a, b, options);
}

Vector<StringDiffEntry> StringDiff::makeWordDiff(std::string_view a, std::string_view b, StringDiffOptions options)
{
	if (a == b) {
		return makeTrivial(a, StringDiffType::Common);
	} else if (a.empty()) {
		return makeTrivial(b, StringDiffType::Add);
	} else if (b.empty()) {
		return makeTrivial(a, StringDiffType::Delete);
	}

	Vector<String> wordsA = splitInWords<String, std::string_view>(a);
	Vector<String> wordsB = splitInWords<String, std::string_view>(b);

	return doMakeDiff<String, Vector<String>>(wordsA, wordsB, options);
}

Vector<StringDiffEntry> StringDiff::makeDiff(std::u32string_view a, std::u32string_view b, StringDiffOptions options)
{
	if (a == b) {
		return makeTrivial(a, StringDiffType::Common);
	} else if (a.empty()) {
		return makeTrivial(b, StringDiffType::Add);
	} else if (b.empty()) {
		return makeTrivial(a, StringDiffType::Delete);
	}

	return doMakeDiff<char32_t, std::u32string_view>(a, b, options);
}
