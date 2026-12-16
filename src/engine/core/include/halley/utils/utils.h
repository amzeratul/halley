/*****************************************************************\
           __
          / /
		 / /                     __  __
		/ /______    _______    / / / / ________   __       __
	   / ______  \  /_____  \  / / / / / _____  | / /      / /
	  / /      | / _______| / / / / / / /____/ / / /      / /
	 / /      / / / _____  / / / / / / _______/ / /      / /
	/ /      / / / /____/ / / / / / / |______  / |______/ /
   /_/      /_/ |________/ / / / /  \_______/  \_______  /
                          /_/ /_/                     / /
			                                         / /
		       High Level Game Framework            /_/

  ---------------------------------------------------------------

  Copyright (c) 2007-2011 - Rodrigo Braz Monteiro.
  This file is subject to the terms of halley_license.txt.

\*****************************************************************/

#pragma once

#include "macros.h"

#include <algorithm>
#include <limits>
#include <list>
#include <cmath>

#include <memory>
#include <array>
#include <functional>
#include <halley/data_structures/vector.h>
#include "halley/support/assert.h"

#include "type_traits.h"

namespace Halley {
	
	template <typename T>
	[[nodiscard]] constexpr inline T clamp(T value, T minValue, T maxValue)
	{
		return std::min(std::max(minValue, value), maxValue);
	}

	template <typename T>
	[[nodiscard]] constexpr inline T clamp2(T value, T minValue, T maxValue)
	{
		return std::max(minValue, std::min(value, maxValue));
	}

	template <typename T>
	[[nodiscard]] constexpr inline T maxAbs(T a, T b)
	{
		return abs(a) > abs(b) ? a : b;
	}

	template <typename T>
	[[nodiscard]] constexpr inline T minAbs(T a, T b)
	{
		return abs(a) < abs(b) ? a : b;
	}

	template <typename T>
	[[nodiscard]] constexpr inline bool rangeIntersection(T s1, T e1, T s2, T e2)
	{
		return (s1 < e2) && (s2 < e1);
	}

	[[nodiscard]] constexpr double pi()
	{
		return 3.1415926535897932384626433832795;
	}

	[[nodiscard]] constexpr float pif()
	{
		return 3.1415926535897932384626433832795f;
	}

	// True modulo definition
	template <typename T> [[nodiscard]] constexpr inline T modulo (T a, T b)
	{
		static_assert(std::is_signed<T>::value, "Must be signed to use modulo operation");
		T res = a % b;
		if (res < 0) res = b+res;
		return res;
	}

	template <typename T> [[nodiscard]] constexpr inline T floatModulo (T a, T b)
	{
		if (b == 0) return a;
		return a - b * std::floor(a/b);
	}
	template <> [[nodiscard]] constexpr inline float modulo (float a, float b) { return floatModulo(a, b); }
	template <> [[nodiscard]] constexpr inline double modulo (double a, double b) { return floatModulo(a, b); }

	// Float floor division (e.g. -0.5 / 2 = -1.0)
	template <typename T>
	[[nodiscard]] constexpr inline T floorDivFloat (T a, T b)
	{
		return floor(a / b);
	}

	// Int floor division (e.g. -2 / 3 = -1)
	template <typename T>
	[[nodiscard]] constexpr inline T floorDivInt (T a, T b)
	{
		T result = a / b;
		if (a % b < 0) {
			--result;
		}
		return result;
	}

	// Generic floor divs
	[[nodiscard]] constexpr inline float floorDiv (float a, float b) { return floorDivFloat(a, b); }
	[[nodiscard]] constexpr inline double floorDiv (double a, double b) { return floorDivFloat(a, b); }
	[[nodiscard]] constexpr inline long floorDiv (long a, long b) { return floorDivInt(a, b); }
	[[nodiscard]] constexpr inline int floorDiv (int a, int b) { return floorDivInt(a, b); }
	[[nodiscard]] constexpr inline short floorDiv (short a, short b) { return floorDivInt(a, b); }
	[[nodiscard]] constexpr inline char floorDiv (char a, char b) { return floorDivInt(a, b); }

