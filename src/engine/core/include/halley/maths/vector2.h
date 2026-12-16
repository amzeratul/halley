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

#include <cmath>
#include "angle.h"
#include <halley/utils/utils.h>
#include "halley/text/string_converter.h"
#include <gsl/gsl>
#include <compare>

namespace Halley {
	//////////////////////////////
	// Vector2D class declaration
	template <typename T=float, class U=Angle<float>>
	class alignas(sizeof(T)*2) Vector2D {
	private:
		constexpr static T mod(T a, T b) noexcept
		{
			if constexpr (std::is_integral_v<T>) {
				return a % b;
			} else {
				return std::fmod(a, b);
			}
		}

	public:
		using ScalarType = T;
		T x = 0;
		T y = 0;

		// Constructors
		constexpr Vector2D() noexcept = default;
		constexpr Vector2D(T x, T y) noexcept : x(x), y(y) {}
		constexpr Vector2D(const Vector2D& vec) noexcept = default;
		template <typename V> constexpr explicit Vector2D (const Vector2D<V>& vec) noexcept : x(static_cast<T>(vec.x)), y(static_cast<T>(vec.y)) {}

		constexpr Vector2D (T length, U angle) noexcept
		{
			const float s = angle.sin();
			const float c = angle.cos();
			x = c * length;
			y = s * length;
		}

		// Getter
		[[nodiscard]] constexpr T& operator[](size_t n)
		{
			HalleyAssertDev(n <= 1);
			return (&x)[n];
		}

		[[nodiscard]] constexpr T operator[](size_t n) const
		{
			HalleyAssertDev(n <= 1);
			return (&x)[n];
		}

		// Assignment and comparison
		constexpr Vector2D& operator= (const Vector2D& param) = default;
		constexpr Vector2D& operator= (Vector2D&& param) noexcept = default;
		constexpr Vector2D& operator= (T param) { x = param; y = param; return *this; }
		[[nodiscard]] constexpr bool operator == (Vector2D param) const { return x == param.x && y == param.y; }
		[[nodiscard]] constexpr bool operator != (Vector2D param) const { return x != param.x || y != param.y; }
		[[nodiscard]] constexpr auto operator <=> (Vector2D param) const -> decltype(x <=> x) { return x != param.x ? x <=> param.x : y <=> param.y; }

		// Basic algebra
		[[nodiscard]] constexpr Vector2D operator + (Vector2D param) const { return Vector2D(x + param.x,y + param.y); }
		[[nodiscard]] constexpr Vector2D operator - (Vector2D param) const { return Vector2D(x - param.x,y - param.y); }
		[[nodiscard]] constexpr Vector2D operator * (Vector2D param) const { return Vector2D(x * param.x,y * param.y); }
		[[nodiscard]] constexpr Vector2D operator / (Vector2D param) const { return Vector2D(x / param.x,y / param.y); }
		[[nodiscard]] constexpr Vector2D operator % (Vector2D param) const { return Vector2D(mod(x, param.x), mod(y, param.y)); }

		[[nodiscard]] constexpr Vector2D modulo(Vector2D param) const { return Vector2D(Halley::modulo<T>(x, param.x), Halley::modulo<T>(y, param.y)); }
		[[nodiscard]] constexpr Vector2D floorDiv(Vector2D param) const { return Vector2D(Halley::floorDiv(x, param.x), Halley::floorDiv(y, param.y)); }

		[[nodiscard]] constexpr Vector2D operator - () const { return Vector2D(-x,-y); }

		template <typename V>
		[[nodiscard]] constexpr Vector2D operator * (V param) const { return Vector2D(T(x * param), T(y * param)); }

		template <typename V>
		[[nodiscard]] constexpr Vector2D operator / (V param) const { return Vector2D(T(x / param), T(y / param)); }

		template <typename V>
		[[nodiscard]] constexpr Vector2D operator % (V param) const { return Vector2D(T(x % param), T(y % param)); }

