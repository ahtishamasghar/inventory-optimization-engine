# StockRoom — Inventory Optimization Engine

StockRoom is a C++17 inventory API built with Crow. It keeps the required
custom hash table, BST, min heap, and merge sort in memory, while SQLite is the
authoritative persistent store.

## Prerequisites

- CMake 3.16 or newer
- A C++17 compiler
- SQLite development files

On Debian/Kali-based systems:

```bash
sudo apt install cmake g++ libsqlite3-dev
```

## Build and run

```bash
cmake -S backend -B backend/build
cmake --build backend/build
./backend/build/inventory_server
```

The server listens on `127.0.0.1:8080`. Existing API routes and JSON payloads
remain unchanged.

## Database and startup

By default, the database is stored at `backend/data/stockroom.db`. Its
directory is created automatically, and SQLite is configured with foreign-key
enforcement and a busy timeout.

The path can be changed without recompiling:

```bash
STOCKROOM_DB_PATH=/path/to/stockroom.db ./backend/build/inventory_server
```

On startup, StockRoom:

1. Opens SQLite and applies pending versioned schema migrations.
2. Imports `backend/storage/products.json` once, if it has not already done
   so.
3. Rebuilds the custom in-memory DSA engine from SQLite.
4. Starts the Crow HTTP server.

Set `STOCKROOM_LEGACY_JSON_PATH` to use a different legacy JSON source.

The JSON importer validates every record, preserves IDs and fields, uses one
SQLite transaction, and records completion in the database. It never changes
or deletes the original JSON file. If SQLite already has products before an
uncompleted import, it stops rather than merging or overwriting data.

Prices are still sent through the API as normal decimal values (for example,
`12.34`). SQLite stores them as integer minor units (`1234`). Requests with
more precision than minor units can represent are rejected instead of being
silently rounded.

## Backup

Stop the server before copying a database file, or use SQLite's backup tools.
If WAL mode is enabled in a future configuration, preserve the matching
`.db-wal` and `.db-shm` files during a live backup. The generated database
files are intentionally ignored by Git; schema migration source files are not.

## Tests

```bash
cmake -S backend -B backend/build
cmake --build backend/build
ctest --test-dir backend/build --output-on-failure
```

The test suite includes the original DSA/storage checks plus isolated SQLite,
repository, transaction, JSON migration, persistence, and DSA reconstruction
tests.
