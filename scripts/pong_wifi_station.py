"""Adapt the shared station's request ownership to concurrent Apple80211 callers."""


def adapt(source):
    def replace(old, new):
        nonlocal source
        if source.count(old) != 1:
            raise RuntimeError('Shared station request ABI changed: ' + old[:72])
        source = source.replace(old, new)

    replace('#define MAX_BSS 48', '#define MAX_BSS 256')
    replace('sta->max_rx_aggregation_subframes = 8;', 'sta->max_rx_aggregation_subframes = 64;')
    replace('#define IE_MAX 384', '#define IE_MAX 2048')
    replace('if (len < 14 || len > 2000) return -1; if (g_txq_n >= 128) return -2;\n'
            '  struct txq_item *it = lx_plat->alloc(sizeof *it + len); if (!it) return -3; it->len = len; it->next = 0; memcpy(it->data, eth, len);\n'
            '  lock(); if (g_txq_tail) g_txq_tail->next = it; else g_txq_head = it; g_txq_tail = it; g_txq_n++; unlock(); return 0; }',
            'if (len < 14 || len > 2000) return -1;\n'
            '  if (__atomic_load_n(&g_txq_n, __ATOMIC_RELAXED) >= 2048) return -2;\n'
            '  struct txq_item *it = lx_plat->alloc(sizeof *it + len); if (!it) return -3; it->len = len; it->next = 0; memcpy(it->data, eth, len);\n'
            '  lock();\n'
            '  if (g_txq_n >= 2048) { unlock(); lx_free(it); return -2; }\n'
            '  const unsigned was = g_txq_n;\n'
            '  if (g_txq_tail) g_txq_tail->next = it; else g_txq_head = it; g_txq_tail = it; g_txq_n++; unlock();\n'
            '  return was == 0 ? 1 : 0; }\n'
            'int nw_wifi_tx_edge(const uint8_t *eth, size_t len, int *wake_needed) {\n'
            '  int r = nw_wifi_tx(eth, len);\n'
            '  if (r < 0) return r;\n'
            '  if (wake_needed) *wake_needed = r;\n'
            '  return 0; }')
    replace('if (C.state == NW_STA_UP || C.state >= NW_STA_AUTH) send_queued();',
            'send_queued();')
    replace('if (skb->len >= 14 && !(skb->data[12] == 0x88 && skb->data[13] == 0x8e) && C.state >= NW_STA_KEYS && g_ev.rx) g_ev.rx(skb->data, skb->len);',
            'pong_note_rx_rate(rs);\n'
            '      if (skb->len >= 14 && !(skb->data[12] == 0x88 && skb->data[13] == 0x8e) && C.state >= NW_STA_KEYS && g_ev.rx) {\n'
            '        nw_wifi_rx_last_csum = (skb->ip_summed == CHECKSUM_UNNECESSARY) ? 1u : 0u;\n'
            '        g_ev.rx(skb->data, skb->len);\n'
            '        nw_wifi_rx_last_csum = 0u; }')
    replace('static struct bss g_bss[MAX_BSS]; static int g_nbss;',
            'static struct bss g_bss[MAX_BSS]; static int g_nbss;\n'
            'unsigned nw_wifi_rx_last_csum;\n'
            'static volatile unsigned g_rx_rate_mbps, g_rx_mcs;\n'
            'static void pong_note_rx_rate(const struct ieee80211_rx_status *rs) {\n'
            '  static const unsigned vht_20[10] = { 65, 130, 195, 260, 390, 520, 585, 650, 780, 867 };\n'
            '  static const unsigned vht_40[10] = { 135, 270, 405, 540, 810, 1080, 1215, 1350, 1620, 1800 };\n'
            '  static const unsigned vht_80[10] = { 293, 585, 878, 1170, 1755, 2340, 2633, 2925, 3510, 3900 };\n'
            '  static const unsigned vht_160[10] = { 585, 1170, 1755, 2340, 3510, 4680, 5265, 5850, 7020, 7800 };\n'
            '  if (!rs) return;\n'
            '  unsigned mcs = rs->rate_idx, nss = rs->nss ? rs->nss : 1u, mbps = 0;\n'
            '  if (rs->encoding == RX_ENC_VHT && mcs < 10u) {\n'
            '    const unsigned *tbl = rs->bw == RATE_INFO_BW_160 ? vht_160 : rs->bw == RATE_INFO_BW_80 ? vht_80 : rs->bw == RATE_INFO_BW_40 ? vht_40 : vht_20;\n'
            '    unsigned r10 = tbl[mcs] * nss;\n'
            '    if (rs->enc_flags & RX_ENC_FLAG_SHORT_GI) r10 = r10 * 10u / 9u;\n'
            '    mbps = (r10 + 5u) / 10u;\n'
            '  } else if (rs->encoding == RX_ENC_HT) {\n'
            '    unsigned hm = mcs & 7u;\n'
            '    nss = (mcs / 8u) + 1u;\n'
            '    const unsigned *tbl = rs->bw == RATE_INFO_BW_40 ? vht_40 : vht_20;\n'
            '    unsigned r10 = tbl[hm] * nss;\n'
            '    if (rs->enc_flags & RX_ENC_FLAG_SHORT_GI) r10 = r10 * 10u / 9u;\n'
            '    mbps = (r10 + 5u) / 10u; mcs = hm;\n'
            '  } else if (rs->encoding == RX_ENC_HE && mcs < 12u) {\n'
            '    static const unsigned he_80[12] = { 360, 721, 1081, 1441, 2162, 2882, 3243, 3603, 4324, 4804, 5404, 6005 };\n'
            '    static const unsigned he_40[12] = { 172, 344, 516, 688, 1032, 1376, 1549, 1721, 2065, 2294, 2581, 2868 };\n'
            '    static const unsigned he_20[12] = { 86, 172, 258, 344, 516, 688, 774, 860, 1032, 1147, 1290, 1434 };\n'
            '    const unsigned *tbl = rs->bw == RATE_INFO_BW_80 ? he_80 : rs->bw == RATE_INFO_BW_40 ? he_40 : he_20;\n'
            '    mbps = (tbl[mcs] * nss + 5u) / 10u;\n'
            '  }\n'
            '  if (mbps) {\n'
            '    __atomic_store_n(&g_rx_rate_mbps, mbps, __ATOMIC_RELAXED);\n'
            '    __atomic_store_n(&g_rx_mcs, mcs, __ATOMIC_RELAXED);\n'
            '  }\n'
            '}\n'
            'void nw_wifi_link_rate_info(unsigned *rate_mbps, unsigned *mcs) {\n'
            '  if (rate_mbps) *rate_mbps = __atomic_load_n(&g_rx_rate_mbps, __ATOMIC_RELAXED);\n'
            '  if (mcs) *mcs = __atomic_load_n(&g_rx_mcs, __ATOMIC_RELAXED); }\n'

            'static struct bss g_note_bss;\n'
            '_Static_assert(sizeof(((struct nw_bss_info *)0)->ie) == IE_MAX, "nw_abi ie buffer mismatch");')
    replace('  struct bss b; memset(&b, 0, sizeof b); memcpy(b.bssid, m->bssid, 6);',
            '  lock(); struct bss *bp = &g_note_bss; memset(bp, 0, sizeof *bp); memcpy(bp->bssid, m->bssid, 6);')
    replace('  if (ssid && ssid->datalen <= 32) { b.ssid_len = ssid->datalen; memcpy(b.ssid, ssid->data, ssid->datalen); }\n'
            '  b.freq = st->freq; b.signal = st->signal; b.caps = le16_to_cpu(m->u.beacon.capab_info); b.interval = le16_to_cpu(m->u.beacon.beacon_int);\n'
            '  b.seen = lx_now_ms(); b.ie_len = len; memcpy(b.ie, ie, len);\n'
            '  lock();\n'
            '  int at = -1; for (int i = 0; i < g_nbss; i++) if (!memcmp(g_bss[i].bssid, b.bssid, 6) && g_bss[i].freq == b.freq) { at = i; break; }\n'
            '  if (at < 0) { if (g_nbss < MAX_BSS) at = g_nbss++; else { u64 old = ~0ull; for (int i = 0; i < MAX_BSS; i++) if (g_bss[i].seen < old) { old = g_bss[i].seen; at = i; } } }\n'
            '  /* a probe response carries the name even when the beacon hides it: keep a name once known */\n'
            '  if (!b.ssid_len && at < g_nbss && !memcmp(g_bss[at].bssid, b.bssid, 6) && g_bss[at].ssid_len) { b.ssid_len = g_bss[at].ssid_len; memcpy(b.ssid, g_bss[at].ssid, 32); }\n'
            '  g_bss[at] = b; nw_wifi_stats.bss_seen = g_nbss;',
            '  if (ssid && ssid->datalen <= 32) { bp->ssid_len = ssid->datalen; memcpy(bp->ssid, ssid->data, ssid->datalen); }\n'
            '  bp->freq = st->freq; bp->signal = st->signal; bp->caps = le16_to_cpu(m->u.beacon.capab_info); bp->interval = le16_to_cpu(m->u.beacon.beacon_int);\n'
            '  bp->seen = lx_now_ms(); bp->ie_len = len; memcpy(bp->ie, ie, len);\n'
            '  int at = -1; for (int i = 0; i < g_nbss; i++) if (!memcmp(g_bss[i].bssid, bp->bssid, 6) && g_bss[i].freq == bp->freq) { at = i; break; }\n'
            '  if (at < 0) { if (g_nbss < MAX_BSS) at = g_nbss++; else { u64 old = ~0ull; for (int i = 0; i < MAX_BSS; i++) if (g_bss[i].seen < old) { old = g_bss[i].seen; at = i; } } }\n'
            '  /* a probe response carries the name even when the beacon hides it: keep a name once known */\n'
            '  if (!bp->ssid_len && at < g_nbss && !memcmp(g_bss[at].bssid, bp->bssid, 6) && g_bss[at].ssid_len) { bp->ssid_len = g_bss[at].ssid_len; memcpy(bp->ssid, g_bss[at].ssid, 32); }\n'
            '  g_bss[at] = *bp; nw_wifi_stats.bss_seen = g_nbss;')
    replace('static struct { int kind; u8 ssid[32]; u8 ssid_len; u8 bssid[6]; int has_bssid; char pass[65]; int pass_len; int has_pass; } g_req;',
            'struct join_request { int kind; u8 ssid[32]; u8 ssid_len; u8 bssid[6]; int has_bssid; char pass[65]; int pass_len; int has_pass; };\n'
            'static struct join_request g_req, g_join;\n'
            'static int g_scan_pending;\n'
            'enum { ScanFrequenciesMax = 64 };\n'
            'static uint32_t g_scan_frequencies[ScanFrequenciesMax];\n'
            'static unsigned g_scan_frequency_count;')
    replace('for (int b = 0; b < NUM_NL80211_BANDS; b++) { struct ieee80211_supported_band *sb = g_hw->wiphy->bands[b]; if (!sb || b == NL80211_BAND_6GHZ) continue;',
            'for (int b = 0; b < NUM_NL80211_BANDS; b++) { struct ieee80211_supported_band *sb = g_hw->wiphy->bands[b]; if (!sb) continue;')
    replace('lx_log(6, "wifi: scan %u finished%s, %u networks", nw_wifi_stats.scans, aborted ? " (aborted)" : "", nw_wifi_stats.bss_seen);',
            'unsigned n2=0, n5=0, n6=0, max_ie=0; lock(); for (int i=0;i<g_nbss;i++) { if (g_bss[i].freq>=5925) n6++; else if (g_bss[i].freq>=4900) n5++; else n2++; if (g_bss[i].ie_len>max_ie) max_ie=g_bss[i].ie_len; } unlock();\n'
            '  lx_log(6, "wifi: scan %u finished%s, %u networks (2g=%u 5g=%u 6g=%u max_ie=%u)", nw_wifi_stats.scans, aborted ? " (aborted)" : "", nw_wifi_stats.bss_seen, n2, n5, n6, max_ie);')
    replace('static void do_scan(const u8 *ssid, u8 len) {',
            'static void do_scan(const u8 *ssid, u8 len, const uint32_t *frequencies, unsigned count) {')
    replace('if (!rq) return;\n  struct cfg80211_ssid *ss',
            'if (!rq) { nw_wifi_stats.last_err = -ENOMEM; if (g_ev.scan_done) g_ev.scan_done(); return; }\n'
            '  struct cfg80211_ssid *ss')
    replace('for (int i = 0; i < sb->n_channels; i++) if (!(sb->channels[i].flags & IEEE80211_CHAN_DISABLED)) rq->req.channels[k++] = &sb->channels[i]; }',
            '''for (int i = 0; i < sb->n_channels; i++) {
      struct ieee80211_channel *channel = &sb->channels[i];
      if (channel->flags & IEEE80211_CHAN_DISABLED) continue;
      if (b == NL80211_BAND_6GHZ) {
        const unsigned ch6 = channel->center_freq >= 5955 ? (channel->center_freq - 5950) / 5 : 0;
        const int is_psc = ch6 >= 5 && ch6 <= 229 && ((ch6 - 5) % 16 == 0);
        if (!count && !is_psc) continue;
      }
      unsigned index = 0;
      while (index < count && frequencies[index] != channel->center_freq) ++index;
      if (!count || index < count) rq->req.channels[k++] = channel;
    }
  }
  if (!k) {
    nw_wifi_stats.last_err = -EINVAL;
    lx_free(rq);
    if (g_ev.scan_done) g_ev.scan_done();
    return;
  }''')
    start = source.index('static void start_connect(void) {')
    end = source.index('/* ---- the data path ---- */', start)
    connect = source[start:end].replace('g_req.', 'g_join.')
    connect = connect.replace('  if (C.state != NW_STA_IDLE && C.state != NW_STA_SCANNING) return;',
                              '  if (C.state >= NW_STA_AUTH) { teardown(0, 0); C.state = NW_STA_IDLE; }')
    source = source[:start] + connect + source[end:]
    start = source.index('int nw_wifi_scan(')
    end = source.index('void nw_wifi_status_get(', start)
    source = source[:start] + '''/* Scans cannot replace an accepted join or its credentials. The worker owns
 * g_join until it finishes cancelling a running firmware scan. */
int nw_wifi_scan_frequencies(const uint8_t *ssid, size_t len, const uint32_t *frequencies, unsigned count) {
  if (len > 32 || (len && !ssid) || count > ScanFrequenciesMax || (count && !frequencies)) return -1;
  lock();
  if (g_req.kind != REQ_NONE || g_connect_waits) { unlock(); return -2; }
  g_scan_pending = 1; g_scan_directed = len != 0; g_scan_ssid_len = len;
  memset(g_scan_ssid, 0, sizeof g_scan_ssid);
  if (len) memcpy(g_scan_ssid, ssid, len);
  g_scan_frequency_count = count;
  if (count) memcpy(g_scan_frequencies, frequencies, count * sizeof(*frequencies));
  unlock(); return 0;
}
int nw_wifi_scan(const uint8_t *ssid, size_t len) { return nw_wifi_scan_frequencies(ssid, len, 0, 0); }
int nw_wifi_connect(const uint8_t *ssid, size_t len, const uint8_t *bssid, const char *pass, size_t plen) {
  if (!ssid || !len || len > 32 || plen > 64 || (pass && plen < 8)) return -1;
  lock(); memset(&g_req, 0, sizeof g_req); g_req.kind = REQ_CONNECT;
  g_req.ssid_len = len; memcpy(g_req.ssid, ssid, len);
  g_req.has_bssid = bssid != 0; if (bssid) memcpy(g_req.bssid, bssid, 6);
  g_req.has_pass = pass != 0; g_req.pass_len = pass ? plen : 0;
  if (pass) memcpy(g_req.pass, pass, plen);
  g_scan_pending = 0; unlock(); return 0;
}
void nw_wifi_disconnect(void) {
  lock(); memset(&g_req, 0, sizeof g_req); g_req.kind = REQ_DISCONNECT;
  g_scan_pending = 0; unlock();
}
''' + source[end:]
    start = source.index('void nw_sta_run(void) {')
    end = source.index('/* The firmware\'s beacon miss', start)
    source = source[:start] + '''void nw_sta_run(void) {
  /* Do not discard requests before add_interface has completed. Never let
   * another CPU mutate the join snapshot while the worker uses it. */
  if (!g_vif) return;
  struct join_request request; u8 ssid[32], len = 0; int scan = 0;
  uint32_t frequencies[ScanFrequenciesMax]; unsigned frequency_count = 0;
  lock(); request = g_req; memset(&g_req, 0, sizeof g_req);
  if (request.kind == REQ_NONE && !g_connect_waits && g_scan_pending) {
    scan = 1; len = g_scan_directed ? g_scan_ssid_len : 0;
    memcpy(ssid, g_scan_ssid, sizeof ssid);
    frequency_count = g_scan_frequency_count;
    if (frequency_count) memcpy(frequencies, g_scan_frequencies, frequency_count * sizeof(*frequencies));
    g_scan_pending = 0;
  }
  unlock();
  if (request.kind == REQ_DISCONNECT) {
    g_connect_waits = 0; memset(&g_join, 0, sizeof g_join);
    if (C.state >= NW_STA_AUTH) teardown(0, 0);
    C.state = NW_STA_IDLE;
  } else if (request.kind == REQ_CONNECT) {
    g_join = request;
    if (g_scan_running) {
      if (!g_connect_waits) {
        g_connect_waits = 1;
        lx_log(6, "wifi: accepted join cancels the running scan");
        g_ops->cancel_hw_scan(g_hw, g_vif);
      }
    } else { g_connect_waits = 0; start_connect(); memset(&g_join, 0, sizeof g_join); }
  } else if (scan) do_scan(len ? ssid : 0, len, frequencies, frequency_count);
  memset(&request, 0, sizeof request);
  if (g_connect_waits && !g_scan_running) {
    g_connect_waits = 0; start_connect(); memset(&g_join, 0, sizeof g_join);
  }
  send_queued();
}
''' + source[end:]
    replace('  g_req.kind = REQ_SCAN; g_scan_directed = 0;',
            '  lock(); if (g_req.kind == REQ_NONE) { g_scan_pending = 1; g_scan_directed = 0; g_scan_frequency_count = 0; } unlock();')
    replace(
        'static struct txq_item *g_txq_head, *g_txq_tail; static unsigned g_txq_n;',
        'static struct txq_item *g_txq_head, *g_txq_tail; static unsigned g_txq_n;\n'
        'static volatile unsigned g_dbg_sendq, g_dbg_tx_eth, g_dbg_tx_eth_done, g_dbg_tx_last_mc, g_dbg_hb;'
    )
    replace(
        'int nw_sta_tx_pending(void) { return g_txq_n != 0; }',
        'int nw_sta_tx_pending(void) { return g_txq_n != 0; }\n'
        'void nw_wifi_sta_diag(unsigned *st, unsigned *txq, unsigned *sq, unsigned *te_in, unsigned *te_done, unsigned *hb, unsigned *mc) {\n'
        '  if (st) *st = (unsigned)C.state;\n'
        '  if (txq) *txq = __atomic_load_n(&g_txq_n, __ATOMIC_RELAXED);\n'
        '  if (sq) *sq = __atomic_load_n(&g_dbg_sendq, __ATOMIC_RELAXED);\n'
        '  if (te_in) *te_in = __atomic_load_n(&g_dbg_tx_eth, __ATOMIC_RELAXED);\n'
        '  if (te_done) *te_done = __atomic_load_n(&g_dbg_tx_eth_done, __ATOMIC_RELAXED);\n'
        '  if (hb) *hb = __atomic_load_n(&g_dbg_hb, __ATOMIC_RELAXED);\n'
        '  if (mc) *mc = __atomic_load_n(&g_dbg_tx_last_mc, __ATOMIC_RELAXED); }'
    )
    replace(
        'static void send_queued(void) {\n  for (;;) {',
        'static void send_queued(void) {\n  __atomic_fetch_add(&g_dbg_sendq, 1u, __ATOMIC_RELAXED);\n  for (;;) {'
    )
    replace(
        '  struct ieee80211_tx_control ctl = { .sta = is_multicast_ether_addr(e) ? 0 : C.sta };\n'
        '  C.last_tx = lx_now_ms(); g_ops->tx(g_hw, &ctl, skb); }',
        '  const int is_mc = is_multicast_ether_addr(e) ? 1 : 0;\n'
        '  struct ieee80211_tx_control ctl = { .sta = is_mc ? 0 : C.sta };\n'
        '  __atomic_store_n(&g_dbg_tx_last_mc, (unsigned)is_mc, __ATOMIC_RELAXED);\n'
        '  __atomic_fetch_add(&g_dbg_tx_eth, 1u, __ATOMIC_RELAXED);\n'
        '  C.last_tx = lx_now_ms(); g_ops->tx(g_hw, &ctl, skb);\n'
        '  __atomic_fetch_add(&g_dbg_tx_eth_done, 1u, __ATOMIC_RELAXED); }'
    )
    replace(
        'static void heartbeat(u64 now) {\n  if (now - C.hb_at < 1000) return;',
        'static void heartbeat(u64 now) {\n  __atomic_fetch_add(&g_dbg_hb, 1u, __ATOMIC_RELAXED);\n  if (now - C.hb_at < 1000) return;'
    )
    return source
