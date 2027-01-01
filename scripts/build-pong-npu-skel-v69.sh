#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-2-Clause-Patent
# Build libpiano_npu_skel.so for SM8475 (Pong) Hexagon HTP v69 + HMX + 4-thread HVX worker pool.
set -euo pipefail

PIANO_REPO="${PIANO_REPO:?Set PIANO_REPO to a UniXNU-piano checkout}"
OUT="${1:?Usage: $0 OUT_SO_PATH}"
case "$OUT" in /*) ;; *) OUT="$PWD/$OUT" ;; esac

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/src" "$WORK/bin"
git -C "$PIANO_REPO" archive HEAD tooling/native/npu/dsp-skel | tar -x -C "$WORK/src" --strip-components=4

python3 - "$WORK/src" <<'PY'
import sys
from pathlib import Path

dst = Path(sys.argv[1])

# 1. Polyfill Q6_Vsf_equals_Vw (exact integer -> f32 bias for Q4_0 weights in [-8..7]) on HVX v69.
# 2. Fix QuRT CDSP.HT.2.7 qurt_sem_t size (disassembly of qurt_sem_init writes memw(r0+#0x8)=0x1f;
#    4-byte uint32_t overflowed done_sem into inited/workers_started, breaking ENABLE_WORKER_THREADS=1).
# 3. Vote full LPDDR5-6400 peak BW (51.2 GB/s) and lowest latency (1) in HAP_power_set.
# 4. Enter busy-spin worker mode around HMX GEMM_FP16 so packA/packB/unpackC avoid per-dispatch
#    qurt_sem + qurt_hvx_lock round-trips (matches EXEC_GRAPH).
p_skel = dst / "npu_skel.c"
t = p_skel.read_text()
old1 = "    const HVX_Vector     vw  = Q6_Vsf_equals_Vw(Q6_V_lo_W(p32));"
new1 = """    const HVX_Vector     v_magic = Q6_V_vsplat_R(0x4B400000); /* 1.5 * 2^23: exact integer->f32 bias */
    const HVX_Vector     vw_b = Q6_Vw_vadd_VwVw(Q6_V_lo_W(p32), v_magic);
    const HVX_Vector     vw   = Q6_Vsf_equals_Vqf32(Q6_Vqf32_vsub_VsfVsf(vw_b, v_magic));"""
assert t.count(old1) == 1, "Q6_Vsf_equals_Vw anchor missing"
t = t.replace(old1, new1, 1)

old_sem = "typedef uint32_t qurt_sem_t;"
new_sem = "typedef struct { uint32_t w[4]; } __attribute__((aligned(8))) qurt_sem_t;"
assert t.count(old_sem) == 1, "qurt_sem_t anchor missing"
t = t.replace(old_sem, new_sem, 1)

old_p = """    *(uint32_t *)&req.raw[4] = 1500u;
    *(uint32_t *)&req.raw[8] = 3000u;
    req.raw[12] = 1u; /* set_bus_lat */
    *(uint64_t *)&req.raw[16] = 25000000000ULL;
    *(uint32_t *)&req.raw[28] = 10u;"""
new_p = """    *(uint32_t *)&req.raw[4] = 2000u;
    *(uint32_t *)&req.raw[8] = 4000u;
    req.raw[12] = 1u; /* set_bus_lat */
    *(uint64_t *)&req.raw[16] = 51200000000ULL;
    *(uint32_t *)&req.raw[28] = 1u;"""
assert t.count(old_p) == 1, "HAP_power_set anchor missing"
t = t.replace(old_p, new_p, 1)

old_g = """            int rc = x1e_hmx_gemm_f16(g_pool.vtcm_base, scratch_cap, pool_run,
                                      M, N, K, flags, A, B, bias, 0u, C);"""
new_g = """            pool_enter_busy();
            int rc = x1e_hmx_gemm_f16(g_pool.vtcm_base, scratch_cap, pool_run,
                                      M, N, K, flags, A, B, bias, 0u, C);
            pool_leave_busy();"""
assert t.count(old_g) == 1, "GEMM_FP16 HMX dispatch anchor missing"
t = t.replace(old_g, new_g, 1)
p_skel.write_text(t)

# 5. Polyfill Q6_Vhf_equals_Vh (exact u10 -> fp16 bias for RGBA u8 inputs [0..255]) on HVX v69.
p_graph = dst / "npu_graph.h"
g = p_graph.read_text()
old2 = """            HVX_Vector b_f16 = Q6_Vhf_equals_Vh(b_u16);
            HVX_Vector g_f16 = Q6_Vhf_equals_Vh(g_u16);
            HVX_Vector r_f16 = Q6_Vhf_equals_Vh(r_u16);
            HVX_Vector a_f16 = Q6_Vhf_equals_Vh(a_u16);"""
new2 = """            const HVX_Vector h_magic = Q6_Vh_vsplat_R(0x6400); /* 1024.0h: exact u10->f16 bias */
            HVX_Vector b_f16 = Q6_Vhf_equals_Vqf16(Q6_Vqf16_vsub_VhfVhf(Q6_V_vor_VV(b_u16, h_magic), h_magic));
            HVX_Vector g_f16 = Q6_Vhf_equals_Vqf16(Q6_Vqf16_vsub_VhfVhf(Q6_V_vor_VV(g_u16, h_magic), h_magic));
            HVX_Vector r_f16 = Q6_Vhf_equals_Vqf16(Q6_Vqf16_vsub_VhfVhf(Q6_V_vor_VV(r_u16, h_magic), h_magic));
            HVX_Vector a_f16 = Q6_Vhf_equals_Vqf16(Q6_Vqf16_vsub_VhfVhf(Q6_V_vor_VV(a_u16, h_magic), h_magic));"""
assert g.count(old2) == 1, "Q6_Vhf_equals_Vh anchor missing"
p_graph.write_text(g.replace(old2, new2, 1))

# 6. Hexagon v69 HMX: M8_mxmem2_bias low halfword 0x0000 gives exact 1.0x scale with full FP16 range
#    (0x3c00 clamps HMX outputs to +-1.999 on SM8475 CDSP.HT.2.7; 0x0001 scales by 2.0x).
#    Keep upstream 3840 KiB VTCM scratch cap so input tiles stay strictly below 4 MiB on all shapes.
p_hmx = dst / "npu_hmx.h"
h = p_hmx.read_text()
old3 = "pv[0] = Q6_V_vsplat_R(0x3c00); /* scale=1.0f16, bias=0.0f16 for all 32 cols */"
new3 = "pv[0] = Q6_V_vzero(); /* Hexagon v69 HMX: 0x0000 = exact 1.0x scale, no +-1.999 clamp, bias=0 */"
assert old3 in h, "hmx_init_scales_1_0 anchor missing"
p_hmx.write_text(h.replace(old3, new3, 1))

# 7. Accept Hexagon v69 e_flags (0x69) in check-skel.py.
p_chk = dst / "check-skel.py"
p_chk.write_text(p_chk.read_text().replace("0x73", "0x69").replace("v73", "v69"))
PY

ln -s "${HEXAGON_LLD:-$(command -v ld.lld)}" "$WORK/bin/ld.lld"
CLANG="${HEXAGON_CLANG:-$(command -v clang)}"
(cd "$WORK/src" && PATH="$WORK/bin:$PATH" "$CLANG" -B"$WORK/bin" --target=hexagon -mv69 -mhvx -mhvx-length=128b \
    -ffreestanding -nostdinc -isystem "$("$CLANG" --target=hexagon -print-resource-dir)/include" \
    -O2 -fPIC -fno-ident -shared -nostdlib -fuse-ld=lld -Wl,--hash-style=sysv -Wl,--build-id=none \
    -T hexagon_skel.lds -o "$WORK/libpiano_npu_skel.so" npu_skel.c)
python3 -I "$WORK/src/check-skel.py" "$WORK/libpiano_npu_skel.so"
mkdir -p "$(dirname "$OUT")"
cp "$WORK/libpiano_npu_skel.so" "$OUT"
chmod 0644 "$OUT"