		// In-place operations
		constexpr Vector2D& operator += (Vector2D param) { x += param.x; y += param.y; return *this; }
		constexpr Vector2D& operator -= (Vector2D param) { x -= param.x; y -= param.y; return *this; }
		constexpr Vector2D& operator *= (Vector2D param) { x *= param.x; y *= param.y; return *this; }
		constexpr Vector2D& operator /= (Vector2D param) { x /= param.x; y /= param.y; return *this; }
		constexpr Vector2D& operator %= (Vector2D param) { x %= param.x; y %= param.y; return *this; }
		constexpr Vector2D& operator *= (const T param) { x *= param; y *= param; return *this; }
		constexpr Vector2D& operator /= (const T param) { x /= param; y /= param; return *this; }

		// Get the normalized vector (unit vector)
		[[nodiscard]] constexpr Vector2D unit() const
		{
			const float len = length();
			if (len != 0) {
				return (*this) / len;
			} else {
				return Vector2D(0, 0);
			}
		}

		[[nodiscard]] constexpr Vector2D normalized() const
		{
			return unit();
		}

		[[nodiscard]] constexpr std::pair<Vector2D, float> unitAndLength() const
		{
			const float len = length();
			if (len != 0) {
				return { (*this) / len, len };
			} else {
				return { Vector2D(0, 0), 0.0f };
			}
		}

		constexpr void normalize()
		{
			*this = unit();
		}

		// Get the orthogonal vector
		[[nodiscard]] constexpr Vector2D orthoLeft() const { return Vector2D(-y, x); }
		[[nodiscard]] constexpr Vector2D orthoRight() const { return Vector2D(y, -x); }

		// Flips
		[[nodiscard]] constexpr Vector2D flipHorizontal() const { return Vector2D(-x, y); }
		[[nodiscard]] constexpr Vector2D flipVertical() const { return Vector2D(x, -y); }

		// Cross product (the Z component of it)
		[[nodiscard]] constexpr T cross(Vector2D param) const { return x * param.y - y * param.x; }

		// Dot product
		[[nodiscard]] constexpr T dot(Vector2D param) const { return (x * param.x) + (y * param.y); }

		// Length
		[[nodiscard]] constexpr T length() const { return static_cast<T>(std::sqrt(squaredLength())); }
		[[nodiscard]] constexpr T len() const { return length(); }
		[[nodiscard]] constexpr T manhattanLength() const { return std::abs(x) + std::abs(y); }

		// Squared length, often useful and much faster
		[[nodiscard]] constexpr T squaredLength () const { return x*x+y*y; }

		// Projection on another vector
		[[nodiscard]] constexpr Vector2D projection (Vector2D param) const
		{
			Vector2D unit = param.unit();
			return this->dot(unit) * unit;
		}
		[[nodiscard]] constexpr T projectionLength (Vector2D param) const
		{
			return this->dot(param.unit());
		}

		// Decompose into normal and tangent vectors
		[[nodiscard]] constexpr std::pair<Vector2D, Vector2D> decompose(Vector2D normal) const
		{
			const auto n = this->dot(normal) * normal;
			const auto t = *this - n;
			return { n, t };
		}

		// Rounding
		[[nodiscard]] constexpr Vector2D floor() const { return Vector2D(static_cast<T>(std::floor(x)), static_cast<T>(std::floor(y))); }
		[[nodiscard]] constexpr Vector2D ceil() const { return Vector2D(static_cast<T>(std::ceil(x)), static_cast<T>(std::ceil(y))); }
		[[nodiscard]] constexpr Vector2D round() const { return Vector2D(static_cast<T>(std::round(x)), static_cast<T>(std::round(y))); }
		[[nodiscard]] constexpr Vector2D snapNearInteger(float epsilon = 0.001f) const { return Vector2D(Halley::snapNearInteger<T>(x, epsilon), Halley::snapNearInteger<T>(y, epsilon)); }
		[[nodiscard]] constexpr Vector2D quantize(float amount) const { return Vector2D(static_cast<T>(Halley::quantize(x, amount)), static_cast<T>(Halley::quantize(y, amount))); }
		
