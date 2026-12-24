import json
from pathlib import Path
from clang.cindex import CursorKind, Diagnostic, Index

#region Paths
# Resolve paths relative to this script, not the terminal's location.
PROJECT = Path(__file__).resolve().parents[2]
HEADER = PROJECT / "src/simulation/SimulationTypes.h"
INCLUDES = PROJECT / "Jenova/Packages/JenovaMSVCCompiler-14.38.33130/Include"
#endregion

#region Parse C++
# Match the project's C++ version and Microsoft compiler extensions.
translation = Index.create().parse(
    str(HEADER),
    args=[
        "-x", "c++",
        "-std=c++20",
        "-fms-extensions",
        "-fms-compatibility",
        "-fms-compatibility-version=19.38",
        "-Wno-pragma-once-outside-header",
        "-I" + str(PROJECT),
        "-isystem", str(INCLUDES),
    ],
)

for diagnostic in translation.diagnostics:
    print(diagnostic)

if any(d.severity >= Diagnostic.Error for d in translation.diagnostics):
    raise SystemExit("Parsing failed. Fix the errors above before continuing.")
#endregion

#region Discover WorldState
# A namespace can occur several times, so inspect every matching block.
worlds = [
    node
    for namespace in translation.cursor.get_children()
    if namespace.kind == CursorKind.NAMESPACE
    and namespace.spelling == "capitalist"
    for node in namespace.get_children()
    if node.kind == CursorKind.STRUCT_DECL
    and node.spelling == "WorldState"
    and node.is_definition()
]

if len(worlds) != 1:
    raise SystemExit("Expected exactly one capitalist::WorldState definition.")

for field in worlds[0].get_children():
    if field.kind == CursorKind.FIELD_DECL:
        print(f"{field.spelling}: {field.type.spelling}")
#endregion

#region Discover SoA Tables
def get_flags(node):
    return [
        child.spelling
        for child in node.get_children()
        if child.kind == CursorKind.ANNOTATE_ATTR
    ]


# All discovery steps will eventually add their results here.
tables = []

for member in worlds[0].get_children():
    if member.kind != CursorKind.FIELD_DECL:
        continue

    definition = member.type.get_declaration().get_definition()
    if definition is None:
        continue
    if "table:soa" not in get_flags(definition):
        continue

    table = {
        "key": member.spelling,
        "layout": "soa",
        "columns": [],
    }

    for field in definition.get_children():
        if field.kind != CursorKind.FIELD_DECL:
            continue

        for flag in get_flags(field):
            if not flag.startswith("column:"):
                continue

            parts = flag.split(";")
            column = {
                "key": parts[0].removeprefix("column:"),
                "source_member": field.spelling,
                "options": {},
            }

            for option in parts[1:]:
                name, separator, value = option.partition("=")
                if not separator:
                    raise SystemExit(f"Invalid column option: {option}")
                column["options"][name] = value

            table["columns"].append(column)

    tables.append(table)

print("\nCollected SoA descriptions:")
for table in tables:
    print(table)
#endregion

#region Discover Direct Record Collections
for member in worlds[0].get_children():
    if member.kind != CursorKind.FIELD_DECL:
        continue

    collection_type = member.type.get_canonical()
    declaration = collection_type.get_declaration()

    if declaration.spelling != "vector":
        continue
    if declaration.semantic_parent.spelling != "std":
        continue

    record_type = collection_type.get_template_argument_type(0)
    record = record_type.get_declaration().get_definition()

    if record is None:
        continue
    if record.semantic_parent.spelling == "std":
        continue

    table = {
        "key": member.spelling,
        "layout": "records",
        "source_member": member.spelling,
        "columns": [],
    }

    for field in record.get_children():
        if field.kind != CursorKind.FIELD_DECL:
            continue

        table["columns"].append({
            "key": field.spelling,
            "source_member": field.spelling,
            "options": {},
        })

    tables.append(table)

print("\nCollected tables so far:")
for table in tables:
    print(f"{table['key']}: {len(table['columns'])} columns")
