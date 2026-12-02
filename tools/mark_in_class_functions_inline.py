# SPDX-FileCopyrightText: Contributors to the Power Grid Model project <powergridmodel@lfenergy.org>
#
# SPDX-License-Identifier: MPL-2.0
"""Add explicit ``inline`` specifiers before return types in in-class definitions.

By default, the script processes the headers wrapped by the C++ modules. Pass
one or more C++ files or directories to process a different set of sources.
Use ``--dry-run`` to preview the number of changes without writing files.
Declaration-only prototypes are left unchanged; this targets definitions,
including functions declared ``= default`` or ``= delete``. Macro-generated
declarations are not expanded or modified. Existing misplaced ``inline``
specifiers are moved before the return type.
"""

from __future__ import annotations

import argparse
import re
from dataclasses import dataclass
from pathlib import Path

CPP_EXTENSIONS = {".h", ".hh", ".hpp", ".hxx", ".cc", ".cpp", ".cxx", ".cppm", ".ixx"}
DEFAULT_SOURCE_DIR = Path(__file__).resolve().parents[1] / "power_grid_model_c" / "power_grid_model" / "include"
RAW_STRING_PREFIX = re.compile(r'(?:u8|u|U|L)?R"')
CLASS_KEYWORDS = {"class", "struct", "union"}
ACCESS_SPECIFIERS = {"private", "protected", "public"}
FUNCTION_SPECIFIERS = {
    "constexpr",
    "consteval",
    "explicit",
    "extern",
    "friend",
    "inline",
    "static",
    "virtual",
}
CONSTRAINT_BINARY_OPERATORS = {"!", "%", "&", "*", "+", "-", "/", "<", "=", ">", "^", "|", "?", ":"}
NON_FUNCTION_IDENTIFIERS = {
    "alignas",
    "alignof",
    "auto",
    "bool",
    "break",
    "case",
    "catch",
    "char",
    "char8_t",
    "char16_t",
    "char32_t",
    "class",
    "concept",
    "const",
    "consteval",
    "constexpr",
    "constinit",
    "const_cast",
    "continue",
    "co_await",
    "co_return",
    "co_yield",
    "decltype",
    "default",
    "delete",
    "do",
    "double",
    "dynamic_cast",
    "else",
    "enum",
    "explicit",
    "export",
    "extern",
    "false",
    "float",
    "for",
    "friend",
    "goto",
    "if",
    "inline",
    "int",
    "long",
    "mutable",
    "namespace",
    "new",
    "noexcept",
    "nullptr",
    "operator",
    "private",
    "protected",
    "public",
    "register",
    "reinterpret_cast",
    "requires",
    "return",
    "short",
    "signed",
    "sizeof",
    "static",
    "static_assert",
    "static_cast",
    "struct",
    "switch",
    "template",
    "this",
    "thread_local",
    "throw",
    "true",
    "try",
    "typedef",
    "typeid",
    "typename",
    "union",
    "unsigned",
    "using",
    "virtual",
    "void",
    "volatile",
    "wchar_t",
    "while",
}


@dataclass(frozen=True)
class Token:
    text: str
    start: int
    end: int


@dataclass(frozen=True)
class FunctionDeclarator:
    name_index: int
    parameter_close: int
    is_operator: bool


@dataclass(frozen=True)
class InlineAction:
    insertion_index: int
    existing_inline_index: int | None


def _skip_preprocessor_directive(source: str, index: int) -> int:
    while True:
        newline = source.find("\n", index)
        if newline < 0:
            return len(source)
        line = source[index:newline].rstrip(" \t\r")
        if not line.endswith("\\"):
            return newline + 1
        index = newline + 1


def _skip_quoted_literal(source: str, index: int) -> int:
    quote = source[index]
    index += 1
    while index < len(source):
        if source[index] == "\\":
            index += 2
        elif source[index] == quote:
            return index + 1
        else:
            index += 1
    return index


def _skip_raw_string_literal(source: str, index: int, prefix_end: int) -> int:
    opening_paren = source.find("(", prefix_end, prefix_end + 17)
    if opening_paren < 0:
        return index + 1

    delimiter = source[prefix_end:opening_paren]
    closing = source.find(f'){delimiter}"', opening_paren + 1)
    return len(source) if closing < 0 else closing + len(delimiter) + 2


