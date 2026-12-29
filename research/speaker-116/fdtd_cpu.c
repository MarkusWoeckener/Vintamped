/* #116: multi-threaded CPU time loop for fdtd_cab_general.py --cpu (same leapfrog scheme and update order
   per cell as fdtd_kernel.py; velocity and pressure of a slab are updated in one pass).
   Build: gcc -O3 -march=native -fopenmp -shared -fPIC -o <tmp>/vintamped_fdtd_loop.so fdtd_cpu.c
   Layout [i][j][k], every array nx*ny*nz; v?[i][j][k] is the face towards the next cell of that axis.
   mask bits: 1/2/4 = open face in x/y/z, 8 = air cell. */
#include <omp.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
typedef int64_t I;
void fdtd_run(I nx, I ny, I nz, I nt, const uint8_t* mask, const float* dvx, const float* dvy, const float* dvz,
              const float* ax, const float* ay, const float* az, float cv, float cp, const float* pulse,
              const I* ns, const I* const* six, const float* const* sw, const I* const* sfirst,
              I nm, const I* mic, float* rec) {
    const I S = ny * nz, N = nx * S;
    float *p, *v[3];
#define ALLOC(q) q = aligned_alloc(64, (size_t)((N + 64) * 4 + 63) / 64 * 64)
    ALLOC(p); for (int a = 0; a < 3; ++a) ALLOC(v[a]);
#pragma omp parallel
    {
        const I T = omp_get_num_threads(), t = omp_get_thread_num();
        const I i0 = nx * t / T, i1 = nx * (t + 1) / T;
        memset(p + i0 * S, 0, (i1 - i0) * S * 4);
        for (int a = 0; a < 3; ++a) memset(v[a] + i0 * S, 0, (i1 - i0) * S * 4);
#pragma omp barrier
        for (I n = 0; n < nt; ++n) {
            const float s = pulse[n];
            /* i-face velocities between this thread's last slab and the next thread's first one */
            for (I pass = 0; pass < 2; ++pass) {
                const I a0 = pass ? i0 : i1 - 1, a1 = i1;
                for (I i = a0; i < a1; ++i) {
                    if ((!pass || i < i1 - 1) && i < nx - 1) {
                        const float d = dvx[i];
                        float* restrict vx = v[0] + i * S; const float* restrict pc = p + i * S; const uint8_t* restrict m = mask + i * S;
#pragma omp simd
                        for (I q = 0; q < S; ++q) { const float w = (vx[q] - cv * (pc[q + S] - pc[q])) * d; vx[q] = (m[q] & 1) ? w : 0.0f; }
                        for (I q = sfirst[0][i]; q < sfirst[0][i + 1]; ++q) v[0][six[0][q]] += sw[0][q] * s;
                    }
                    if (!pass) continue;
                    float* restrict pc = p + i * S; const uint8_t* restrict m = mask + i * S;
                    float* restrict vy = v[1] + i * S; float* restrict vz = v[2] + i * S;
                    for (I j = 0; j < ny; ++j) {
                        const I o = j * nz; const float d = dvy[j];
                        if (j < ny - 1)
#pragma omp simd
                            for (I k = 0; k < nz; ++k) { const float w = (vy[o + k] - cv * (pc[o + nz + k] - pc[o + k])) * d; vy[o + k] = (m[o + k] & 2) ? w : 0.0f; }
#pragma omp simd
                        for (I k = 0; k < nz - 1; ++k) { const float w = (vz[o + k] - cv * (pc[o + k + 1] - pc[o + k])) * dvz[k]; vz[o + k] = (m[o + k] & 4) ? w : 0.0f; }
                    }
                    for (int a = 1; a < 3; ++a)
                        for (I q = sfirst[a][i]; q < sfirst[a][i + 1]; ++q) v[a][six[a][q]] += sw[a][q] * s;
                    /* v[0] of slab i - 1 is final: written in pass 0 by the neighbour thread or just before */
                    const float* restrict vx = v[0] + i * S; const float* vxm = i ? v[0] + (i - 1) * S : NULL;
                    for (I j = 0; j < ny; ++j) {
                        const I o = j * nz; const float g = ax[i] * ay[j];
                        const float *a = vx + o, *b = vxm ? vxm + o : a, *c = vy + o, *e = j ? vy + o - nz : c, *f = vz + o;
                        const float fb = vxm ? 1.0f : 0.0f, fe = j ? 1.0f : 0.0f;
                        float* restrict pp = pc + o; const uint8_t* restrict mm = m + o;
                        pp[0] = (mm[0] & 8) ? (pp[0] + cp * (fb * b[0] - a[0] + fe * e[0] - c[0] - f[0])) * g * az[0] : 0.0f;
#pragma omp simd
                        for (I k = 1; k < nz; ++k) {
                            const float w = (pp[k] + cp * (fb * b[k] - a[k] + fe * e[k] - c[k] + f[k - 1] - f[k])) * (g * az[k]);
                            pp[k] = (mm[k] & 8) ? w : 0.0f;
                        }
                    }
                }
#pragma omp barrier
            }
#pragma omp single
            for (I q = 0; q < nm; ++q) rec[q * nt + n] = p[mic[q]];
        }
    }
    free(p); for (int a = 0; a < 3; ++a) free(v[a]);
}
