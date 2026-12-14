# Vendored libretro API header

`libretro.h` in this directory is vendored verbatim from the upstream
`libretro/libretro-common` project. It is a compiled ABI input, so it is pinned
by both commit and content digest and the build refuses a drifted copy.

## Source

- Repository: https://github.com/libretro/libretro-common
- Path: `include/libretro.h`
- Commit: `ae22debd425c33fe355ac2e51d9a140d7e8b3fa6`
- Raw URL: https://raw.githubusercontent.com/libretro/libretro-common/ae22debd425c33fe355ac2e51d9a140d7e8b3fa6/include/libretro.h
- SHA-256: `469b0fbe2919ca9f5372b48a94ff8af51f70ee00c364798ec70670ecf6b7f9da`
- API version: `RETRO_API_VERSION` 1

## License

The header is distributed under the MIT license. Its copyright notice and
license text are retained verbatim inside `libretro.h`; the file must not be
reformatted or edited. The project's `NOTICE` attribution for this vendored
header is added with the public release record in plan 30-05.

## Update procedure

1. Fetch the raw file from a public commit of `libretro/libretro-common`.
2. Compute its SHA-256 and record the new commit, URL and digest here.
3. Replace `libretro.h` with the fetched bytes and update the digest expected
   by `hosts/libretro/CMakeLists.txt`.
4. Confirm `RETRO_API_VERSION`, the export set and the environment values the
   adapter uses are unchanged, or adjust the adapter deliberately.
5. Re-run `scripts/check-libretro.sh` on the Linux x86_64 lane.

The build verifies the digest with `file(SHA256 ...)` and fails configure with a
`LIBRETRO_HEADER_DIGEST` error when it does not match. This file records only
public provenance: no local staging path, personal path or workspace locator
belongs in it.