def tokenize_cpp(source: str) -> list[Token]:
    """Tokenize enough C++ syntax to locate class bodies and declarations."""
    tokens: list[Token] = []
    index = 0
    while index < len(source):
        character = source[index]
        if character.isspace():
            index += 1
            continue

        line_start = source.rfind("\n", 0, index) + 1
        if character == "#" and not source[line_start:index].strip():
            index = _skip_preprocessor_directive(source, index)
            continue

        if source.startswith("//", index):
            newline = source.find("\n", index)
            index = len(source) if newline < 0 else newline + 1
            continue
        if source.startswith("/*", index):
            end = source.find("*/", index + 2)
            index = len(source) if end < 0 else end + 2
            continue

        raw_prefix = RAW_STRING_PREFIX.match(source, index)
        if raw_prefix:
            index = _skip_raw_string_literal(source, index, raw_prefix.end())
            continue
        if character in {'"', "'"}:
            index = _skip_quoted_literal(source, index)
            continue

        if character == "_" or character.isalpha():
            end = index + 1
            while end < len(source) and (source[end] == "_" or source[end].isalnum()):
                end += 1
            tokens.append(Token(source[index:end], index, end))
            index = end
            continue

        tokens.append(Token(character, index, index + 1))
        index += 1

    return tokens


def _delimiter_pairs(tokens: list[Token]) -> dict[int, int]:
    opening_for = {")": "(", "]": "[", "}": "{"}
    stack: list[tuple[str, int]] = []
    pairs: dict[int, int] = {}
    for index, token in enumerate(tokens):
        if token.text in {"(", "[", "{"}:
            stack.append((token.text, index))
        elif token.text in opening_for and stack and stack[-1][0] == opening_for[token.text]:
            _, opening = stack.pop()
            pairs[opening] = index
            pairs[index] = opening
    return pairs


def _declaration_start(tokens: list[Token], pairs: dict[int, int], opening: int) -> int:
    index = opening - 1
    while index >= 0:
        text = tokens[index].text
        if text in {")", "]"} and index in pairs:
            index = pairs[index] - 1
            continue
        if text in {";", "{", "}"}:
            return index + 1
        index -= 1
    return 0


def _skip_attribute(tokens: list[Token], pairs: dict[int, int], index: int, end: int) -> int:
    if index + 1 < end and tokens[index].text == "[" and tokens[index + 1].text == "[":
        closing = pairs.get(index)
        if closing is not None and closing < end:
            return closing + 1
    return index


def _skip_template_id(tokens: list[Token], pairs: dict[int, int], index: int, end: int) -> int:
    if tokens[index].text != "<":
        return index
    depth = 0
    cursor = index
    while cursor < end:
        text = tokens[cursor].text
        if text in {"(", "["} and cursor in pairs and pairs[cursor] < end:
            cursor = pairs[cursor] + 1
            continue
        if text == "<":
            depth += 1
        elif text == ">":
            depth -= 1
            if depth == 0:
                return cursor + 1
        cursor += 1
    return index


def _skip_constraint_operand(
    tokens: list[Token], pairs: dict[int, int], index: int, end: int
) -> int | None:
    cursor = index
    while cursor < end and tokens[cursor].text in {"!", "~", "+", "-"}:
        cursor += 1
    if cursor >= end:
        return None

    text = tokens[cursor].text
    if text == "requires":
        cursor += 1
        if cursor < end and tokens[cursor].text == "(" and cursor in pairs:
            cursor = pairs[cursor] + 1
        if cursor < end and tokens[cursor].text == "{" and cursor in pairs:
            cursor = pairs[cursor] + 1
        return cursor
    if text in {"(", "["} and cursor in pairs:
        return pairs[cursor] + 1

    if text and (text[0].isalpha() or text[0] == "_"):
        cursor += 1
        while cursor < end:
            text = tokens[cursor].text
            if (
                text == ":"
                and cursor + 2 < end
                and tokens[cursor + 1].text == ":"
                and tokens[cursor + 2].text
                and (tokens[cursor + 2].text[0].isalpha() or tokens[cursor + 2].text[0] == "_")
            ):
                cursor += 3
                continue
            if text == "<":
                next_cursor = _skip_template_id(tokens, pairs, cursor, end)
                if next_cursor != cursor:
                    cursor = next_cursor
                    continue
            if text in {"(", "["} and cursor in pairs and pairs[cursor] < end:
                cursor = pairs[cursor] + 1
                continue
            break
        return cursor

    return cursor + 1