	// Interpolation
	template <typename T>
	[[nodiscard]] constexpr inline T interpolate(T a, T b, float factor)
	{
		return static_cast<T>(a * (1 - factor) + b * factor);
	}

	template <typename T>
	[[nodiscard]] constexpr inline T lerp(T a, T b, float factor)
	{
		return static_cast<T>(a * (1 - factor) + b * factor);
	}

	template <typename T>
	[[nodiscard]] constexpr inline float invLerp(T value, T minVal, T maxVal)
	{
		return static_cast<float>(value - minVal) / static_cast<float>(maxVal - minVal);
	}

	template <typename T>
	[[nodiscard]] constexpr inline float invLerpClamp(T value, T minVal, T maxVal)
	{
		return clamp<T>(static_cast<float>(value - minVal) / static_cast<float>(maxVal - minVal), 0, 1);
	}

	// Dampened interpolation
	template <typename T>
	[[nodiscard]] constexpr inline T damp(T a, T b, float lambda, float dt)
	{
		return lerp<T>(a, b, 1.0f - std::exp(-lambda * dt));
	}

	// Advance a to b by up to inc
	template<typename T>
	[[nodiscard]] constexpr static T advance(T a, T b, T inc)
	{
		if (a < b) {
			return std::min(a + inc, b);
		} else {
			return std::max(a - inc, b);
		}
	}

	// Combination of damp and advance
	template <typename T>
	[[nodiscard]] constexpr static T dampAdvance(T a, T b, float lambda, T linearFactor, float dt)
	{
		return advance<T>(damp<T>(a, b, lambda, dt), b, linearFactor * dt);
	}

	template <typename T>
	[[nodiscard]] constexpr static bool floatEquals(T a, T b, int nULPs = 4)
	{
		// Code is from https://en.cppreference.com/w/cpp/types/numeric_limits/epsilon.html
		const auto m = std::min(std::fabs(a), std::fabs(b));
		const auto exp = m < std::numeric_limits<T>::min() ? std::numeric_limits<T>::min_exponent - 1 : std::ilogb(m);
		return std::fabs(a - b) <= nULPs * std::ldexp(std::numeric_limits<T>::epsilon(), exp);
	}

	template <typename T>
	[[nodiscard]] constexpr T snapNearInteger(T val, float epsilon = 0.001f)
	{
		const auto rounded = std::round(val);
		return std::abs(rounded - val) <= epsilon ? rounded : val;
	}

	namespace Detail {
		template<class T> using QuantizeMember = decltype(std::declval<T>().quantize(std::declval<float>()));
	}
	
	template <typename T>
	[[nodiscard]] constexpr inline T quantize(T a, float factor)
	{
		static_assert(is_detected_v<Detail::QuantizeMember, T> || std::is_scalar_v<T>, "Type does not support quantization.");
		
		if constexpr (is_detected_v<Detail::QuantizeMember, T>) {
			return a.quantize(factor);
		} else if constexpr (std::is_scalar_v<T>) {
			return std::round(a / factor) * factor;
		} else {
			// Will never be reached due to static_assert above
			return a;
		}
	}

	template <typename T>
	[[nodiscard]] constexpr T sinRange(T angle, T min, T max)
	{
		return lerp(min, max, sin(angle) * T(0.5) + T(0.5));
	}

	template <typename T>
	[[nodiscard]] constexpr T cosRange(T angle, T min, T max)
	{
		return lerp(min, max, cos(angle) * T(0.5) + T(0.5));
	}

	// Smoothing
	template <typename T>
	[[nodiscard]] constexpr inline T smoothCos(T a)
	{
		return (T(1) - T(std::cos(a * pi()))) * T(0.5);
	}

