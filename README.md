# BlakHole (.bh) archiver — C89 reconstruction

This directory contains a clean-room C89 reconstruction of the BlakHole
archive compressor and extractor used by ZipTV's `ztvBlakHole` / `ztvUnBH`
components in the original `ARCCOMP.EXE` and `ARCEXT.EXE`.

## Files

- `src/bh.h`, `src/bh_util.c` — BH/CRC32/PKZIP-crypto helpers and a
  self-contained raw DEFLATE encoder/decoder.
- `src/arccomp.c` — archive creator/updater/mover (`arccomp.exe`).
- `src/arcext.c` — archive extractor/lister/tester (`arcext.exe`).
- `Makefile` — MinGW/MSYS build.
- `build_msvc6.bat` — Visual C++ 6 build (uses `VCVARS32.BAT`).

## Building

MinGW (put `C:\msys64\mingw64\bin` on `PATH`):

```bat
mingw32-make
```

MSVC6:

```bat
build_msvc6.bat
```

Both produce `arccomp.exe` and `arcext.exe` in the repository root.

## BH format

A `.bh` archive is a sequence of file records with no central directory:

| Offset | Size | Meaning |
|-------:|-----:|---------|
| 0 | 4 | magic `42 48 05 07` (`BH`, version 5/7) |
| 4 | 2 | little-endian total header+name length (`37 + name_len`) |
| 6 | 2 | header size (`37`) |
| 8 | 1 | reserved (0) |
| 9 | 1 | flags: bit0 encrypted; bits1/2 deflate mode (`2` maximal / `4` normal) |
| 10 | 1 | method: `0` stored, `8` raw DEFLATE |
| 11 | 2 | DOS time |
| 13 | 2 | DOS date |
| 15 | 4 | packed size (includes 12-byte encryption header when encrypted) |
| 19 | 4 | unpacked size |
| 23 | 4 | CRC-32 |
| 27 | 2 | DOS file attributes (normally `0x20`) |
| 29 | 2 | reserved |
| 31 | 2 | reserved |
| 33 | 2 | file name length |
| 35 | 2 | reserved (extra field size) |
| 37 | name_len | file name bytes (not NUL terminated, `/` separators) |
| ... | 12 | optional traditional PKZIP encryption header (when encrypted) |
| ... | packed size − 12 (if encrypted) | raw DEFLATE stream or stored bytes |

Encrypted entries use the standard PKZIP traditional stream cipher with
keys `0x12345678`, `0x23456789`, `0x34567890`. The 12-byte encryption header
contains 10 random bytes followed by CRC-32 bytes 2 and 3 (both encrypted).
The compressed/stored payload is encrypted with the same continuing key
state.

## Usage

Compressor (compatible options with original `ARCCOMP`):

```text
arccomp [-a|-u|-m] [-r] [-p|-P] [-c0|-c1|-c2] [-s<password>] [-o] archive.bh files...
```

- `-a` add/replace (default), `-u` update only newer/missing entries,
  `-m` move (delete source after adding)
- `-r` recurse subdirectories
- `-p` store relative paths, `-P` store absolute paths without drive
- `-c0` store, `-c1` normal DEFLATE, `-c2` maximal DEFLATE (default)
- `-s<password>` encrypt with password
- `-o` use current system date/time for entries

Extractor (compatible options with original `ARCEXT`):

```text
arcext [-e|-v|-t] [-o] [-f|-u] [-r] [-d] [-p outputpath] archive.bh [filters...]
```

- `-e` extract (default), `-v` list, `-t` test CRC
- `-o` overwrite without prompting, `-f` freshen existing newer files,
  `-u` extract only newer/missing files
- `-r` rename colliding output files (`name-1.ext`, ...)
- `-d` restore stored directory structure
- `-p dir` extraction output directory
- filters are DOS-style wildcards such as `*.txt`

Archives produced by the reconstruction are accepted by the original
`ARCEXT.EXE`, and the reconstruction reads original archives (stored,
DEFLATE level 1/2, and password-protected).
