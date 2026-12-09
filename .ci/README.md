# Provider-neutral local CI commands

The canonical command is `cmake -P scripts/check.cmake`. It configures and
builds the C17 core, executes the complete required inventory, installs and
relocates the package, then builds and runs one independent consumer. It uses
fresh token-owned paths and does not download dependencies or fixtures.

## Executed support

See [`docs/qualification.md`](../docs/qualification.md) for the exact local
Apple Clang regular and ASan/UBSan results. Remote execution is not configured
or claimed.

## Candidate future jobs

Run the canonical check on isolated Linux GCC, Linux Clang and Windows MSVC
workers before adding those targets to the supported matrix. These commands are
examples for a future authorized runner; none has been executed here:

```sh
CC=gcc cmake -P scripts/check.cmake
CC=clang cmake -P scripts/check.cmake
cmake -P scripts/check.cmake
```

For Linux GCC/Clang, also run the instrumented route where the compiler and
runtime support both instruments:

```sh
cmake -DTWX_ENABLE_SANITIZERS=ON \
  -DTWX_CHECK_BUILD_PARENT="$RUNNER_TEMP/twx-check-sanitized" \
  -P scripts/check.cmake
```

On Windows, invoke CMake from a configured MSVC environment and use a fresh
temporary build parent when jobs may overlap:

```powershell
cmake -DTWX_CHECK_BUILD_PARENT="$env:TEMP\twx-check" -P scripts/check.cmake
```

The Windows ASan/UBSan route is not claimed by this project configuration.
Each future job must retain its actual CMake/CTest/compiler/generator versions,
artifact identity and test results. CMake 3.21, other hosts and remote CI remain
unavailable until those exact runs complete.