	template <typename T>
	[[nodiscard]] constexpr inline T overshootCurve(T x)
	{
		return T(pow(1.0f - x, 3.0f) * sin(2.5f * pi() * pow(x, 3.0f)) * 4.0f + (1.0f - pow(1.0f - x, 3.0f)) * sin(x * pi() * 0.5f));
	}

	// ASR (attack-sustain-release) envelope
	// Returns 0 at start of attack and end of release, 1 during sustain
	// Attack and release are linear interpolations
	template <typename T>
	[[nodiscard]] constexpr inline T asr(T x, T a, T s, T r) {
		if (x < a) {
			return floatEquals<T>(a, 0.0f) ? 0.0f : std::max<T>(x / a, 0.0f);
		}
		T as = a + s;
		if (x < as || floatEquals<T>(r, 0.0f)) {
			return 1;
		}
		return std::max<T>(1 - ((x - as) / r), 0.0f);
	}

	// Next power of 2
	template<typename T>
	[[nodiscard]] constexpr static T nextPowerOf2(T val)
	{
		--val;
		val = (val >> 1) | val;
		val = (val >> 2) | val;
		val = (val >> 4) | val;
		val = (val >> 8) | val;
		val = (val >> 16) | val;
		return val+1;
	}

	[[nodiscard]] constexpr inline int fastLog2Floor (uint32_t value) {
		// From https://stackoverflow.com/questions/11376288/fast-computing-of-log2-for-64-bit-integers
		constexpr char tab32[32] = { 0, 9, 1, 10, 13, 21, 2, 29, 11, 14, 16, 18, 22, 25, 3, 30, 8, 12, 20, 28, 15, 17, 24, 7, 19, 27, 23, 6, 26, 5, 4, 31 };

		HalleyAssertDev(value > 0);
		value |= value >> 1;
		value |= value >> 2;
		value |= value >> 4;
		value |= value >> 8;
		value |= value >> 16;
		return static_cast<int>(tab32[uint32_t(value * 0x07C4ACDD) >> 27]);
	}

	[[nodiscard]] constexpr inline int fastLog2Floor (uint64_t value)
	{
		if (value == 0) {
			return 0;
		}
		
		// From https://stackoverflow.com/questions/11376288/fast-computing-of-log2-for-64-bit-integers
		constexpr char tab64[64] = { 63,  0, 58,  1, 59, 47, 53,  2, 60, 39, 48, 27, 54, 33, 42,  3, 61, 51, 37, 40, 49, 18, 28, 20,  55, 30, 34, 11, 43, 14, 22,  4, 62, 57, 46, 52, 38, 26, 32, 41, 50, 36, 17, 19, 29, 10, 13, 21, 56, 45, 25, 31, 35, 16,  9, 12, 44, 24, 15,  8, 23,  7,  6,  5};

		value |= value >> 1;
		value |= value >> 2;
		value |= value >> 4;
		value |= value >> 8;
		value |= value >> 16;
		value |= value >> 32;
		return static_cast<int>(tab64[uint64_t((value - (value >> 1)) * 0x07EDD5E59A4E28C2) >> 58]);
	}

	[[nodiscard]] constexpr inline int fastLog2Ceil (uint32_t value)
	{
		if (value <= 1) {
			return static_cast<int>(value);
		}
		return fastLog2Floor(value - 1) + 1;
	}

	[[nodiscard]] constexpr inline int fastLog2Ceil (uint64_t value)
	{
		if (value <= 1) {
			return static_cast<int>(value);
		}
		return fastLog2Floor(value - 1) + 1;
	}

	// Align address
	template <typename T>
	[[nodiscard]] constexpr T alignUp(T val, T align)
	{
		return val + (align - (val % align)) % align;
	}

	template <typename T>
	[[nodiscard]] constexpr T alignDown(T val, T align)
	{
		return (val / align) * align;
	}

