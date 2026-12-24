# Backend Data Browser

## Purpose

The table should discover backend collections and fields without us
manually maintaining category and column lists in the UI.

The backend keeps its existing C++ storage. The UI receives Godot
arrays and dictionaries describing categories, columns, and rows.

## Current Checkpoint

Automatic discovery and generated descriptions are working.

The table displays these discovered categories:
- Entities: 5 columns
- Regions: 18 columns
- Maps: 1 column
- Deposits: 10 columns
- Transactions: 9 columns

Row readers are still handwritten and incomplete. Some new columns
are blank because existing readers do not provide their values.
Maps and Deposits do not yet have connected row readers.

## Files And Responsibilities

SimulationTypes.h
Defines the backend structures, WorldState, and discovery annotations.
It describes storage; it does not contain the running world's values.

Table_cat_n_columns.py
Uses Python and libclang to inspect the C++ declarations.
Starts from WorldState, discovers supported collections and fields,
and generates the get_table_descriptions() C++ function.

Table_cat_n_columns.bat
Runs the Python script using the repository's .venv-codegen environment.
Lives beside the Python script and keeps the console output visible.

TableData.h
Contains the generated descriptions inside explicit BEGIN/END markers.
Also contains the existing handwritten build_entity_rows() function.
Python currently replaces only the marked description section.

session_main.cpp
Connects GDScript to the compiled C++ adapter.
get_table_catalog() returns the generated descriptions.
refresh_table_data() still uses handwritten category branches for rows.
Its old set_columns call was removed so it cannot override descriptions.

Table.gd
Stays attached to the table's UI node, beside Table.tscn.
Requests the catalog and builds the category dropdown and columns.
Requests rows, then filters, sorts, formats, and displays them.
Also handles window movement, resizing, closing, and X/Y popups.
The existing region-preview action remains category-specific.

RegionTableData.h
Contains the existing handwritten region row conversion.

## What Gets Discovered

WorldState is the starting point, not every standalone C++ struct.

For example, defining Building describes a type. Adding a buildings
collection to WorldState makes it reachable for discovery, provided
its storage arrangement is supported by the generator.

Discovery currently handles:
- Annotated SoA stores directly inside WorldState.
- Direct vectors of ordinary records, such as Regions and Maps.
- Store members marked table:records, such as Deposits and Transactions.

This is not yet a fully recursive browser. Shared-pointer wrappers,
nested collections, and arbitrary storage arrangements need more work.
Banks still need annotations; Planets need shared-pointer handling.

## SoA And Ordinary Records

SoA means Structure of Arrays: separate vectors hold separate fields.
For Entities, ids[i], balances_cents[i], and active[i] form one row.

Ordinary record collections store complete objects in a vector.
Each RegionData or TransactionOrder object already represents a row.

Both arrangements can produce the same dictionary-based UI interface.
The game does not need to change its storage layout for the table.

## Annotation Meaning

TABLE_META is our own annotation macro, not a built-in Godot feature.
Clang exposes its text to Python. In the MSVC build it expands to nothing.

table:soa
Marks a store whose annotated vectors form rows using a shared index.
Unmarked vectors in that store are not selected as table columns.

column:balance_cents;unit=cents
Exposes a field under the key balance_cents and records its unit.
The source C++ member can have a different name, such as balances_cents.

column:active;type=bool
Describes a byte-backed field as a boolean for the UI.
It does not change the backend vector's C++ type.

table:records
Marks the vector containing a store's actual records.
For example, DepositStore.items and TransactionStore.orders.
The category name comes from the WorldState member, not items or orders.

Currently, ordinary record fields are collected automatically.
Their types and additional annotations are not yet comprehensively
translated into display metadata.

## Build Time Versus Runtime

When the BAT runs:
1. Python parses the declarations using libclang and MSVC headers.
2. It collects descriptions in its tables list.
3. It generates C++ description code.
4. It updates the marked section of TableData.h.

When Godot builds:
The generated C++ becomes part of the compiled backend.

During gameplay:
Table.gd calls the session, which calls the compiled adapter.
Descriptions specify categories and columns.
Row readers create dictionaries from current simulation values.

GDScript never opens or interprets TableData.h as a text file.
Rows are runtime snapshots, not values baked into the generated header.
Changing a UI dictionary does not change backend storage.

## Everyday Workflow

After changing supported backend structures or annotations:
1. Save the source files.
2. Double-click Table_cat_n_columns.bat.
3. Check the console for successful generation.
4. Build in Godot.
5. Run the game and open a new table window.

Gameplay balance changes or newly created records do not require
regeneration. Refreshing requests their current values from the readers.

Do not manually edit the generated description section.
The next BAT run replaces it. The writer preserves surrounding code
and uses a temporary file before replacing the header.
Successful generation does not guarantee compilation; still build.

The generator uses libclang 18.1.1 in .venv-codegen.
Its include path currently names the bundled MSVC package explicitly.
That path may need updating if the compiler package changes.

## Save Games

JSON is intended for save-game snapshots written when saving.
The table does not need to write and reread JSON to fetch live values.

Saving and inspection have different requirements. Generated table
descriptions are not a complete save format or loading implementation.
Persistence remains separate and is not completed by this work.

## Unfinished Work And Design Decisions

Generated row readers are not implemented yet.
Existing readers expose only subsets of the discovered fields.
Some existing region values are summaries rather than raw fields.

Record identity, references, inactive storage, and nested values need
explicit handling before generalized readers are dependable.
Large collections should eventually be fetched on demand or in pages.
The current table copies rows and rebuilds Tree items on refresh;
we have not implemented virtualization.

Automatic discovery currently produces too many visible columns.
Discovery tells us what exists, not what makes a useful default view.

We discussed separating:
- Fields available for inspection.
- Columns visible by default.
- Nested or technical data opened in a details view.

No final visibility policy has been chosen. We should decide whether
this is a player-facing table, a developer browser, or supports both,
before hiding fields or adding more UI.

We also discussed keeping presentation settings outside raw backend
definitions while keeping necessary structural/semantic annotations
near the data. That boundary remains open for refinement.