#endregion

#region Discover Records Inside Stores
for member in worlds[0].get_children():
    if member.kind != CursorKind.FIELD_DECL:
        continue

    store = member.type.get_declaration().get_definition()
    if store is None:
        continue

    for field in store.get_children():
        if field.kind != CursorKind.FIELD_DECL:
            continue
        if "table:records" not in get_flags(field):
            continue

        collection_type = field.type.get_canonical()
        declaration = collection_type.get_declaration()

        if (
            declaration.spelling != "vector"
            or declaration.semantic_parent.spelling != "std"
        ):
            raise SystemExit(
                f"{member.spelling}.{field.spelling}: "
                "table:records requires a std::vector."
            )

        record_type = collection_type.get_template_argument_type(0)
        record = record_type.get_declaration().get_definition()

        if record is None:
            raise SystemExit(
                f"Cannot inspect {member.spelling}.{field.spelling}."
            )

        table = {
            "key": member.spelling,
            "layout": "records",
            "source_member": f"{member.spelling}.{field.spelling}",
            "columns": [],
        }

        for record_field in record.get_children():
            if record_field.kind != CursorKind.FIELD_DECL:
                continue

            table["columns"].append({
                "key": record_field.spelling,
                "source_member": record_field.spelling,
                "options": {},
            })

        tables.append(table)

print("\nAll collected tables:")
for table in tables:
    print(f"{table['key']}: {len(table['columns'])} columns")
#endregion

#region Generate Description Code
# Quote strings for the generated C++ source.
def cpp_string(value):
    return json.dumps(value, ensure_ascii=True)


lines = [
    "inline godot::Array get_table_descriptions()",
    "{",
    "    godot::Array descriptions;",
]

for table in tables:
    lines.extend([
        "    {",
        "        godot::Dictionary category;",
        f'        category["key"] = {cpp_string(table["key"])};',
        f'        category["title"] = {cpp_string(table["key"].replace("_", " ").title())};',
        "        godot::Array columns;",
    ])

    for column in table["columns"]:
        lines.extend([
            "        {",
            "            godot::Dictionary column;",
            f'            column["key"] = {cpp_string(column["key"])};',
            f'            column["title"] = {cpp_string(column["key"].replace("_", " ").upper())};',
            '            column["width"] = 120;',
        ])

        for option in ("unit", "type"):
            if option in column["options"]:
                value = cpp_string(column["options"][option])
                lines.append(f'            column["{option}"] = {value};')

        lines.extend([
            "            columns.append(column);",
            "        }",
        ])

    lines.extend([
        '        category["columns"] = columns;',
        "        descriptions.append(category);",
        "    }",
    ])

lines.extend([
    "    return descriptions;",
    "}",
])

description_code = "\n".join(lines)

print("\nGenerated C++ descriptions:\n")
print(description_code)
#endregion

#region Write Generated Descriptions
output_path = PROJECT / "src/ui/TableData.h"

begin_marker = "// BEGIN GENERATED TABLE DESCRIPTIONS"
end_marker = "// END GENERATED TABLE DESCRIPTIONS"

# Preserve the existing file's line endings.
with output_path.open("r", encoding="utf-8", newline="") as file:
    original = file.read()

if original.count(begin_marker) != 1 or original.count(end_marker) != 1:
    raise SystemExit("TableData.h must contain exactly one pair of markers.")

start = original.index(begin_marker) + len(begin_marker)
end = original.index(end_marker)

if end < start:
    raise SystemExit("The generated section markers are in the wrong order.")

newline = "\r\n" if "\r\n" in original else "\n"
generated = description_code.replace("\n", newline)

updated = (
    original[:start]
    + newline
    + generated
    + newline
    + original[end:]
)

if updated == original:
    print("\nTableData.h is already up to date.")
else:
    temporary = output_path.with_suffix(".h.tmp")

    with temporary.open("w", encoding="utf-8", newline="") as file:
        file.write(updated)

    temporary.replace(output_path)
    print("\nUpdated descriptions in TableData.h.")
#endregion