	template <typename T>
	[[nodiscard]] constexpr T signOf(T val)
	{
		if (val == 0) {
			return 0;
		} else if (val > 0) {
			return 1;
		} else {
			return -1;
		}
	}

    template <typename T>
    [[nodiscard]] constexpr size_t countBits(T val)
    {
        size_t c = 0;
        for (; val != 0; c++) {
            val &= val - 1;
        }
        return c;
    }

    template <typename T>
    [[nodiscard]] constexpr size_t leastSignificantBit(T val)
    {
        size_t c = 0;
        if (val != 0) {
            val = (val ^ (val - 1)) >> 1;
            while (val != 0) {
                val >>= 1;
                c++;
            }
        } else {
            c = 8 * sizeof(T);
        }
        return c;
    }

    template <typename T>
    [[nodiscard]] constexpr size_t mostSignificantBit(T val)
    {
        size_t c = 0;
        while (val != 0) {
            val >>= 1;
            c++;
        }
        return c;
    }

    template <typename T>
    [[nodiscard]] constexpr T rotateLeft(const T val, size_t n)
    {
        return (T) (T(val << n) | T(val >> ((8 * sizeof(T)) - n)));
    }

    template <typename T>
    [[nodiscard]] constexpr T rotateRight(const T val, size_t n)
    {
        return (T) (T(val >> n) | T(val << ((8 * sizeof(T)) - n)));
    }

	template <typename To, typename T>
	[[nodiscard]] constexpr decltype(auto) forwardLike(T& value)
	{
		if constexpr (std::is_lvalue_reference_v<To>) {
			return value;
		} else {
			return std::move(value);
		}
	}

	// Prefetch data from memory
	static inline void prefetchL1(const void* p) {
#if defined( _MSC_VER)
		_mm_prefetch(static_cast<const char*>(p), _MM_HINT_T0);
#else
		__builtin_prefetch(p, 0, 3);
#endif
	}
	static inline void prefetchL2(const void* p) {
#if defined( _MSC_VER)
		_mm_prefetch(static_cast<const char*>(p), _MM_HINT_T1);
#else
		__builtin_prefetch(p, 0, 2);
#endif
	}

	template <int lines, size_t cacheLineSize>
	static inline void prefetchLinesL1(const char* p) {
		prefetchL1(p);
		if constexpr (lines > 1) {
			prefetchLinesL1<lines - 1, cacheLineSize>(p + cacheLineSize);
		}
	}

	template <int lines, size_t cacheLineSize>
	static inline void prefetchLinesL2(const char* p) {
		prefetchL2(p);
		if constexpr (lines > 1) {
			prefetchLinesL2<lines - 1, cacheLineSize>(p + cacheLineSize);
		}
	}

	template <typename T>
	static inline void prefetchObjectL1(const T& v)
	{
		const char* addr = reinterpret_cast<const char*>(&v);
		constexpr size_t cacheLineSize = 64;
		constexpr size_t lines = (sizeof(T) + cacheLineSize - 1) / cacheLineSize;
		prefetchLinesL1<lines, cacheLineSize>(addr);
	}

	template <typename T>
	static inline void prefetchObjectL2(const T& v)
	{
		const char* addr = reinterpret_cast<const char*>(&v);
		constexpr size_t cacheLineSize = 64;
		constexpr size_t lines = (sizeof(T) + cacheLineSize - 1) / cacheLineSize;
		prefetchLinesL2<lines, cacheLineSize>(addr);
	}
	
	template <size_t maxLines, typename T>
	static inline void prefetchObjectHeadL1(const T& v)
	{
		constexpr size_t cacheLineSize = 64;
		constexpr size_t lines = std::min(maxLines, (sizeof(T) + cacheLineSize - 1) / cacheLineSize);
		prefetchLinesL1<static_cast<int>(lines), cacheLineSize>(reinterpret_cast<const char*>(&v));
	}
}