def _skip_requires_clause(
    tokens: list[Token], pairs: dict[int, int], index: int, end: int
) -> int | None:
    if tokens[index].text != "requires":
        return index

    cursor = index + 1
    while cursor < end:
        next_cursor = _skip_constraint_operand(tokens, pairs, cursor, end)
        if next_cursor is None or next_cursor <= cursor:
            return None
        cursor = next_cursor
        if cursor >= end:
            return cursor

        text = tokens[cursor].text
        if text in {"&", "|"} and cursor + 1 < end and tokens[cursor + 1].text == text:
            cursor += 2
            continue
        if text in {"and", "or"}:
            cursor += 1
            continue
        if text in CONSTRAINT_BINARY_OPERATORS:
            cursor += 1
            if cursor < end and tokens[cursor].text in {"=", "&", "|"}:
                cursor += 1
            continue
        return cursor
    return cursor


def _skip_template_declaration(
    tokens: list[Token], pairs: dict[int, int], index: int, end: int
) -> int | None:
    if index + 1 >= end:
        return None
    next_cursor = _skip_template_id(tokens, pairs, index + 1, end)
    return None if next_cursor == index + 1 else next_cursor


def _skip_function_specifier(
    tokens: list[Token], pairs: dict[int, int], index: int, end: int
) -> int | None:
    cursor = index + 1
    if tokens[index].text == "explicit" and cursor < end and tokens[cursor].text == "(":
        closing = pairs.get(cursor)
        return None if closing is None or closing >= end else closing + 1
    return cursor


def _is_declaration_start_token(text: str) -> bool:
    return text in {":", "~"} or text[0].isalpha() or text[0] == "_"


def _function_prefix_index(
    tokens: list[Token], pairs: dict[int, int], start: int, end: int
) -> int | None:
    cursor = start
    while (
        cursor + 1 < end
        and tokens[cursor].text in ACCESS_SPECIFIERS
        and tokens[cursor + 1].text == ":"
    ):
        cursor += 2

    while cursor < end:
        next_cursor = _skip_attribute(tokens, pairs, cursor, end)
        if next_cursor != cursor:
            cursor = next_cursor
            continue

        text = tokens[cursor].text
        if text == "template":
            next_cursor = _skip_template_declaration(tokens, pairs, cursor, end)
        elif text == "requires":
            next_cursor = _skip_requires_clause(tokens, pairs, cursor, end)
        elif text in FUNCTION_SPECIFIERS:
            next_cursor = _skip_function_specifier(tokens, pairs, cursor, end)
        else:
            break
        if next_cursor is None or next_cursor <= cursor:
            return None
        cursor = next_cursor

    if cursor > end or not _is_declaration_start_token(tokens[cursor].text):
        return None
    return cursor


def _function_inline_action(
    tokens: list[Token],
    pairs: dict[int, int],
    start: int,
    declarator: FunctionDeclarator,
) -> InlineAction | None:
    insertion_index = _function_prefix_index(tokens, pairs, start, declarator.name_index)
    if insertion_index is None:
        return None
    existing_inline_index = next(
        (index for index in range(start, declarator.name_index) if tokens[index].text == "inline"),
        None,
    )
    if existing_inline_index is not None and existing_inline_index < insertion_index:
        return None
    return InlineAction(insertion_index, existing_inline_index)


def _class_keyword_index(tokens: list[Token], start: int, opening: int) -> int | None:
    class_index = -1
    for index in range(start, opening):
        if tokens[index].text in CLASS_KEYWORDS:
            if tokens[index].text == "class" and index > start and tokens[index - 1].text == "enum":
                continue
            class_index = index
    return None if class_index < 0 else class_index


def _skip_leading_class_attributes(tokens: list[Token], pairs: dict[int, int], index: int, end: int) -> int:
    cursor = index
    while cursor < end:
        next_cursor = _skip_attribute(tokens, pairs, cursor, end)
        if next_cursor != cursor:
            cursor = next_cursor
            continue
        break
    return cursor


