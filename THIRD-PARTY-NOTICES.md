# Third-party notices — DEEP 303 / IMPACT 909 Direct Link 1.1

The original common application sources are licensed by OrbitSuite, Inc. under MIT. Third-party code retains its own terms; this license does not relicense external components.

## Build/runtime components

The application sources include the C++20 standard-library headers and the Microsoft Windows API headers provided by the build toolchain. No external audio, DSP, GUI framework, sample pack, artwork library, non-system DLL, or online service is bundled by the application source tree. Voices are generated algorithmically; WAV export is generated from instrument state. No music recordings are distributed.

The original Windows x64 release build uses the Zig 0.14.1 C/C++ toolchain targeting x86_64-windows-gnu, with its compiler/runtime and MinGW-w64 Windows target libraries. Runtime linkage includes LLVM libc++/libc++abi and related compiler support as selected by the toolchain. Exact license files copied from the pinned toolchain are in the `third_party/` directory:

- `Zig-LICENSE.txt` — MIT (Zig contributors); Zig toolchain and Zig-authored compiler support.
- `libcxx-LICENSE.txt`, `libcxxabi-LICENSE.txt`, and `libunwind-LICENSE.txt` — distributed LLVM license texts, containing Apache 2.0 with LLVM exceptions and historical notices.
- `mingw-w64-COPYING.txt` — bundled MinGW-w64 Zope Public License 2.1 and notices for specifically marked alternative-license files. See the supplemental MinGW runtime notices for the conservative per-source attribution assessment.

Exact build dependency: Python distribution `ziglang==0.14.1`, Linux x86-64 wheel SHA-256 `6eb9d4d759b292c83810dbee2e9e8e3fbfbf01d864e6e9811bae711fd74e1c2f` (as published by PyPI). The toolchain is a build prerequisite, not shipped as part of the source/binary archives. Upstream source and license references:

- https://pypi.org/project/ziglang/0.14.1/
- https://github.com/ziglang/zig/tree/0.14.1
- https://github.com/ziglang/zig/blob/0.14.1/LICENSE
- https://github.com/ziglang/zig/blob/0.14.1/lib/libcxx/LICENSE.TXT
- https://github.com/ziglang/zig/blob/0.14.1/lib/libcxxabi/LICENSE.TXT
- https://github.com/ziglang/zig/blob/0.14.1/lib/libunwind/LICENSE.TXT
- https://github.com/ziglang/zig/blob/0.14.1/lib/libc/mingw/COPYING

The Windows operating system supplies Win32 GDI and windowing, COM, WASAPI, WinMM/MIDI and the Windows Universal C Runtime APIs. No Windows system DLL files are distributed; those components remain governed by their respective Microsoft license terms.

The names DEEP 303 / IMPACT 909 describe these independently engineered software instruments. They do not claim endorsement, affiliation, exact hardware equivalence or ownership of any other manufacturer's trademarks.

## Runtime linkage and attribution scope

Exact supplied 1.1 executables and fresh pinned-toolchain builds are equal at every byte outside the 20 bytes of COFF hash timestamp / CodeView build identifier differences. The isolated Zig build cache contains the standard C++ and Windows startup/support archives `c++.lib`, `c++abi.lib`, `unwind.lib`, `compiler_rt.lib` and `libmingw32.lib`, as well as Windows import libraries. The pinned MinGW-w64 source tree has no text occurrence of LGPL or GNU Lesser/Library GPL outside its general COPYING notice; this is a scan result, not a legal conclusion. The pinned compiler rejects the map option and the alternate verbose-link option, so exact linked-object-level attribution is not independently established. Keep all conservative upstream notices above. The supplementary notice file retains 53 distinct upstream notice blocks from 544 candidate source/header files corresponding to all 479 unique member stems in the 482-member pinned libmingw32 runtime archive. This includes additional Lucent, Sun and BSD-style permissions and disclaimers. Conservative inclusion is not a claim that every candidate object is linked. No incompatible relicensing of third-party components is asserted. No compiler binaries or third-party runtime archive files themselves are bundled. See `third_party/MINGW-RUNTIME-ADDITIONAL-NOTICES.txt` for the exact supplementary notices.
