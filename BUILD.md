# Rebuild from source

This repository retains the exact accepted Direct Link 1.1 application source and tests without DSP edits, together with the original scripts. The pinned build was independently repeated on Ubuntu 24.04 x86-64 under WSL.

Prerequisites: Python 3 with venv and pip; GNU bash; GCC 13 or a compatible C++20 compiler for host tests. The Windows cross-build uses Zig 0.14.1 via the verified Linux x86-64 Python wheel. No project-specific paid/cloud service is required.

```bash
python3 -m venv .venv
source .venv/bin/activate
python -m pip install --require-hashes --no-deps -r requirements-build-linux-x86_64.txt
python -m ziglang version
bash build.sh      # both native Windows x64 executables
bash build.sh 303  # DEEP 303 only
bash build.sh 909  # IMPACT 909 only
bash test.sh        # original independent C++ host checks
```

Expected compiler version: 0.14.1. The original script writes `Deep-303-Link-1.1.exe` and `Impact-909-Link-1.1.exe` at repository root. It cross-compiles x86_64-windows-gnu C++20 (-O2 -g0) and links the standard Windows SDK APIs. To run the additional 909 independent numerical checks with GCC:

```bash
g++ -std=c++20 -O2 -Isrc tests/impact909_independent_checks.cpp src/voices/*.cpp -o /tmp/impact909-checks
/tmp/impact909-checks
```

The additional harness was independently compiled and run under MSVC 14.44/C++20; see test evidence for the actual observed result. The unmodified paired GNU/Linux original suite was rerun with GCC 13.3.0.

## Reproducibility
The independently repeated pinned Zig build yields same-size executables. Comparing original and rebuilt files shows exactly 20 byte differences apiece, restricted to the COFF hash timestamp and CodeView identifier in `.buildid`. All remaining bytes are equal and the six other sections are byte-identical: `.text`, `.rdata`, `.data`, `.pdata`, `.tls`, and `.reloc`. This establishes strong code/data identity, not identical whole-file checksums. The release archives use the original accepted binaries. See SOURCE-PROVENANCE.json and checksums. Do not rewrite the original binaries to force identity.
