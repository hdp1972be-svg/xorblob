# xorblob

A small, portable static C utility (unix/win) that converts a file into a same-size XOR 
blob using the file's final byte as the one-byte XOR key.

## Format

For original bytes `P0 ... P(n-2) K`, the blob is:

`K, P0 XOR K, P1 XOR K, ... P(n-2) XOR K`

The key is stored as the first byte. Decoding reverses the XOR and appends the
key as the original final byte. The encoded file is exactly the same size as
the input. Empty input files are rejected.

## Usage

```sh
./xorblob encode archive.somefile otherfile.xorred
./xorblob decode otherfile.xorred recovered.somefile
cmp archive.somefile recovered.somefile
```

The input and output should be different files. Do not use the same path for
both; output is opened for writing and would truncate the input.

## Build on Linux

Native:

```sh
cc -O2 -Wall -Wextra -std=c11 xorblob.c -o xorblob
```

Static Linux binary (musl):

```sh
musl-gcc -O2 -static -s -Wall -Wextra -std=c11 xorblob.c -o xorblob
```

## Cross-compilation from Linux

Windows x86-64 (MinGW-w64):

```sh
x86_64-w64-mingw32-gcc -O2 -static -s -Wall -Wextra -std=c11 xorblob.c -o xorblob.exe
```

macOS: use an Apple-targeting cross toolchain such as osxcross, together with
the appropriate macOS SDK. A normal Linux GCC/Clang installation cannot by
itself produce a working macOS binary. macOS binaries are generally not
fully statically linked against the system runtime; build a normal macOS
executable with the required system libraries.
