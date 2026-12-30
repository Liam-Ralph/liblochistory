# liblochistory
### Released December 2026
### Version 1.1.0
### Updated December 2026

<br>

## Description

A library for calculating a repository's lines of code using libgit2.

<br>

## Building

Requires libgit2, which can be built using `build-libgit2.sh`.

Also requires pkgconf, libssl, and zlib.

## Testing

Run `dev/test.cpp`:
```
g++ -Isrc -Ilibgit2/build/include dev/test.cpp \
-Lbuild -llochistory -Llibgit2/build -lgit2 -lz -lssl -lcrypto -o test
```
