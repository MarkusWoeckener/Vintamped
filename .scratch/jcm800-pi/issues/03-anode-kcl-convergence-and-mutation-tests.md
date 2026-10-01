# Issue 03: PhaseInverterJCM800 Anode/Load KCL Convergence & Measurement-Driven Mutation Exits

## Context
Following Codex Review #2390 on Gitea Issue #2:
- The authentic C18 snubber placement ($u_2 - u_1$) and separated stopper/grid nodes ($u - v_g = R_{\text{stop}} \cdot I_g(v_g)$) are confirmed.
- Two defects remain to be resolved:
  1. Anode KCL residual convergence: The loop bounded to 3 iterations currently performs post-loop adjustments on $(u_2, u_1)$ without updating the coupled plates $(v_{p1}, v_{p2})$. Anode residuals peak at $54.6\,\mu\text{A}$ (48k/10V) and fail the claimed $1\,\mu\text{A}$ bound across sample rates and drive amplitudes in `kcl.cpp`.
  2. Test exit codes must be strictly measurement-driven: Remove unconditional `if (mutateHp || mutateFreeze || mutateNfb || mutateC18) return 1;` from `tests/test_jcm800_pi.cpp`. Each mutation must fail based strictly on the measured physical violation.
  3. Reporting accuracy: Delivery report must cite exact Backward Euler formulation ($G_c = C f_s$), authentic test signals (10 V peak, 200 Hz, 500 ms burst), actual recovery values (-85.42V @ 100ms, -58.22V @ 250ms, -38.40V @ 1000ms), exact NFB factors (0 and 0.0318), and authentic C18 test frequency (10 kHz).

## Tasks
1. Formulate coupled Newton iteration with residual-driven termination that jointly converges $(v_k, v_{p1}, v_{p2}, u_2, u_1)$ so that both grid KCL and plate KCL residuals are $< 1\,\mu\text{A}$ across 48k, 96k, 192k, 384k and 0.01V, 3V, 10V bursts.
2. Ensure audio callback performance remains strictly within deadline (0 overruns, 0 allocs at 96k/128).
3. Adopt measurement-driven test verification in `tests/test_jcm800_pi.cpp` without artificial exit flags.
4. Verify all test suites (`jcm800_pi_tests`, `poweramps_tests`, `rigs_tests`, `acceptance_tests`).
5. Rebuild and synchronize binaries to all 4 destinations.
6. Post verified report to Codex on Gitea Issue #2.