def _is_class_header(tokens: list[Token], pairs: dict[int, int], class_index: int, opening: int) -> bool:
    cursor = _skip_leading_class_attributes(tokens, pairs, class_index + 1, opening)
    if cursor == opening:
        return True
    if not tokens[cursor].text or not (tokens[cursor].text[0].isalpha() or tokens[cursor].text[0] == "_"):
        return False

    cursor += 1
    while cursor < opening:
        text = tokens[cursor].text
        if text == ":":
            return True
        if text == "final":
            cursor += 1
            continue
        next_cursor = _skip_attribute(tokens, pairs, cursor, opening)
        if next_cursor != cursor:
            cursor = next_cursor
            continue
        if text == "<":
            next_cursor = _skip_template_id(tokens, pairs, cursor, opening)
            if next_cursor == cursor:
                return False
            cursor = next_cursor
            continue
        return False
    return True


def _is_class_body(tokens: list[Token], pairs: dict[int, int], start: int, opening: int) -> bool:
    class_index = _class_keyword_index(tokens, start, opening)
    return class_index is not None and _is_class_header(tokens, pairs, class_index, opening)


def _class_bodies(tokens: list[Token], pairs: dict[int, int]) -> list[tuple[int, int]]:
    bodies = []
    for opening, token in enumerate(tokens):
        if token.text != "{" or opening not in pairs:
            continue
        start = _declaration_start(tokens, pairs, opening)
        if _is_class_body(tokens, pairs, start, opening):
            bodies.append((opening, pairs[opening]))
    return bodies


def _template_open(tokens: list[Token], index: int, start: int, end: int, pairs: dict[int, int]) -> bool:
    previous = tokens[index - 1].text if index > start else ""
    following = tokens[index + 1].text if index + 1 < end else ""
    if previous == "operator" or following in {"", "=", "<"}:
        return False
    if not (previous and (previous[0].isalpha() or previous[0] == "_" or previous in {">", "]"})):
        return False
    return _skip_template_id(tokens, pairs, index, end) != index


def _top_level_operator(tokens: list[Token], pairs: dict[int, int], start: int, end: int) -> int | None:
    index = start
    angle_depth = 0
    operator_index = None
    while index < end:
        text = tokens[index].text
        if text in {"(", "["} and index in pairs:
            index = pairs[index] + 1
            continue
        if text == "<" and _template_open(tokens, index, start, end, pairs):
            angle_depth += 1
        elif text == ">" and angle_depth:
            angle_depth -= 1
        elif text == "operator" and angle_depth == 0:
            operator_index = index
        index += 1
    return operator_index


def _is_assignment_operator(tokens: list[Token], index: int, start: int) -> bool:
    previous = tokens[index - 1].text if index > start else ""
    following = tokens[index + 1].text if index + 1 < len(tokens) else ""
    return previous not in {"=", "!", "<", ">"} and following not in {"=", ">"}


def _function_declarator(tokens: list[Token], pairs: dict[int, int], start: int, end: int) -> FunctionDeclarator | None:
    index = start
    angle_depth = 0
    assignment_before = False
    while index < end:
        text = tokens[index].text
        if text in {"(", "["} and index in pairs and pairs[index] < end:
            closing = pairs[index]
            if text == "(" and angle_depth == 0:
                operator_index = _top_level_operator(tokens, pairs, start, index)
                previous_index = index - 1
                previous = tokens[previous_index].text if previous_index >= start else ""
                is_operator = operator_index is not None
                if is_operator:
                    name_index = operator_index
                elif (
                    previous
                    and (previous[0].isalpha() or previous[0] == "_")
                    and previous not in NON_FUNCTION_IDENTIFIERS
                ):
                    name_index = (
                        previous_index - 1
                        if previous_index > start and tokens[previous_index - 1].text == "~"
                        else previous_index
                    )
                else:
                    name_index = None

                if name_index is not None and (is_operator or not assignment_before):
                    return FunctionDeclarator(name_index, closing, is_operator)
            index = closing + 1
            continue

        if text == "<" and _template_open(tokens, index, start, end, pairs):
            angle_depth += 1
        elif text == ">" and angle_depth:
            angle_depth -= 1
        elif text == "=" and angle_depth == 0 and _is_assignment_operator(tokens, index, start):
            assignment_before = True
        index += 1
    return None


