# Verification - Direct Link 1.1

## Accepted-source and build proof
- 78 original source/test files plus both original build scripts individually byte-matched; no accepted DSP or application implementation edits.
- Exact original Zig 0.14.1 cross-build succeeded for both, using the pinned official package hash. Accepted executable sizes and content match the rebuild except exactly 20 metadata bytes per PE; see SOURCE-PROVENANCE.json.
- Both authentic native instrument screenshots were captured from the accepted Windows x64 binaries with stopped transport. Both owned QA instances closed cleanly; no system device/volume change or music playback.

## Original complete Linux host test replay
GCC 13.3.0, exact unchanged original `test.sh` replay passed:
- 101 checks, 0 failures for DEEP 303; 2048-sample synthetic render fixtures for stored controls and starter patterns completed. The retained peak readings include internal samples exceeding unity (max 1.0528); this is not a universal headroom or clipping-free claim.
- 11 drum voices and disconnect/stale-clock checks passed; 1141 steps, zero mismatched rendered frames including edges.
- 720-trigger Linux shared-page simulation: maximum post-join error 0.101 ms. Not physical hardware latency.
- In cadence replay, mode 0 deliberately runs 25,600 frames/s and reports 74.304 BPM; modes 1 and 2 both 44,100 frames/s and 128 BPM. The adverse/mismatched-throughput witness is preserved, not hidden.

## Additional IMPACT 909 verification
Independently compiled MSVC 14.44/C++20 numerical harness: 42/42 passed, eleven individual finite/nonzero/bounded drum outputs, three tempo intervals 60/124/300 BPM with maximum sample scheduling error <=0.6774 samples, stopped transport clears current step. Separate native MSVC x64 build succeeded, its actual stopped interface and the original captured interface were pixel-identical in the independent witness. This supplements, not replaces, the exact Zig reproducibility result.

## Limits
No physical audio routing/device permutations, MIDI controller input, hardware latency, subjective sound equivalence, long real-time soak, or all possible Windows versions were qualified in this release-preparation pass. The original packages explicitly did not establish physical playback/latency. The 303 earlier v1.0 and later linked 1.1 are distinct; this repository and release evidence apply to the accepted linked 1.1 version only. The binaries are unsigned. The upstream license notices and bounded attribution assessment are included separately.

The accompanying original host replay receipt was sanitized to contain no machine paths, secret material or proprietary orchestration.
