#pragma once

#include <type_traits>
#include <gsl/span>

namespace Halley
{
	// is_detected_v is based on https://en.cppreference.com/w/cpp/experimental/is_detected

	struct nonesuch {
	    ~nonesuch() = delete;
	    nonesuch(nonesuch const&) = delete;
	    void operator=(nonesuch const&) = delete;
	};

	namespace detail {
		template <class Default, class AlwaysVoid, template<class...> class Op, class... Args>
		struct detector {
			using value_t = std::false_type;
			using type = Default;
		};
		 
		template <class Default, template<class...> class Op, class... Args>
		struct detector<Default, std::void_t<Op<Args...>>, Op, Args...> {
			using value_t = std::true_type;
			using type = Op<Args...>;
		};
	}
	 
	template <template<class...> class Op, class... Args>
	using is_detected = typename detail::detector<nonesuch, void, Op, Args...>::value_t;
	
	template<template<class...> class Expr, class... Args>
	constexpr bool is_detected_v = is_detected<Expr, Args...>::value;

	template <typename T>
	struct is_span : std::false_type{};
	template <typename T, size_t Extent>
	struct is_span<gsl::span<T, Extent>> : std::true_type{};
	template <typename T>
	constexpr bool is_span_v = is_span<T>::value;

}