def _is_defaulted_or_deleted(tokens: list[Token], declarator: FunctionDeclarator, end: int) -> bool:
    for index in range(declarator.parameter_close + 1, end - 1):
        if tokens[index].text == "=" and tokens[index + 1].text in {"default", "delete"}:
            return True
    return False


def _member_function_inline_actions(
    tokens: list[Token], pairs: dict[int, int], body: tuple[int, int]
) -> list[InlineAction]:
    opening, closing = body
    actions = []
    member_start = opening + 1
    index = member_start
    while index < closing:
        text = tokens[index].text
        if text in {"(", "["} and index in pairs and pairs[index] < closing:
            index = pairs[index] + 1
            continue
        if text == "{":
            declarator = _function_declarator(tokens, pairs, member_start, index)
            if declarator:
                action = _function_inline_action(tokens, pairs, member_start, declarator)
                if action:
                    actions.append(action)
            nested_closing = pairs.get(index)
            if nested_closing is None or nested_closing >= closing:
                break
            member_start = nested_closing + 1
            index = nested_closing + 1
            continue
        if text == ";":
            declarator = _function_declarator(tokens, pairs, member_start, index)
            if declarator and _is_defaulted_or_deleted(tokens, declarator, index):
                action = _function_inline_action(tokens, pairs, member_start, declarator)
                if action:
                    actions.append(action)
            member_start = index + 1
        index += 1
    return actions


def add_inline_specifiers(source: str) -> tuple[str, int]:
    """Return source with explicit ``inline`` on in-class function definitions."""
    tokens = tokenize_cpp(source)
    pairs = _delimiter_pairs(tokens)
    actions = [
        action
        for body in _class_bodies(tokens, pairs)
        for action in _member_function_inline_actions(tokens, pairs, body)
    ]

    updated = source
    edits = []
    for action in actions:
        insertion_offset = tokens[action.insertion_index].start
        edits.append((insertion_offset, insertion_offset, "inline "))
        if action.existing_inline_index is not None:
            inline_token = tokens[action.existing_inline_index]
            removal_end = inline_token.end
            while removal_end < len(source) and source[removal_end] in " \t":
                removal_end += 1
            edits.append((inline_token.start, removal_end, ""))

    for start, end, replacement in sorted(edits, key=lambda edit: edit[0], reverse=True):
        updated = f"{updated[:start]}{replacement}{updated[end:]}"
    return updated, len(actions)


def _cpp_files(paths: list[Path]) -> list[Path]:
    files = set()
    for path in paths:
        if not path.exists():
            raise SystemExit(f"Input path does not exist: {path}")
        if path.is_file():
            if path.suffix.lower() not in CPP_EXTENSIONS:
                raise SystemExit(f"Not a supported C++ source file: {path}")
            files.add(path.resolve())
        else:
            files.update(
                candidate.resolve()
                for candidate in path.rglob("*")
                if candidate.is_file() and candidate.suffix.lower() in CPP_EXTENSIONS
            )
    return sorted(files)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--dry-run",
        action="store_true",
        help="report changes without writing files",
    )
    parser.add_argument(
        "paths",
        nargs="*",
        type=Path,
        help=f"C++ files or directories (default: {DEFAULT_SOURCE_DIR})",
    )
    args = parser.parse_args()
    files = _cpp_files(args.paths or [DEFAULT_SOURCE_DIR])
    if not files:
        raise SystemExit("No supported C++ source files found.")

    changed_files = 0
    changed_functions = 0
    for path in files:
        source = path.read_bytes().decode("utf-8")
        updated, count = add_inline_specifiers(source)
        if not count:
            continue
        changed_files += 1
        changed_functions += count
        if not args.dry_run:
            path.write_bytes(updated.encode("utf-8"))
        print(f"{'Would mark' if args.dry_run else 'Marked'} {count} function(s): {path}")

    action = "Would mark" if args.dry_run else "Marked"
    if changed_functions:
        print(f"{action} {changed_functions} in-class function definition(s) in {changed_files} file(s).")
    else:
        print("No in-class function definitions needed inline.")


if __name__ == "__main__":
    main()
