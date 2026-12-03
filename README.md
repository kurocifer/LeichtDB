# LeichtDB

A small relational database written in C++17, built for learning. It has a storage engine, a buffer pool, and a SQL front-end, and it runs queries end to end.

## What's inside

- **Storage:** disk manager and a background disk scheduler
- **Buffer pool:** ARC replacement policy and RAII page guards (read/write latches)
- **Tables:** slotted pages, a table heap, and a table iterator
- **Types and catalog:** `INT`, `BOOL`, `VARCHAR`, schemas, and a table catalog
- **Execution:** expressions and executors (sequential scan, filter, projection, insert, delete)
- **SQL:** a hand-written lexer, parser, and binder

## Build

Requires CMake 3.14+ and a C++17 compiler.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
```

## Run

```bash
./build/bin/leichtdb
```

Statements end with `;` and can span several lines. Type `quit` to exit.

```sql
CREATE TABLE users (id INT, name VARCHAR, active BOOL);
INSERT INTO users VALUES (1, 'alice', true), (2, 'bob', false);
SELECT * FROM users;
SELECT name FROM users WHERE id > 1 AND active = false;
DELETE FROM users WHERE id = 1;
```

Supported: `CREATE TABLE`, `INSERT ... VALUES`, `SELECT cols|* FROM t [WHERE ...]`, `DELETE FROM t [WHERE ...]`.
`WHERE` supports `= != <> < <= > >=`, `AND`, `OR`, parentheses, and int/string/bool literals.

## Tests

```bash
cd build && ctest
```

## Project layout

```
src/
├── buffer/      buffer pool manager, ARC replacer
├── storage/     disk manager, disk scheduler, page guards, table heap/page
├── include/     headers (catalog, execution, sql, type, ...)
└── main.cpp     SQL shell
test/            unit tests
```

## Acknowledgements

The structure is inspired by CMU's BusTub course project.