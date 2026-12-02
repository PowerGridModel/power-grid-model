# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0

from tools.mark_in_class_functions_inline import add_inline_specifiers

BASIC_FUNCTION_COUNT = 5
TEMPLATE_FUNCTION_COUNT = 4
CONSTRAINED_FUNCTION_COUNT = 2
REPOSITIONED_FUNCTION_COUNT = 3
CONSTRUCTOR_FUNCTION_COUNT = 1


def test_marks_in_class_definitions_and_defaulted_functions() -> None:
    source = """
void free_function() {}

struct Example {
    Example() {}
    ~Example() {}
    [[nodiscard]] int value() const { return 1; }
    int declared_only() const;
    virtual void pure() = 0;
    static int defaulted() = default;
    struct Nested {
        void nested() {}
    };
};
"""

    updated, count = add_inline_specifiers(source)

    assert count == BASIC_FUNCTION_COUNT
    assert "inline Example()" in updated
    assert "inline ~Example()" in updated
    assert "[[nodiscard]] inline int value()" in updated
    assert "int declared_only() const;" in updated
    assert "virtual void pure() = 0;" in updated
    assert "static inline int defaulted() = default;" in updated
    assert "inline void nested()" in updated
    assert "void free_function()" in updated


def test_ignores_function_like_text_and_lambda_initializers() -> None:
    source = r"""
struct Example {
    const char* text = "void fake() { }";
    const char* raw_text = R"tag(void fake_raw() {})tag";
    auto callback = [] { return 1; };
    std::function<void()> callback_object{};
    int real() { return 2; }
};
"""

    updated, count = add_inline_specifiers(source)

    assert count == 1
    assert 'const char* text = "void fake() { }";' in updated
    assert 'const char* raw_text = R"tag(void fake_raw() {})tag";' in updated
    assert "auto callback = [] { return 1; };" in updated
    assert "std::function<void()> callback_object{};" in updated
    assert "inline int real()" in updated


def test_handles_templates_operators_and_constructors_with_braced_initializers() -> None:
    source = """
struct Example {
    template <typename T>
    constexpr auto get(T value) const noexcept -> T { return value; }
    int operator()(int value) const { return value; }
    explicit operator bool() const { return true; }
};

struct Constructed {
    Constructed() : value{1} {}
    int value;
};
"""

    updated, count = add_inline_specifiers(source)

    assert count == TEMPLATE_FUNCTION_COUNT
    assert "constexpr inline auto get(" in updated
    assert "inline int operator()(" in updated
    assert "explicit inline operator bool()" in updated
    assert "inline Constructed()" in updated


def test_handles_requires_clauses_before_return_types() -> None:
    source = """
struct Example {
    template <typename T>
    requires std::derived_from<T, Example>
    T& get(T& value) { return value; }

    template <typename T>
    requires sizeof(T) > 0
    T* get_pointer(T* value) { return value; }
};
"""

    updated, count = add_inline_specifiers(source)

    assert count == CONSTRAINED_FUNCTION_COUNT
    assert "requires std::derived_from<T, Example>\n    inline T& get(" in updated
    assert "requires sizeof(T) > 0\n    inline T* get_pointer(" in updated


def test_does_not_insert_inline_into_constructor_initializers() -> None:
    source = """
struct Example {
    int first;
    int second;
    int third;
    Example() : first{1}, second{2}, third(3) {}
};
"""

    updated, count = add_inline_specifiers(source)

    assert count == CONSTRUCTOR_FUNCTION_COUNT
    assert "inline Example() : first{1}, second{2}, third(3) {}" in updated
    assert "inline ," not in updated


def test_places_inline_before_return_types_and_moves_misplaced_specifiers() -> None:
    source = """
struct Example {
    Example& inline operator=(Example const& other) { return *this; }
    friend constexpr bool inline operator==(Example const&, Example const&) { return true; }
    friend constexpr inline bool is_valid(Example const&) { return true; }
    auto inline value() -> Example& { return *this; }
};
"""

    updated, count = add_inline_specifiers(source)

    assert count == REPOSITIONED_FUNCTION_COUNT
    assert "inline Example& operator=" in updated
    assert "friend constexpr inline bool operator==" in updated
    assert "friend constexpr inline bool is_valid" in updated
    assert "inline auto value()" in updated


def test_is_idempotent() -> None:
    source = "struct Example { int value() const { return 1; } };"

    updated, first_count = add_inline_specifiers(source)
    unchanged, second_count = add_inline_specifiers(updated)

    assert first_count == 1
    assert second_count == 0
    assert unchanged == updated
