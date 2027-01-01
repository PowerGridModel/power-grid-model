// SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
//
// SPDX-License-Identifier: MPL-2.0

#pragma once

#include <concepts>
#include <string_view>
#include <type_traits>

namespace power_grid_model::validation {

template <class Value> struct TypedField {
    using value_type = Value;
    std::string_view name;
};

template <class Value> constexpr TypedField<Value> typed_field(std::string_view name) { return {.name = name}; }

namespace detail {

template <class Member> struct member_value_type;

template <class Owner, class Value> struct member_value_type<Value Owner::*> {
    using type = Value;
};

template <class Expected, class Field>
concept field_has_value_type = std::same_as<Expected, typename std::remove_cvref_t<Field>::value_type>;

} // namespace detail

template <auto member>
    requires std::is_member_object_pointer_v<decltype(member)>
constexpr auto typed_field(std::string_view name) {
    return TypedField<typename detail::member_value_type<decltype(member)>::type>{.name = name};
}

template <class Record> struct fields;

} // namespace power_grid_model::validation