		// Gets the angle that this vector is pointing to
		[[nodiscard]] constexpr U angle () const
		{
			const auto result = std::atan2(y, x);
			U angle;
			if (!std::isnan(result) && !std::isinf(result)) {
				angle.setRadians(result);
			}
			return angle;
		}

		// Rotates vector by an angle
		[[nodiscard]] constexpr Vector2D rotate (U angle) const
		{
			const T sin = angle.sin();
			const T cos = angle.cos();
			return Vector2D(x*cos - y*sin, x*sin + y*cos);
		}

		// Rotates vector by sine and cosine
		[[nodiscard]] constexpr Vector2D rotate (T sine, T cosine) const
		{
			return Vector2D(x*cosine - y*sine, x*sine + y*cosine);
		}

		// Removes the length of the vector along the given axis
		[[nodiscard]] constexpr Vector2D neutralize (Vector2D param) const
		{
			return *this - dot(param)*param;
		}

		[[nodiscard]] constexpr T productOfElements() const
		{
			return x * y;
		}

		[[nodiscard]] String toString() const
		{
			return String("(") + x + ", " + y + ")";
		}

		[[nodiscard]] constexpr Vector2D abs() const
		{
			return Vector2D(std::abs(x), std::abs(y));
		}

		[[nodiscard]] constexpr bool isValid() const
		{
			return !std::isnan(x) && !std::isnan(y) && !std::isinf(x) && !std::isinf(y);
		}

		[[nodiscard]] bool epsilonEquals(Vector2D other, float epsilon) const
		{
			return std::abs(x - other.x) < epsilon
				&& std::abs(y - other.y) < epsilon;
		}

		[[nodiscard]] constexpr static Vector2D<T,U> min(Vector2D<T,U> a, Vector2D<T,U> b)
		{
			return Vector2D<T,U>(std::min(a.x, b.x), std::min(a.y, b.y));
		}

		[[nodiscard]] constexpr static Vector2D<T,U> max(Vector2D<T,U> a, Vector2D<T,U> b)
		{
			return Vector2D<T,U>(std::max(a.x, b.x), std::max(a.y, b.y));
		}

		[[nodiscard]] constexpr Vector2D withX(T value) const
		{
			return Vector2D(value, y);
		}

		[[nodiscard]] constexpr Vector2D withY(T value) const
		{
			return Vector2D(x, value);
		}

		[[nodiscard]] constexpr Vector2D scaleX(T value) const
		{
			return Vector2D(x * value, y);
		}

		[[nodiscard]] constexpr Vector2D scaleY(T value) const
		{
			return Vector2D(x, y * value);
		}

	};

	////////////////////
	// Global operators
	template <typename T, class U, typename V, std::enable_if_t<std::is_arithmetic_v<V>, int> = 0>
	constexpr inline Vector2D<T, U> operator * (V f, const Vector2D<T,U> &v)
	{
		return Vector2D<T, U>(T(f * v.x), T(f * v.y));
	}
	
	////////////
	// Typedefs
	typedef Vector2D<double> Vector2d;
	typedef Vector2D<> Vector2f;
	typedef Vector2D<int> Vector2i;
	typedef Vector2D<short> Vector2s;
	typedef Vector2D<char> Vector2c;
	typedef Vector2f Position;
	typedef Vector2f Size;
	
	static_assert(std::is_trivially_copyable_v<Vector2f>);
}

namespace std {
	template<>
	struct hash<Halley::Vector2i>
	{
		constexpr size_t operator()(const Halley::Vector2i& v) const noexcept
		{
			return Halley::Hash::hash(&v.x, 2);
		}
	};

	template<>
	struct hash<Halley::Vector2f>
	{
		constexpr size_t operator()(const Halley::Vector2f& v) const noexcept
		{
			return Halley::Hash::hash(&v.x, 2);
		}
	};
}
