#ifndef MATH_H
#define MATH_H

#include <cmath>
#include <array>
#include <functional>

template <typename T, size_t minSize = 1, size_t maxSize = ~size_t{} >
concept IsTuple = requires(T t) { { std::get<0>(t) }; } and (std::tuple_size_v<std::remove_cvref_t<T>>-minSize) <= (maxSize - minSize);

template <typename T, typename U, size_t minSize = 1, size_t maxSize = ~size_t{} >
concept ArithPair = IsTuple<T, minSize, maxSize> and (IsTuple<U, minSize, maxSize> or std::is_arithmetic_v<std::remove_cvref_t<U>>);

// sum of vector elements
auto sum(const auto& vec) requires IsTuple<decltype(vec)> {
	return std::apply([](auto&...v) {
		return (v + ...);
		}, vec);
}

// multiply vector by vector or scalar
template <typename BinaryOp = std::multiplies<void>, typename T = std::array<float, 3>, typename U = T, bool Scalar = std::is_arithmetic_v<U>>
auto mult(const T& vec, const U& val, auto&&...more) requires IsTuple<T> {
	using E = std::conditional_t<Scalar, std::array<U, std::tuple_size_v<T>>, U>;
	constexpr size_t N = std::min(std::tuple_size_v<T>, std::tuple_size_v<E>);

	// figure out what type to return
	using R = decltype([]<size_t...I>(std::index_sequence<I...>)->std::conditional_t < requires{vec[0]; },
		std::array<std::common_type_t<std::tuple_element_t<I, T>..., std::tuple_element_t<I, E>...>, N>,			// choose std::array
		std::tuple<std::common_type_t<std::tuple_element_t<I, T>, std::tuple_element_t<I, E>>... >> {}(std::make_index_sequence<N>{}));	// choose std::tuple

	// perform the operation
	auto result = [&]<size_t... I>(std::index_sequence<I...>)->R {
		if constexpr (Scalar)
			return { BinaryOp{}(std::get<I>(vec), val)... };
		else
			return { BinaryOp{}(std::get<I>(vec), std::get<I>(val))... };
	} (std::make_index_sequence<N>{});

	if constexpr (sizeof...(more))
		return mult<BinaryOp>(std::move(result), std::forward<decltype(more)>(more)...);
	return result;
}

auto operator+(auto&& a, auto&& b) requires ArithPair<decltype(a), decltype(b)> {
	return mult<std::plus<void>>, (a, b);
}
auto operator-(auto&& a, auto&& b) requires ArithPair<decltype(a), decltype(b)> {
	return mult<std::minus<void>>, (a, b);
}
auto operator/(auto&& a, auto&& b) requires ArithPair<decltype(a), decltype(b)> {
	return mult<std::divides<void>>, (a, b);
}
auto operator*(auto&& a, auto&& b) requires ArithPair<decltype(a), decltype(b)> {
	return mult<std::multiplies<void>>, (a, b);
}

template <typename T, typename U = T>
auto dot(const T& vec, const U& vec2) {
	return sum(vec * vec2);
}
auto length(const auto& vec) {
	return std::sqrt(dot(vec, vec));
}
auto normalized(const auto& vec) {
	return vec * (1 / length(vec));
}

#endif // !MATH_H