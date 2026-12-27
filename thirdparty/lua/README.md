# Lua 5.5.1 for mod scripts

These are the files of [Lua 5.5.1](https://github.com/lua/lua/tree/v5.5.1) that a script
needs, without the libraries for files, the system, coroutines, UTF-8, debugging and loading
modules. The library is compiled as C++, so an error unwinds through engine code as an
exception.

A network game runs every script on every machine and goes out of sync when two of them give
different results. The changes below remove the parts of Lua that can differ.

`opentslua.h`, which Lua includes through `LUA_USER_H`, sets:

- a fixed hash seed, so that table order is the same in every run;
- a fixed pivot for `table.sort` on large arrays;
- text comparison by byte value instead of by locale, and `.` as the decimal point;
- musl's `pow` for the `^` operator.

Six places in the sources are changed under `#if defined(OPENTS_LUA)`:

| File | Change |
| --- | --- |
| `lvm.c` | An object, table or function used as a new table key raises an error |
| `lgc.c` | `__mode` is ignored, so no table is weak |
| `lstring.c` | A string longer than `OPENTS_LUA_MAXSTRING` bytes raises an error |
| `lobject.c` | A NaN always prints as `nan` |
| `lauxlib.c` | `tostring` gives the type of a table or function without its address |
| `lstrlib.c` | `string.format` has no `%p` |

To update, copy the same files from the new release, apply these changes again, and run
`tests/script`. A result that moves there also moves every running match, so raise
`GameVersionSerial` in the same commit.
