/* SPDX-License-Identifier: BSD-2-Clause-Patent */
/* PianoFastrpcPlan.c: the plan's pure functions; see PianoFastrpcPlan.h. */
#include "PianoFastrpcPlan.h"
#include <string.h>

/* The disjoint CDSP compute-cb nodes of sm8750.dtsi (remoteproc@32300000/glink-edge/fastrpc), in DT order. */
/* SM8475 (Cape / Pong) qcom,msm_fastrpc_compute_cb1..cb8 from pong-android-boot.dts. */
static const PfComputeCb kComputeCbs[PF_CLIENTS] = {
    {1, 2, {{0x2161, 0x400}, {0x1021, 0x420}}},
    {2, 2, {{0x2162, 0x400}, {0x1022, 0x420}}},
    {3, 2, {{0x2163, 0x400}, {0x1023, 0x420}}},
    {4, 2, {{0x2164, 0x400}, {0x1024, 0x420}}},
    {5, 2, {{0x2165, 0x400}, {0x1025, 0x420}}},
    {6, 2, {{0x2166, 0x400}, {0x1026, 0x420}}},
    {7, 2, {{0x2167, 0x400}, {0x1027, 0x420}}},
    {8, 2, {{0x2168, 0x400}, {0x1028, 0x420}}},
};

const PfComputeCb *pf_compute_cb(unsigned index) {
    return index < PF_CLIENTS ? &kComputeCbs[index] : NULL;
}

unsigned pf_compute_cb_streams(const PfComputeCb *cb, uint16_t out[PF_CB_STREAMS]) {
    if (!cb || !out || cb->matches > PF_CB_MATCHES) return 0;
    unsigned count = 0;
    for (unsigned i = 0; i < cb->matches; ++i) {
        const uint32_t id = cb->match[i].id & 0x7fffu, mask = cb->match[i].mask & 0x7fffu;
        const uint32_t base = id & ~mask;
        /* Every combination of the ignored bits gives a stream ID the match covers. DT masks are single bits; the
         * general submask walk also covers a wider mask without a bound. */
        uint32_t sub = 0;
        for (;;) {
            const uint16_t sid = (uint16_t)(base | sub);
            int seen = 0;
            for (unsigned k = 0; k < count; ++k) seen |= out[k] == sid;
            if (!seen) {
                if (count >= PF_CB_STREAMS) return count;
                out[count++] = sid;
            }
            if (sub == mask) break;
            sub = (sub - mask) & mask;   /* next submask of mask in ascending order */
        }
    }
    return count;
}

const char *pf_stage_name(int stage) {
    static const char *const names[] = {
        "off", "waiting for the CDSP", "SMMU translation", "buffer pool", 0, "GLINK channel", 0, 0, "serving", "stopped",
    };
    if (stage < 0) stage = -stage;
    if (stage < 0 || stage > (int)(sizeof names / sizeof names[0]) - 1 || !names[stage]) return "?";
    return names[stage];
}

PfKnobs pf_knobs_default(void) {
    PfKnobs k = {1, 3, 0, 0};  /* enabled: piano-fastrpc defaults on (S47+); piano-fastrpc=0 turns it off */
    return k;
}

int pf_requested(const PfKnobs *k) {return k && k->enabled == 1;}

int pf_stage_allowed(const PfKnobs *k, int stage) {
    if (!pf_requested(k)) return 0;
    return !k->stop || (uint32_t)stage < k->stop;
}

uint64_t pf_init_mem_bytes(uint64_t filelen) {
    const uint64_t want = filelen * 4 > PF_INIT_FILELEN_MAX ? filelen * 4 : PF_INIT_FILELEN_MAX;
    return (want + 0xfffffull) & ~0xfffffull;
}

int pf_init_create_plan(const PfInitCreate *in, uint32_t *sc, uint64_t pages_addr[1], uint64_t pages_size[1],
                        uint8_t inbuf[24], uint32_t *rmid) {
    if (!in || !sc || !pages_addr || !pages_size || !inbuf || !rmid) return -1;
    if (!in->imem_dsp || !in->imem_len) return -2;
    if (!in->name || !in->name[0] || strlen(in->name) >= PF_INIT_NAME_MAX) return -3;
    if (!in->file_dsp || !in->file_len || in->file_len > PF_INIT_FILELEN_MAX) return -4;
    const uint32_t namelen = (uint32_t)strlen(in->name) + 1;
    memset(inbuf, 0, 24);
    inbuf[0] = (uint8_t)(in->client_id & 0xff);  /* int client_id (full 32-bit) */
    inbuf[1] = (uint8_t)((in->client_id >> 8) & 0xff);
    inbuf[2] = (uint8_t)((in->client_id >> 16) & 0xff);
    inbuf[3] = (uint8_t)((in->client_id >> 24) & 0xff);
    inbuf[4] = (uint8_t)(namelen & 0xff);      /* u32 namelen */
    inbuf[5] = (uint8_t)(namelen >> 8);
    inbuf[8] = (uint8_t)(in->file_len & 0xff); /* u32 filelen */
    inbuf[9] = (uint8_t)((in->file_len >> 8) & 0xff);
    inbuf[10] = (uint8_t)((in->file_len >> 16) & 0xff);
    inbuf[11] = (uint8_t)((in->file_len >> 24) & 0xff);
    inbuf[12] = 1;                             /* u32 pageslen = 1 */
    inbuf[16] = (uint8_t)(in->attrs & 0xff);   /* u32 attrs */
    inbuf[17] = (uint8_t)((in->attrs >> 8) & 0xff);
    inbuf[20] = (uint8_t)(in->siglen & 0xff);  /* u32 siglen */
    inbuf[21] = (uint8_t)((in->siglen >> 8) & 0xff);
    pages_addr[0] = in->imem_dsp;
    pages_size[0] = in->imem_len;
    *rmid = in->attrs ? PF_RMID_INIT_CREATE_ATTR : PF_RMID_INIT_CREATE;
    *sc = pf_sc(*rmid, 4, 0);
    return 0;
}

int pf_libdir_fallback(int error, const char *libdir) {
    /* A missing file of another library directory is tried in the staged copy. The staged copy itself is not tried
     * twice, and any other answer (an unreadable or empty file, a name that does not fit) stays final. */
    return error == PF_FILE_ENOENT && libdir && strcmp(libdir, PF_LIBDIR_STAGED) != 0;
}

unsigned pf_libdir_search(const char *libdir, const char *out[3]) {
    const char *const candidates[3] = {
        (libdir && libdir[0]) ? libdir : PF_LIBDIR_DEFAULT,
        PF_LIBDIR_STAGED,
        PF_LIBDIR_APPS,
    };
    unsigned count = 0;
    if (!out) return 0;
    for (unsigned i = 0; i < 3u; ++i) {
        int dup = 0;
        for (unsigned k = 0; k < count; ++k) dup |= strcmp(out[k], candidates[i]) == 0;
        if (!dup) out[count++] = candidates[i];
    }
    return count;
}
