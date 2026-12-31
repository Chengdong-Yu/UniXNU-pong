// SPDX-License-Identifier: BSD-2-Clause-Patent
// The WiFi module's network side: the Ethernet interface the system routes through, the registry entries by which the wireless daemon and
// the network configuration find a wireless interface, and the Apple80211 requests (ioctls on that interface) the daemon uses to scan,
// join and read state. Nothing here talks to the radio: it calls the module's station interface (nw_abi.h) and turns what it answers into
// the structures the system's wireless framework reads.
//
// Layouts below are those the framework reads and writes; where a field's meaning is not known it is left zero. Every request is written
// to the log (type, direction, length) and a request that is not handled is refused, so which ones the framework needs shows in the log.
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <IOKit/IOService.h>
#include <IOKit/IORegistryEntry.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/OSAtomic.h>
#include <libkern/c++/OSData.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSerialize.h>
#include <sys/kern_event.h>
#include <sys/socket.h>
#include <sys/sockio.h>
#include <net/ethernet.h>
#include <net/if.h>
#include <net/if_media.h>
#include <net/if_ether.h>
#include <net/kpi_interface.h>
extern "C" {
#include <net/bpf.h>
}
#include <net/if_types.h>
#include <netinet/in.h>
#include <sys/kpi_mbuf.h>
#include <kern/locks.h>
#include <kern/clock.h>
#include <kern/thread.h>
#include <kern/thread_call.h>
#include <sys/systm.h>
#include <pexpert/pexpert.h>
#include <stdarg.h>
#include "nw_abi.h"

extern "C" unsigned nw_wifi_channel_list(unsigned *, unsigned);
extern "C" void native_wifi_logf(int level, const char *fmt, ...);
extern "C" void pong_wifi_wake(void);   // WifiProbe.cpp: the WiFi thread sends the queued frame now
extern "C" void pong_wifi_get_diag(uint32_t *ticks, uint32_t *phase, uint32_t *irq, uint32_t *wk, uint32_t *msi);
extern "C" void pong_wifi_get_msi_diag(uint32_t *parf_st, uint32_t *parf_mk, uint32_t *dbi_st, uint32_t *dbi_en, uint32_t *msi_lo, uint32_t *msi_ram, uint32_t *wb);
extern "C" void nw_wifi_sta_diag(uint32_t *st, uint32_t *txq, uint32_t *sq, uint32_t *te_in, uint32_t *te_done, uint32_t *hb, uint32_t *mc);
extern "C" void nw_wifi_tx_reasons(char *out, int n);
extern "C" void nw_wifi_rx_state(char *out, int n);
extern "C" void nw_wifi_ring_state(char *out, int n);
extern "C" unsigned nw_wifi_rx_last_csum;
extern "C" void nw_wifi_link_rate_info(unsigned *rate_mbps, unsigned *mcs);
extern "C" int nw_wifi_tx_edge(const uint8_t *eth, size_t len, int *wake_needed);
extern "C" volatile unsigned int nw_wifi_step_stage;
extern "C" volatile uint64_t nw_wifi_where[4];
#if PONG_WIFI_MACOS
extern "C" ifnet_t pong_macos_wifi_ifnet(void);
extern "C" void pong_macos_wifi_link(bool);
extern "C" bool pong_macos_wifi_input(mbuf_t);
extern "C" int nw_wifi_scan_frequencies(const uint8_t *, size_t, const uint32_t *, unsigned);
#endif

#define SIOCSA80211 0x802869c8UL   // _IOW('i', 200, struct apple80211req)
#define SIOCGA80211 0xc02869c9UL   // _IOWR('i', 201, struct apple80211req)

// (the header declares it without C linkage; the symbol is the C one)
extern "C" int pong_kev_post(struct kev_msg *) __asm__("_kev_post_msg");

namespace {

struct apple80211req {
  char req_if_name[16];
  int32_t req_type;
  int32_t req_val;
  uint32_t req_len;
  user_addr_t req_data __attribute__((aligned(8)));
};

// request types
enum {
  kSsid = 1, kAuthType = 2, kCipherKey = 3, kChannel = 4, kPowerSave = 5, kTxPower = 7, kRate = 8, kBssid = 9, kScanReq = 10, kScanResult = 11,
  kCardCaps = 12, kState = 13, kPhyMode = 14, kOpMode = 15, kRssi = 16, kNoise = 17, kPower = 19, kAssociate = 20, kAssociateResult = 21,
  kDisassociate = 22, kSupportedChannels = 27, kLocale = 28, kDeauth = 29, kDriverVersion = 43, kHardwareVersion = 44, kCountryCode = 51,
  kRadioInfo = 54, kMcs = 57, kWowEnabled = 70, kVirtualRole = 96, kVirtualParent = 97, kScanReqMultiple = 86, kScanCacheClear = 90, kCurrentNetwork = 103, kChannelsInfo = 207, kHwSupportedChannels = 254,
  kAbortScan = 382, kVirtualIfState = 503, kDeviceTypeInDhcpAllow = 552, kProtocolCleanupComplete = 560, kConnectionId = 563,
};
// events
enum { kEvPowerChanged = 1, kEvSsidChanged = 2, kEvBssidChanged = 3, kEvLinkChanged = 4, kEvAssocDone = 9, kEvScanDone = 10 };
// results of an association, as the framework numbers them
enum { kAssocPending = 0, kAssocOk = 1, kAssocFailed = 2, kAssocTimeout = 9, kAssocBadKey = 21 };

struct channel { uint32_t version, channel, flags; };
struct channels_list { uint32_t version, count; channel list[401]; uint32_t unused; };           // 4824 bytes
struct scan_result {
  uint32_t version; channel ch; uint16_t noise_known; int16_t noise, snr, rssi; uint16_t beacon_interval, capability; uint8_t bssid[6];
  uint8_t rate_count, unused0; uint32_t rates[15]; uint8_t ssid_length, ssid[32], unused1[3]; uint32_t age_ms; uint8_t flags, unused2;
  uint16_t elements_length;
#if PONG_WIFI_MACOS
  uint8_t elements[2048], reserved[68];
  uint64_t timestamp;
  uint8_t tail[16];
#else
  uint8_t elements[1024];
#endif
};
struct assoc_request {                                                                            // 592 bytes
  uint32_t version; uint16_t mode, auth_lower, auth_upper, unused0; uint32_t ssid_length; uint8_t ssid[32]; uint8_t bssid[6], unused1[2];
  uint32_t key_version, key_length, key_cipher; uint16_t key_flags, key_index; uint8_t key[64]; uint8_t rest[0x250 - 0x88];
};
// Native 22H374 IO80211 __performAssociation sends 0x384 bytes. Unlike
// the older 0x250 layout its lower/upper authentication fields are 32-bit.
// Decoding it as the legacy layout reads auth_upper as the SSID length.
struct assoc_request24 {
  uint32_t version; uint16_t mode, unused0; uint32_t auth_lower, auth_upper;
  uint32_t ssid_length; uint8_t ssid[32], bssid[6], unused1[2];
  uint32_t key_version, key_length, key_cipher; uint16_t key_flags, key_index;
  uint8_t key[64], rest[0x384-0x8c];
};
static_assert(sizeof(assoc_request24)==0x384 &&
  __builtin_offsetof(assoc_request24,ssid_length)==0x10 &&
  __builtin_offsetof(assoc_request24,bssid)==0x34 &&
  __builtin_offsetof(assoc_request24,key)==0x4c,"22H374 association ABI");
struct link_event { uint8_t down, unused0[3]; int32_t rssi; uint16_t snr, noise; uint8_t unused1[4]; uint8_t involuntary, unused2[3]; uint32_t reason, subreason; uint8_t unused3[4]; };
#if PONG_WIFI_MACOS
struct mac_assoc_event {
  uint8_t attempts[10][52];
  uint32_t reserved[2], reason, result, has_result;
  uint8_t join_addr[6], join_pad[2];
};
static_assert(sizeof(mac_assoc_event) == 0x224 && __builtin_offsetof(mac_assoc_event, result) == 0x214 &&
              __builtin_offsetof(mac_assoc_event, has_result) == 0x218 &&
              __builtin_offsetof(mac_assoc_event, join_addr) == 0x21c);
enum { kBssidChangeLinkDown = 2, kBssidChangeLinkUpJoin = 3 };
struct bssid_changed_event {
  uint32_t reserved[6];
  uint32_t reason;
};
static_assert(sizeof(bssid_changed_event) == 28 && __builtin_offsetof(bssid_changed_event, reason) == 0x18);
constexpr uint32_t MacAssociateBytes = 0x290;
static_assert(sizeof(scan_result) == 0x8e8 && __builtin_offsetof(scan_result, timestamp) == 0x8d0);
constexpr uint32_t MacNamedScanBytes = 0x14e8;
constexpr unsigned MaxScanFrequencies = 64;
static_assert(sizeof(((nw_bss_info *)0)->ie) == 2048, "nw_abi ie buffer mismatch");
#else
static_assert(sizeof(scan_result) == 1164);
#endif
static_assert(__builtin_offsetof(scan_result, ssid_length) == 0x60 && __builtin_offsetof(scan_result, age_ms) == 0x84 &&
              __builtin_offsetof(scan_result, elements) == 0x8c, "scan result layout");
static_assert(sizeof(assoc_request) == 592 && __builtin_offsetof(assoc_request, key) == 0x48, "association layout");
static_assert(sizeof(channels_list) == 4824, "channel list layout");
static_assert(sizeof(link_event) == 32, "link event layout");

#if PONG_WIFI_MACOS
bool gStationReady;
ifnet_t active_ifnet() { return pong_macos_wifi_ifnet(); }
#else
ifnet_t gIf;
ifnet_t active_ifnet() { return gIf; }
#endif
uint8_t gMac[6];
lck_grp_t *gGrp;
lck_mtx_t *gLock;
bool gPower = true;
bool gFailed;
bool gKeyed;   // the last join used a passphrase
uint32_t gRxFrames, gRxErrors;
uint32_t gRxNoBuffer, gRxChains, gRxLongest;   // frames dropped for want of a buffer, frames that took a chain, the longest frame
mbuf_t gRxHead, gRxTail, gRxSpare, gRxSpareParked;
uint32_t gRxPendingPackets, gRxPendingBytes, gRxBatches, gRxLargestBatch, gRxBulkAllocations;
bool gHwCsum = true;
uint32_t gRxCsumOk;
#if !PONG_WIFI_MACOS
int gRxLastError;
struct { unsigned count, kicks, cleared, longest; bool kicked; } gStall;   // input thread stalls (check_input)   // frames handed to the stack, refused ones and the last refusal
#endif
int gAssocResult = kAssocOk;
uint32_t gConnectionId = 1, gLastCleanedConnectionId;
uint32_t gVirtualIfState[5];
unsigned gScanCursor, gScanning;
thread_call_t gNotifications;
unsigned gPendingNotifications;
enum { NotifyPower=1, NotifyLinkDown=2 };
bool gUserJoin;   // the wireless daemon joined, left or switched the radio itself: the unattended test join steps aside
uint32_t gLogged[256 / 32];

void log(int level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
void log(int level, const char *fmt, ...) {
  char line[160]; va_list ap; va_start(ap, fmt); vsnprintf(line, sizeof line, fmt, ap); va_end(ap);
  native_wifi_logf(level, "%s", line);
}

// ---- events to the framework: class IEEE 802.11 (6), subclass 1, data starting with the interface name ----
void post_event(uint32_t code, const void *payload, size_t length) {
  ifnet_t interface = active_ifnet();
  if (!interface) return;
  char name[16]{};
  snprintf(name, sizeof(name), "%s%u", ifnet_name(interface), ifnet_unit(interface));
  struct kev_msg msg; memset(&msg, 0, sizeof msg);
  msg.vendor_code = KEV_VENDOR_APPLE; msg.kev_class = 6; msg.kev_subclass = 1; msg.event_code = code;
  msg.dv[0].data_length = sizeof(name); msg.dv[0].data_ptr = name;
  msg.dv[1].data_length = static_cast<uint32_t>(length); msg.dv[1].data_ptr = const_cast<void *>(payload);
  const auto error = pong_kev_post(&msg);
#if PONG_WIFI_MACOS
  if (code == kEvScanDone || code == kEvPowerChanged || error)
    log(6, "wifi-net: macOS event=%u len=%u networks=%d -> %d", code, (unsigned)length, nw_wifi_bss_count(), error);
#else
  (void)error;
#endif
}
// link state for the network configuration: the interface's flags and the stack's own link events
void post_link(bool up) {
#if PONG_WIFI_MACOS
  pong_macos_wifi_link(up);
#else
  if (!gIf) return;
  ifnet_set_flags(gIf, up ? IFF_RUNNING : 0, IFF_RUNNING);
  struct { struct net_event_data data; } payload; memset(&payload, 0, sizeof payload);
  payload.data.if_family = IFNET_FAMILY_ETHERNET; payload.data.if_unit = 0; snprintf(payload.data.if_name, sizeof payload.data.if_name, "en");
  struct kev_msg msg; memset(&msg, 0, sizeof msg);
  msg.vendor_code = KEV_VENDOR_APPLE; msg.kev_class = KEV_NETWORK_CLASS; msg.kev_subclass = KEV_DL_SUBCLASS; msg.event_code = up ? KEV_DL_LINK_ON : KEV_DL_LINK_OFF;
  msg.dv[0].data_length = sizeof payload; msg.dv[0].data_ptr = &payload;
  pong_kev_post(&msg);
#endif
}

void post_association_result(unsigned result) {
#if PONG_WIFI_MACOS
  mac_assoc_event event{};
  nw_wifi_status current{};
  nw_wifi_status_get(&current);
  memcpy(event.attempts[0], current.bssid, sizeof(current.bssid));
  memcpy(event.join_addr, current.bssid, sizeof(current.bssid));
  event.result = result;
  event.has_result = 1;
  post_event(kEvAssocDone, &event, sizeof(event));
#else
  (void)result;
  post_event(kEvAssocDone, nullptr, 0);
#endif
}

// Apple80211 commands own gLock. Network/socket event delivery may reenter
// interface queries and must run after that lock has been released. Keep
// only coalescible state notifications here; scan/join completions retain
// their existing explicit callbacks outside gLock.
void deliver_notifications(thread_call_param_t,thread_call_param_t) {
  for(;;) {
    lck_mtx_lock(gLock);
    const unsigned pending=gPendingNotifications;gPendingNotifications=0;
    lck_mtx_unlock(gLock);
    if(!pending)return;
    if(pending&NotifyLinkDown)post_link(false);
    if(pending&NotifyPower)post_event(kEvPowerChanged,nullptr,0);
  }
}
void notify_locked(unsigned events) {
  gPendingNotifications|=events;thread_call_enter(gNotifications);
}

// ---- what the module tells us ----
void on_scan_done() {
  lck_mtx_lock(gLock); gScanning = 0; gScanCursor = 0; lck_mtx_unlock(gLock);
  post_event(kEvScanDone, nullptr, 0);
}
// A scan answered from the cache finishes after the time a short scan takes: answered at once, the daemon asks again straight away.
thread_call_t gCachedScan;
void cached_scan_done(thread_call_param_t, thread_call_param_t) { on_scan_done(); }
#if PONG_WIFI_MACOS
void start_traffic_watch();
#endif
void on_connect_done(int result) {
  const unsigned association = result == NW_RES_OK ? kAssocOk : result == NW_RES_BAD_KEY ? kAssocBadKey : result == NW_RES_TIMEOUT ? kAssocTimeout : kAssocFailed;
  lck_mtx_lock(gLock);
  gAssocResult = association;
  lck_mtx_unlock(gLock);
  log(6, "wifi-net: join finished: module result %d", result);
  if (result == NW_RES_OK) { if (++gConnectionId == 0) gConnectionId = 1; post_link(true); }
  post_association_result(association);
  if (result == NW_RES_OK) {
#if PONG_WIFI_MACOS
    bssid_changed_event bev{}; bev.reason = kBssidChangeLinkUpJoin;
    post_event(kEvSsidChanged, nullptr, 0); post_event(kEvBssidChanged, &bev, sizeof bev);
#else
    post_event(kEvSsidChanged, nullptr, 0); post_event(kEvBssidChanged, nullptr, 0);
#endif
    nw_wifi_status st; nw_wifi_status_get(&st);
    link_event ev; memset(&ev, 0, sizeof ev); ev.rssi = st.signal_dbm; ev.noise = static_cast<uint16_t>(-95); ev.snr = static_cast<uint16_t>(st.signal_dbm + 95);
    post_event(kEvLinkChanged, &ev, sizeof ev);
#if PONG_WIFI_MACOS
    start_traffic_watch();
#endif
  }
}
void on_link_lost(int reason) {
  log(6, "wifi-net: link lost: reason %d", reason);
  post_link(false);
  link_event ev; memset(&ev, 0, sizeof ev); ev.down = 1; ev.involuntary = 1; ev.reason = static_cast<uint32_t>(reason);
  post_event(kEvLinkChanged, &ev, sizeof ev);
#if PONG_WIFI_MACOS
  bssid_changed_event bev{}; bev.reason = kBssidChangeLinkDown;
  post_event(kEvSsidChanged, nullptr, 0); post_event(kEvBssidChanged, &bev, sizeof bev);
#endif
}
// What the address configuration exchanges, as it crosses the interface: DHCP messages (type, transaction, offered address) and ARP, the first
// ones of each direction, and per-kind counts for the traffic line.
struct Kinds { uint32_t arp, ip4, dhcp, ip6, other; } gKindsIn, gKindsOut;
void note_frame(const uint8_t *e, size_t n, bool out) {
  Kinds &k = out ? gKindsOut : gKindsIn; const unsigned type = n >= 14 ? (e[12] << 8 | e[13]) : 0; const char *dir = out ? "out" : "in";
  if (type == 0x0806) {
    k.arp++; static unsigned shown[2];
    if (n >= 42 && shown[out]++ < 12) log(6, "wifi-net: arp %s op %u %u.%u.%u.%u asks %u.%u.%u.%u", dir, e[21], e[28], e[29], e[30], e[31], e[38], e[39], e[40], e[41]);
    return; }
  if (type == 0x86dd) { k.ip6++; return; }
  if (type != 0x0800 || n < 34) { k.other++; return; }
  k.ip4++; const uint8_t *ip = e + 14; const unsigned ihl = (ip[0] & 15) * 4;
  if (ip[9] != 17 || n < 14 + ihl + 8) return;
  const uint8_t *udp = ip + ihl; const unsigned sp = udp[0] << 8 | udp[1], dp = udp[2] << 8 | udp[3];
  if (!((sp == 67 || sp == 68) && (dp == 67 || dp == 68))) return;
  k.dhcp++; const uint8_t *b = udp + 8; const size_t bl = n - (b - e); unsigned msg = 0;
  for (size_t o = 240; bl >= 240 && o + 2 <= bl && b[o] != 255; o += b[o] ? 2 + b[o + 1] : 1) if (b[o] == 53 && o + 2 < bl) { msg = b[o + 2]; break; }
  static unsigned shown[2]; if (shown[out]++ < 24 && bl >= 240)
    log(6, "wifi-net: dhcp %s type %u xid %02x%02x%02x%02x flags %02x%02x to %02x:%02x:%02x:%02x:%02x:%02x yiaddr %u.%u.%u.%u", dir, msg, b[4], b[5], b[6], b[7], b[10], b[11],
        e[0], e[1], e[2], e[3], e[4], e[5], b[16], b[17], b[18], b[19]);
  // An offer or acknowledgement: the network settings the server hands out (mask, router, name servers, lease), to tell a server that
  // gives no IPv4 name server from a client that drops one.
  if (out || (msg != 2 && msg != 5)) return;
  char opts[124] = {}; int at = 0;   // fits the 160-byte log line
  for (size_t o = 240; o + 2 <= bl && b[o] != 255 && at >= 0 && at < static_cast<int>(sizeof opts) - 24; o += b[o] ? 2 + b[o + 1] : 1) {
    if (!b[o]) continue;
    const unsigned code = b[o], len = b[o + 1]; const uint8_t *v = b + o + 2;
    if (o + 2 + len > bl) break;
    if ((code == 1 || code == 3 || code == 6 || code == 54) && len >= 4)
      for (unsigned i = 0; i + 4 <= len && at < static_cast<int>(sizeof opts) - 24; i += 4)
        at += snprintf(opts + at, sizeof opts - at, " %u=%u.%u.%u.%u", code, v[i], v[i + 1], v[i + 2], v[i + 3]);
    else if (code == 51 && len == 4) at += snprintf(opts + at, sizeof opts - at, " 51=%u", v[0] << 24 | v[1] << 16 | v[2] << 8 | v[3]);
    else at += snprintf(opts + at, sizeof opts - at, " %u", code);
  }
  log(6, "wifi-net: dhcp %s type %u options%s", dir, msg, opts);
}
void free_rx_list(mbuf_t list) {
  while (list) {
    mbuf_t packet = list; list = mbuf_nextpkt(packet);
    mbuf_setnextpkt(packet, nullptr); mbuf_freem(packet);
  }
}
void age_rx_spares() {
  static uint32_t seen;
  const uint32_t batches = gRxBatches;
  if (batches == seen) free_rx_list(__atomic_exchange_n(&gRxSpareParked, static_cast<mbuf_t>(nullptr), __ATOMIC_ACQ_REL));
  seen = batches;
}
void flush_rx_batch() {
  const ifnet_t interface = active_ifnet();
  if (gRxHead && interface) {
    mbuf_t packets = gRxHead; const uint32_t count = gRxPendingPackets, bytes = gRxPendingBytes;
    gRxHead = gRxTail = nullptr; gRxPendingPackets = gRxPendingBytes = 0;
#if PONG_WIFI_MACOS
    const errno_t error = ifnet_input(interface, packets, nullptr);
    gRxBatches++; if (count > gRxLargestBatch) gRxLargestBatch = count;
    if (error) {
      gRxErrors += count;
      if (gRxErrors <= 8) log(4, "wifi-net: rx batch rejected count=%u err=%d", count, error);
    } else {
      ifnet_stat_increment_in(interface, count, bytes, 0);
      gRxFrames += count;
    }
#else
    struct ifnet_stat_increment_param inc{}; inc.packets_in = count; inc.bytes_in = bytes;
    const errno_t error = ifnet_input(interface, packets, &inc);
    gRxBatches++; if (count > gRxLargestBatch) gRxLargestBatch = count;
    if (error) { gRxErrors += count; gRxLastError = error; } else gRxFrames += count;
#endif
  } else if (gRxHead) {
    free_rx_list(gRxHead);
    gRxHead = gRxTail = nullptr; gRxPendingPackets = gRxPendingBytes = 0;
  }
  if (gRxSpare) {
    free_rx_list(__atomic_exchange_n(&gRxSpareParked, gRxSpare, __ATOMIC_ACQ_REL));
    gRxSpare = nullptr;
  }
}
mbuf_t allocate_rx(size_t length) {
  if (length <= 2048) {
    if (!gRxSpare) gRxSpare = __atomic_exchange_n(&gRxSpareParked, static_cast<mbuf_t>(nullptr), __ATOMIC_ACQ_REL);
    if (!gRxSpare) {
      unsigned chunks = 1;
      if (!mbuf_allocpacket_list(64, MBUF_DONTWAIT, 2048, &chunks, &gRxSpare)) gRxBulkAllocations++;
    }
    if (gRxSpare) {
      mbuf_t packet = gRxSpare; gRxSpare = mbuf_nextpkt(packet);
      mbuf_setnextpkt(packet, nullptr); return packet;
    }
  }
  mbuf_t packet = nullptr;
  if (mbuf_allocpacket(MBUF_DONTWAIT, length, nullptr, &packet)) return nullptr;
  return packet;
}
void apply_rx_csum(mbuf_t m, const uint8_t *frame, size_t held, size_t length, unsigned csum_ok) {
  if (!gHwCsum || !csum_ok || held < 34) return;
  const unsigned ethType = static_cast<unsigned>(frame[12]) << 8 | frame[13];
  if (ethType == 0x0800u) {
    const uint8_t *ip = frame + 14;
    const unsigned ihl = static_cast<unsigned>(ip[0] & 0x0fu) * 4u;
    const unsigned total = static_cast<unsigned>(ip[2]) << 8 | ip[3];
    const unsigned frag = (static_cast<unsigned>(ip[6]) << 8 | ip[7]) & 0x3fffu;
    if ((ip[0] >> 4) != 4u || ihl != 20u || frag != 0u || total < 20u || 14u + total > length) return;
    const uint8_t proto = ip[9];
    if (proto == 6u && total >= 40u) {
      mbuf_set_csum_performed(m, MBUF_CSUM_DID_IP | MBUF_CSUM_IP_GOOD | MBUF_CSUM_DID_DATA | MBUF_CSUM_PSEUDO_HDR, 0xffffu);
      gRxCsumOk++;
    } else if (proto == 17u && total >= 28u && held >= 42u && (frame[40] | frame[41]) != 0u) {
      mbuf_set_csum_performed(m, MBUF_CSUM_DID_IP | MBUF_CSUM_IP_GOOD | MBUF_CSUM_DID_DATA | MBUF_CSUM_PSEUDO_HDR, 0xffffu);
      gRxCsumOk++;
    } else {
      mbuf_set_csum_performed(m, MBUF_CSUM_DID_IP | MBUF_CSUM_IP_GOOD, 0u);
    }
  } else if (ethType == 0x86ddu && held >= 62u) {
    const uint8_t *ip6 = frame + 14;
    const unsigned plen = static_cast<unsigned>(ip6[4]) << 8 | ip6[5];
    const uint8_t nh = ip6[6];
    if ((ip6[0] >> 4) != 6u || 14u + 40u + plen > length) return;
    if ((nh == 6u && plen >= 20u) || (nh == 17u && plen >= 8u && (frame[60] | frame[61]) != 0u)) {
      mbuf_set_csum_performed(m, MBUF_CSUM_DID_DATA | MBUF_CSUM_PSEUDO_HDR, 0xffffu);
      gRxCsumOk++;
    }
  }
}
void on_rx(const uint8_t *eth, size_t length) {
  const ifnet_t interface = active_ifnet();
  if (!interface || length < 14) return;
  note_frame(eth, length, false);
  // Two bytes ahead of the Ethernet header put the IP header on a 4-byte boundary.
  enum : size_t { Align = 2 };
  mbuf_t m = allocate_rx(length + Align);
  if (!m && gRxHead) { flush_rx_batch(); m = allocate_rx(length + Align); }
  if (!m) { gRxNoBuffer++; return; }
  if (length > gRxLongest) gRxLongest = static_cast<uint32_t>(length);
  if (mbuf_next(m)) gRxChains++;
  size_t done = 0; bool first = true;
  for (mbuf_t n = m; n; n = mbuf_next(n)) {
    size_t room = mbuf_maxlen(n) - mbuf_leadingspace(n);
    if (first) { if (room < Align + 14) break; mbuf_setdata(n, static_cast<uint8_t *>(mbuf_datastart(n)) + mbuf_leadingspace(n) + Align, 0); room -= Align; }
    const size_t take = length - done < room ? length - done : room;
    memcpy(mbuf_data(n), eth + done, take); mbuf_setlen(n, take); done += take; first = false;
  }
  if (done != length) { gRxNoBuffer++; mbuf_freem(m); return; }
  mbuf_pkthdr_setlen(m, length);
  mbuf_pkthdr_setrcvif(m, interface);
  apply_rx_csum(m, static_cast<const uint8_t *>(mbuf_data(m)), mbuf_len(m), length, nw_wifi_rx_last_csum);
#if PONG_WIFI_MACOS
  bpf_tap_in(interface, DLT_EN10MB, m, nullptr, 0);
#endif
  mbuf_pkthdr_setheader(m, mbuf_data(m)); mbuf_adj(m, 14);
  mbuf_setnextpkt(m, nullptr);
  if (gRxTail) mbuf_setnextpkt(gRxTail, m); else gRxHead = m;
  gRxTail = m; gRxPendingPackets++; gRxPendingBytes += static_cast<uint32_t>(length);
  if (gRxPendingPackets >= 64) flush_rx_batch();
}
#if PONG_WIFI_MACOS
void log_mac_traffic() {
  const ifnet_t interface = active_ifnet();
  if (!interface) return;
  char text[64] = "none"; ifaddr_t *list = nullptr;
  if (!ifnet_get_address_list_family(interface, &list, AF_INET) && list) {
    if (list[0]) { struct sockaddr_in a; memset(&a, 0, sizeof a);
      if (!ifaddr_address(list[0], reinterpret_cast<struct sockaddr *>(&a), sizeof a)) { const uint8_t *b = reinterpret_cast<const uint8_t *>(&a.sin_addr); snprintf(text, sizeof text, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); } }
    ifnet_free_address_list(list); }
  struct ifnet_stats_param stats; memset(&stats, 0, sizeof stats); ifnet_stat(interface, &stats);
  log(6, "wifi-net: en0 flags=%#x addr=%s in=%llu out=%llu rx=%u err=%u", ifnet_flags(interface), text,
      static_cast<unsigned long long>(stats.packets_in), static_cast<unsigned long long>(stats.packets_out), gRxFrames, gRxErrors);
  uint32_t wt = 0, wp = 0, wi = 0, ww = 0, wm = 0;
  uint32_t ss = 0, txq = 0, sq = 0, te_in = 0, te_done = 0, hb = 0, mc = 0;
  pong_wifi_get_diag(&wt, &wp, &wi, &ww, &wm);
  nw_wifi_sta_diag(&ss, &txq, &sq, &te_in, &te_done, &hb, &mc);
  char txr[120] = {}, rxr[96] = {}, rgr[96] = {};
  nw_wifi_tx_reasons(txr, sizeof txr);
  nw_wifi_rx_state(rxr, sizeof rxr);
  nw_wifi_ring_state(rgr, sizeof rgr);
  log(6, "wifi-net: wk t=%u ph=%u irq=%u wk=%u msi=%u st=%u txq=%u sq=%u te=%u/%u mc=%u hb=%u", wt, wp, wi, ww, wm, ss, txq, sq, te_in, te_done, mc, hb);
  log(6, "wifi-net: tx %s", txr);
  log(6, "wifi-net: rx %s | %s", rxr, rgr);
  uint32_t pst = 0, pmk = 0, dst = 0, den = 0, mlo = 0, mram = 0, wb = 0;
  pong_wifi_get_msi_diag(&pst, &pmk, &dst, &den, &mlo, &mram, &wb);
  unsigned rmbps = 0, rmcs = 0; nw_wifi_link_rate_info(&rmbps, &rmcs);
  log(6, "wifi-net: msi pst=%#x pmk=%#x dst=%#x den=%#x lo=%#x ram=%#x wb=%u bt=%u mx=%u ba=%u csum=%u r=%u mcs=%u", pst, pmk, dst, den, mlo, mram, wb, gRxBatches, gRxLargestBatch, gRxBulkAllocations, gRxCsumOk, rmbps, rmcs);
  age_rx_spares();
  log(6, "wifi-net: wh s=%u k=%llu off=%#llx d=%llu ts=%llu", __atomic_load_n(&nw_wifi_step_stage, __ATOMIC_RELAXED),
      (unsigned long long)nw_wifi_where[0], (unsigned long long)nw_wifi_where[1],
      (unsigned long long)nw_wifi_where[2], (unsigned long long)nw_wifi_where[3]);
}
thread_call_t gTrafficTimer;
unsigned gTrafficTicks;
void traffic_tick(thread_call_param_t, thread_call_param_t) {
  nw_wifi_status st; nw_wifi_status_get(&st);
  if (st.state != NW_STA_UP) return;
  log_mac_traffic();
  if (++gTrafficTicks < 12 && gTrafficTimer) {
    uint64_t at; clock_interval_to_deadline(5000, kMillisecondScale, &at);
    thread_call_enter_delayed(gTrafficTimer, at);
  }
}
void start_traffic_watch() {
  if (!gTrafficTimer) gTrafficTimer = thread_call_allocate(traffic_tick, nullptr);
  if (!gTrafficTimer) return;
  gTrafficTicks = 0;
  uint64_t at; clock_interval_to_deadline(3000, kMillisecondScale, &at);
  thread_call_enter_delayed(gTrafficTimer, at);
}
#endif
const struct nw_wifi_events gEvents = { on_scan_done, on_connect_done, on_link_lost, on_rx };

// ---- the interface ----
int transmit(mbuf_t m) {
  int result = 0;
  size_t length = mbuf_pkthdr_len(m);
  nw_wifi_status st;
  nw_wifi_status_get(&st);
  if (st.state != NW_STA_UP) {
    mbuf_freem(m);
    return 0;
  }
  if (length >= 14 && length <= 2000) {
    uint8_t scratch[2000];
    const uint8_t *frame = nullptr;
    if (mbuf_len(m) >= length) {
      frame = static_cast<const uint8_t *>(mbuf_data(m));
    } else {
      result = mbuf_copydata(m, 0, length, scratch);
      frame = scratch;
    }
    if (!result) {
      note_frame(frame, length, true);
      int wakeNeeded = 1;
      if (nw_wifi_tx_edge(frame, length, &wakeNeeded)) {
        static uint32_t dropped;
        const uint32_t n = __atomic_add_fetch(&dropped, 1u, __ATOMIC_RELAXED);
        if (n <= 5u || (n & 255u) == 0u) log(6, "wifi-net: TX queue full, dropped=%u", n);
        // Never return ENOBUFS/EPERM from outputPacket(): Darwin aborts DHCP/DNS/TCP sockets on transient bursts.
        result = 0;
      } else {
        if (ifnet_t interface = active_ifnet()) ifnet_stat_increment_out(interface, 1, static_cast<uint32_t>(length), 0);
        if (wakeNeeded) pong_wifi_wake();
      }
    }
  } else {
    result = EMSGSIZE;
  }
  mbuf_freem(m);
  return result;
}
#if !PONG_WIFI_MACOS
errno_t if_output(ifnet_t, mbuf_t m) {
  transmit(m);
  return 0;
}
void if_event_stub(ifnet_t, const struct kev_msg *) {}
#endif

// ---- Apple80211 ----
void fill_channel(channel &c, uint32_t mhz) {
  c.version = 1;
#if PONG_WIFI_MACOS
  if (mhz >= 5955 && mhz <= 7115) { c.channel = (mhz - 5950) / 5; c.flags = 0x2 | 0x2000; }
  else if (mhz == 5935) { c.channel = 2; c.flags = 0x2 | 0x2000; }
  else
#endif
  if (mhz >= 4900) { c.channel = (mhz - 5000) / 5; c.flags = 0x2 | 0x10; } else { c.channel = mhz == 2484 ? 14 : (mhz - 2407) / 5; c.flags = 0x2 | 0x8; }
}
void fill_result(scan_result &r, const nw_bss_info &b, size_t requestBytes) {
  memset(&r, 0, sizeof r); r.version = 1; fill_channel(r.ch, b.freq_mhz); r.noise_known = 1; r.noise = -95; r.rssi = b.signal_dbm; r.snr = b.signal_dbm + 95;
  r.beacon_interval = b.beacon_int; r.capability = b.caps; memcpy(r.bssid, b.bssid, 6); r.ssid_length = b.ssid_len; memcpy(r.ssid, b.ssid, 32);
  r.age_ms = b.age_ms;
  const size_t elementOffset = __builtin_offsetof(scan_result, elements);
  const size_t room = requestBytes > elementOffset ? requestBytes - elementOffset : 0;
  const size_t actual = b.ie_len < sizeof(b.ie) ? b.ie_len : sizeof(b.ie);
  r.elements_length = static_cast<uint16_t>(actual < room ? actual : room);
  memcpy(r.elements, b.ie, r.elements_length);
#if PONG_WIFI_MACOS
  uint64_t now;
  absolutetime_to_nanoseconds(mach_continuous_time(), &now);
  const uint64_t age = uint64_t(b.age_ms) * 1000000;
  r.timestamp = now > age ? now - age : 0;
#endif
  r.rate_count = 0;
}
int copy_out(const apple80211req &rq, const void *src, size_t size, bool kernel = false) {
  if (rq.req_len == 0 || !rq.req_data) return EINVAL;
  const size_t n = rq.req_len < size ? rq.req_len : size;
  if (kernel) { memcpy(reinterpret_cast<void *>(rq.req_data), src, n); return 0; }
  return copyout(src, rq.req_data, n);
}
// A get that gives no buffer takes a single value in req_val; one with a buffer gets {version, value}.
int answer_value(apple80211req &rq, uint32_t value, bool kernel = false) {
  if (rq.req_len == 0 || !rq.req_data) { rq.req_val = static_cast<int32_t>(value); return 0; }
  const uint32_t w[2] = { 1, value }; return copy_out(rq, w, sizeof w, kernel);
}
// The raw bytes, their length in req_len.
int answer_bytes(apple80211req &rq, const void *src, uint32_t size, bool kernel = false) {
  if (!rq.req_data) return EINVAL;
  const uint32_t n = rq.req_len < size ? rq.req_len : size; rq.req_len = size;
  if (kernel) { memcpy(reinterpret_cast<void *>(rq.req_data), src, n); return 0; }
  return copyout(src, rq.req_data, n);
}
int copy_in(const apple80211req &rq, void *dst, size_t size, bool kernel = false) {
  if (!rq.req_data) return EINVAL;
  memset(dst, 0, size);
  const size_t n = rq.req_len < size ? rq.req_len : size;
  if (kernel) { memcpy(dst, reinterpret_cast<const void *>(rq.req_data), n); return 0; }
  return copyin(rq.req_data, dst, n);
}
unsigned gResultsShown;
#if PONG_WIFI_MACOS
uint32_t scanWord(const uint8_t *at) {
  uint32_t value;
  memcpy(&value, at, sizeof(value));
  return value;
}

unsigned macScanFrequencies(const uint8_t *buffer, unsigned bytes, unsigned listOffset,
                            uint32_t (&frequencies)[MaxScanFrequencies]) {
  if(bytes < listOffset)return 0;
  const unsigned count = scanWord(buffer + listOffset - sizeof(uint32_t));
  if(count > 128 || count > (bytes - listOffset) / sizeof(channel))return 0;
  unsigned used = 0;
  for(unsigned index = 0; index < count; ++index) {
    const uint8_t *entry = buffer + listOffset + index * sizeof(channel);
    const unsigned number = scanWord(entry + 4), flags = scanWord(entry + 8);
    uint32_t frequency = 0;
    if((flags & 8) && number >= 1 && number <= 14)
      frequency = number == 14 ? 2484 : 2407 + 5 * number;
    else if((flags & 16) && number >= 1 && number <= 196)
      frequency = 5000 + 5 * number;
    else if((flags & 0x2000) && number >= 1 && number <= 233)
      frequency = number == 2 ? 5935 : 5950 + 5 * number;
    if(!frequency)continue;
    unsigned existing = 0;
    while(existing < used && frequencies[existing] != frequency)++existing;
    if(existing == used) {
      if(used == MaxScanFrequencies)return 0;
      frequencies[used++] = frequency;
    }
  }
  return used;
}
#endif
// The regulatory country as the access points announce it (802.11d: the Country element, id 7, of the strongest network that has one), else "XX".
void country(char cc[3], nw_bss_info &b) {
  cc[0] = 'X'; cc[1] = 'X'; cc[2] = 0; int best = -200;
  for (int i = 0, n = nw_wifi_bss_count(); i < n; ++i) {
    if (nw_wifi_bss_get(i, &b) || b.signal_dbm <= best) continue;
    for (unsigned o = 0; o + 2 <= b.ie_len && o + 2 + b.ie[o + 1] <= b.ie_len; o += 2 + b.ie[o + 1])
      if (b.ie[o] == 7 && b.ie[o + 1] >= 2 && b.ie[o + 2] >= 'A' && b.ie[o + 2] <= 'Z' && b.ie[o + 3] >= 'A' && b.ie[o + 3] <= 'Z') {
        cc[0] = static_cast<char>(b.ie[o + 2]); cc[1] = static_cast<char>(b.ie[o + 3]); best = b.signal_dbm; break; }
  }
}
int map_state(unsigned s) { switch (s) { case NW_STA_SCANNING: return 1; case NW_STA_AUTH: return 2; case NW_STA_ASSOC: case NW_STA_KEYS: return 3; case NW_STA_UP: return 4; default: return 0; } }

int apple80211(bool set, apple80211req &rq, bool kernel = false) {
  if (gFailed && (set || rq.req_type != kPower)) return ENETDOWN;
  nw_wifi_status st; nw_wifi_status_get(&st);
  const int type = rq.req_type;
  // (not on the stack: the largest answer is 4824 bytes)
  struct Out { union { uint8_t raw[5120]; channels_list chans; scan_result res; }; nw_bss_info bss; };
  Out *outp = static_cast<Out *>(IOMallocData(sizeof(Out)));
  if (!outp) return ENOMEM;
  memset(outp, 0, sizeof(Out));
  struct Free { Out *p; ~Free() { IOFreeData(p, sizeof(Out)); } } freeOut{outp};
  Out &out = *outp;
  uint32_t *w = reinterpret_cast<uint32_t *>(out.raw);
  if (set) {
    switch (type) {
    case kPower: { uint32_t in[6]; if(rq.req_len<12)return EINVAL; if (copy_in(rq, in, sizeof in, kernel)) return EFAULT; gUserJoin = true; gPower = in[2] != 0; log(6, "wifi-net: power set %u", in[2]); if (!gPower) {nw_wifi_disconnect();pong_wifi_wake();} notify_locked(NotifyPower); return 0; }
    case kScanReq: case kScanReqMultiple: {
      if(!gPower)return ENETDOWN;
      if(rq.req_len<20)return EINVAL;
#if PONG_WIFI_MACOS
      constexpr unsigned ChannelEntries = 128;
      const bool multiple = type == kScanReqMultiple;
      const unsigned scanTypeOffset = multiple ? 0x200 : 0x34;
      if (rq.req_len < scanTypeOffset + sizeof(uint32_t)) return EINVAL;
      const unsigned listOffset = multiple ? 0x214 : 0x48;
      const unsigned copied = listOffset + ChannelEntries * sizeof(channel);
      if(copy_in(rq, out.raw, copied, kernel))return EFAULT;
      uint32_t ssidLength = 0;
      const uint8_t *ssid = nullptr;
      if(multiple) {
        const unsigned count = scanWord(out.raw + 8);
        if(count > 10)return EINVAL;
        unsigned named = 0, wildcard = 0, singleLen = 0;
        const uint8_t *singleSsid = nullptr;
        for(unsigned index = 0; index < count; ++index) {
          const auto *record = out.raw + 0x0c + index * 40;
          const unsigned length = scanWord(record + 4);
          if(length > 32)return EINVAL;
          if(!length) { ++wildcard; continue; }
          singleLen = length; singleSsid = record + 8; ++named;
        }
        if(named == 1 && !wildcard) { ssidLength = singleLen; ssid = singleSsid; }
      } else {
        ssidLength = scanWord(out.raw + 16);
        ssid = out.raw + 20;
        if(ssidLength > 32 || rq.req_len < 20 + ssidLength)return EINVAL;
      }
      const unsigned scanType = scanWord(out.raw + scanTypeOffset);
      uint32_t frequencies[MaxScanFrequencies];
      const auto count = macScanFrequencies(out.raw, rq.req_len < copied ? rq.req_len : copied,
                                            listOffset, frequencies);
      static unsigned scanRequests;
      if (++scanRequests <= 16 || scanRequests % 64 == 0)
        log(6, "wifi-net: scan type=%u named=%u channels=%u cached=%d", scanType,
            unsigned(multiple), count, nw_wifi_bss_count());
      if(scanType == 3 && nw_wifi_bss_count() > 0) {
        bool anyFresh = false;
        for(int i = 0, n = nw_wifi_bss_count(); i < n; ++i) {
          if(!nw_wifi_bss_get(i, &out.bss) && out.bss.age_ms < 60000) { anyFresh = true; break; }
        }
        if(anyFresh || gScanning || st.state >= NW_STA_AUTH) {
          gScanCursor = 0;
          return 0;
        }
      }
#else
      uint8_t buf[0x80]; if (copy_in(rq, buf, sizeof buf, kernel)) return EFAULT;
      uint32_t ssidLength; memcpy(&ssidLength, buf + 16, 4); const uint8_t *ssid = buf + 20;
      if(ssidLength>32 || rq.req_len<20+ssidLength)return EINVAL;
#endif
      // Native discovery can ask again before the previous asynchronous
      // scan completes. Coalesce that request without resetting the result
      // cursor or replacing the station's accepted connection request.
      if(gScanning)return 0;
      // joining or joined: a scan takes the radio off channel for seconds and the access point's beacons and handshake frames are missed, so
      // the daemon gets the last results instead
      if (st.state >= NW_STA_AUTH && nw_wifi_bss_count() > 0) {
        if (!gCachedScan) gCachedScan = thread_call_allocate(cached_scan_done, nullptr);
        if (!gCachedScan) return ENOMEM;
        static unsigned answered; if (++answered <= 8 || answered % 64 == 0) log(6, "wifi-net: scan %u while joined: answered from the cache", answered);
        gScanning = 1; gScanCursor = 0; gResultsShown = 24; uint64_t at; clock_interval_to_deadline(100, kMillisecondScale, &at); thread_call_enter_delayed(gCachedScan, at); return 0; }
      gScanning = 1; gScanCursor = 0; gResultsShown = 0;
#if PONG_WIFI_MACOS
      if(nw_wifi_scan_frequencies(ssidLength?ssid:nullptr,ssidLength,frequencies,count)){gScanning=0;return EBUSY;}
#else
      if(nw_wifi_scan(ssidLength?ssid:nullptr,ssidLength)){gScanning=0;return EBUSY;}
#endif
      pong_wifi_wake();return 0; }
    case kAssociate: {
      if(!gPower)return ENETDOWN;
      assoc_request24 a={};
      const bool wideAuth=rq.req_len==sizeof(assoc_request24)
#if PONG_WIFI_MACOS
        || rq.req_len==MacAssociateBytes
#endif
        ;
      size_t keyOffset;
      if(wideAuth) {
        if(copy_in(rq,&a,sizeof(a),kernel))return EFAULT;
        keyOffset=__builtin_offsetof(assoc_request24,key);
      } else if(rq.req_len==sizeof(assoc_request)) {
        assoc_request legacy={};
        if(copy_in(rq,&legacy,sizeof(legacy),kernel))return EFAULT;
        a.version=legacy.version;a.mode=legacy.mode;
        a.auth_lower=legacy.auth_lower;a.auth_upper=legacy.auth_upper;
        a.ssid_length=legacy.ssid_length;memcpy(a.ssid,legacy.ssid,sizeof(a.ssid));
        memcpy(a.bssid,legacy.bssid,sizeof(a.bssid));
        a.key_version=legacy.key_version;a.key_length=legacy.key_length;a.key_cipher=legacy.key_cipher;
        a.key_flags=legacy.key_flags;a.key_index=legacy.key_index;
        memcpy(a.key,legacy.key,sizeof(a.key));memset(&legacy,0,sizeof(legacy));
        keyOffset=__builtin_offsetof(assoc_request,key);
      } else {
        log(6, "wifi-net: unsupported association layout: %u bytes", rq.req_len);
        return EINVAL;
      }
      if(a.version!=1 || !a.ssid_length || a.ssid_length>32 || a.key_length>64 ||
          rq.req_len<keyOffset+a.key_length) {memset(&a,0,sizeof(a));return EINVAL;}
      // The station implements open/WPA2-personal, not enterprise or SAE.
      // Preserve native failure for unsupported authentication, not an open join.
#if PONG_WIFI_MACOS
      if(a.key_length && !((a.key_cipher==6 && a.key_length==32) ||
                          (a.key_cipher==10 && a.key_length>=8 && a.key_length<=63))) {
        log(4, "wifi-net: join rejected unsupported cipher=%u key_len=%u auth=%u/%u",
            a.key_cipher, a.key_length, a.auth_lower, a.auth_upper);
        memset(&a,0,sizeof(a));return EOPNOTSUPP;
      }
#else
      if(a.auth_upper && a.auth_upper!=8) {memset(&a,0,sizeof(a));return EOPNOTSUPP;}
#endif
      const bool hasBssid = (a.bssid[0] | a.bssid[1] | a.bssid[2] | a.bssid[3] | a.bssid[4] | a.bssid[5]) != 0;
      const bool hasKey = a.key_length != 0 && a.key_length <= 64; char pass[65]; memset(pass, 0, sizeof pass); if (hasKey) memcpy(pass, a.key, a.key_length);
      // cipher 6: the daemon already derived the pairwise master key (32 bytes); the module takes it as 64 hex digits
      unsigned keyLength = a.key_length;
      if (hasKey && a.key_cipher == 6 && a.key_length == 32) { static const char hex[] = "0123456789abcdef"; for (int i = 0; i < 32; i++) { pass[2 * i] = hex[a.key[i] >> 4]; pass[2 * i + 1] = hex[a.key[i] & 15]; } keyLength = 64; }
      gAssocResult = kAssocPending; gUserJoin = true;
      log(6, "wifi-net: join: ssid length %u, bssid given %d, key length %u cipher %u", a.ssid_length, hasBssid, a.key_length, a.key_cipher);
      gKeyed = hasKey; int r = nw_wifi_connect(a.ssid, a.ssid_length, hasBssid ? a.bssid : nullptr, hasKey ? pass : nullptr, hasKey ? keyLength : 0);
      memset(pass, 0, sizeof pass); memset(&a, 0, sizeof a);
      if(!r)pong_wifi_wake();
      else gAssocResult=kAssocFailed;
      return r ? EINVAL : 0; }
    case kDisassociate: case kDeauth: gUserJoin = true; log(6, "wifi-net: leave"); nw_wifi_disconnect();pong_wifi_wake(); notify_locked(NotifyLinkDown); return 0;
    case kScanCacheClear: case kLocale: case kCountryCode: case kPowerSave: case kAuthType: case kCipherKey: case kAbortScan: return 0;
    case kVirtualIfState: {
      if (rq.req_len != sizeof gVirtualIfState || !rq.req_data) return EINVAL;
      uint32_t vif[5] = {};
      if (copy_in(rq, vif, sizeof vif, kernel)) return EFAULT;
      memcpy(gVirtualIfState, vif, sizeof gVirtualIfState);
      return 0;
    }
    case kProtocolCleanupComplete: {
      uint32_t id = 0;
      if (rq.req_len >= sizeof id && rq.req_data) {
        if (copy_in(rq, &id, sizeof id, kernel)) return EFAULT;
      } else {
        id = static_cast<uint32_t>(rq.req_val);
      }
      gLastCleanedConnectionId = id;
      return 0;
    }
    default: return EOPNOTSUPP;
    }
  }
  switch (type) {
  case kPower: w[0] = 1; w[1] = 1; w[2] = gPower ? 1 : 0; return copy_out(rq, w, 24, kernel);
  case kState: return answer_value(rq, static_cast<uint32_t>(gPower ? map_state(st.state) : 0), kernel);
  case kOpMode: return answer_value(rq, 1, kernel);   // station
  case kAuthType: w[0] = 1; w[1] = 1; w[2] = gKeyed ? (PONG_WIFI_MACOS ? 0x10 : 0x8) : 0; return copy_out(rq, w, 16, kernel);
  case kPowerSave: return answer_value(rq, 0, kernel);
  // en0 is the physical infrastructure station, not P2P/AWDL. A physical
  // interface has role zero and no virtual parent. These discovery queries
  // must not be confused with unsupported virtual-interface creation.
  case kVirtualRole: return answer_value(rq, 0, kernel);
  case kVirtualParent: return answer_bytes(rq, out.raw, 0, kernel);
  case kWowEnabled: return answer_value(rq, 0, kernel); // no WoW suspend path exposed
  case kCardCaps: {   // a bitmap, bit n in byte n / 8: AES, AES-CCM, power management, short slot and preamble, WPA2, WME, short guard interval at 20 MHz
#if PONG_WIFI_MACOS
    static const uint8_t has[] = { 1, 2, 3, 6, 9, 10, 13, 14, 17, 19, 22, 46, 48, 49, 75, 76 };
#else
    static const uint8_t has[] = { 2, 3, 6, 9, 10, 14, 17, 19 };
#endif
    for (uint8_t b : has) out.raw[b / 8] |= static_cast<uint8_t>(1u << (b % 8));
    // 22H374 asks for 19 capability bytes (older clients ask for 12).
    // Preserve that negotiated extent and zero unsupported extension bits;
    // truncating the newer bitmap to 12 makes interface discovery incomplete.
    const uint32_t bytes=rq.req_len>19?19:rq.req_len;
    return answer_bytes(rq, out.raw, bytes, kernel); }
  case kPhyMode: w[0] = 1; w[1] = 0x1 | 0x2 | 0x4 | 0x8 | 0x10 | 0x20 | 0x40; w[2] = st.state == NW_STA_UP ? 0x8 : 0; return copy_out(rq, w, 12, kernel);
  case kSsid: if (st.state < NW_STA_ASSOC) return ENOENT; return answer_bytes(rq, st.ssid, st.ssid_len, kernel);
  case kBssid: if (st.state < NW_STA_ASSOC) return ENOENT; return answer_bytes(rq, st.bssid, 6, kernel);
  case kChannel: if (st.state < NW_STA_AUTH) return ENOENT; w[0] = 1; fill_channel(*reinterpret_cast<channel *>(out.raw + 4), st.freq_mhz); return copy_out(rq, w, 16, kernel);
  case kRssi: case kNoise: {   // {version, radios, unit (0: dBm), per chain[4], aggregate, extension per chain[4], its aggregate}
    if (type == kRssi && st.state != NW_STA_UP) return ENOENT;
    const uint32_t v = static_cast<uint32_t>(type == kRssi ? static_cast<int32_t>(st.signal_dbm) : -95);
    w[0] = 1; w[1] = 1; w[2] = 0; for (int i = 3; i < 13; i++) w[i] = v; return copy_out(rq, w, 13 * 4, kernel); }
  case kRate: { unsigned mbps = 0; nw_wifi_link_rate_info(&mbps, nullptr); return answer_value(rq, st.state == NW_STA_UP ? (mbps ? mbps : 54) : 0, kernel); }
  case kTxPower: return answer_value(rq, 15, kernel);
  case kDriverVersion: case kHardwareVersion: { const char *v = type == kDriverVersion ? "nativewifi 1" : "QCA6490 (ath11k/WCN6855)"; strlcpy(reinterpret_cast<char *>(out.raw), v, 256); return copy_out(rq, out.raw, 256, kernel); }
  case kCountryCode: { char cc[3]; country(cc, out.bss); return answer_bytes(rq, cc, 3, kernel); }   // the two letters and a NUL (the daemon asks with a 3-byte buffer)
  case kAssociateResult: return answer_value(rq, static_cast<uint32_t>(gAssocResult), kernel);
  case kSupportedChannels: case kHwSupportedChannels: {
    out.chans.version = 1; unsigned n = 0;
    uint32_t frequencies[401];unsigned actual=nw_wifi_channel_list(frequencies,401);
    for(unsigned i=0;i<actual && n<401;i++){fill_channel(out.chans.list[n],frequencies[i]);out.chans.list[n].flags|=0x80;n++;}
    out.chans.count = n; return copy_out(rq, &out.chans, sizeof out.chans, kernel); }
  case kScanResult: {
    nw_bss_info &b = out.bss; const int count = nw_wifi_bss_count();
    unsigned skippedStale = 0;
    do {
      if (gScanCursor >= static_cast<unsigned>(count) || nw_wifi_bss_get(static_cast<int>(gScanCursor), &b)) {
        (void)skippedStale;
        gScanCursor = 0; return EIO;
      }
      ++gScanCursor;
#if PONG_WIFI_MACOS
      if (b.age_ms >= 60000) { ++skippedStale; continue; }
      break;
    } while (true);
#else
    } while (false);
#endif
    fill_result(out.res, b, rq.req_len);
    return copy_out(rq, &out.res, sizeof out.res, kernel); }
  case kCurrentNetwork: {
    if (st.state < NW_STA_ASSOC) return ENOENT;
    nw_bss_info &b = out.bss; const int count = nw_wifi_bss_count();
    for (int i = 0; i < count; i++) if (!nw_wifi_bss_get(i, &b) && !memcmp(b.bssid, st.bssid, 6)) { fill_result(out.res, b, rq.req_len); return copy_out(rq, &out.res, sizeof out.res, kernel); }
    return ENOENT; }
  case kMcs: { unsigned mcs = 0; nw_wifi_link_rate_info(nullptr, &mcs); return answer_value(rq, st.state == NW_STA_UP ? mcs : 0, kernel); }
  case kChannelsInfo: {
    const uint32_t hdr[4] = { 1, 0, 0, 0 };
    return copy_out(rq, hdr, sizeof hdr, kernel);
  }
  case kDeviceTypeInDhcpAllow: {
    if (rq.req_len == 0 || !rq.req_data) { rq.req_val = 0; return 0; }
    const uint32_t allow = 0;
    return copy_out(rq, &allow, sizeof allow, kernel);
  }
  case kConnectionId: {
    const uint32_t id = st.state == NW_STA_UP ? gConnectionId : 0;
    if (rq.req_len == 0 || !rq.req_data) { rq.req_val = static_cast<int32_t>(id); return 0; }
    return copy_out(rq, &id, sizeof id, kernel);
  }
  default: return EOPNOTSUPP;
  }
}

errno_t if_ioctl(ifnet_t, unsigned long cmd, void *data) {
  if(!gLock)return ENXIO;
  switch (cmd) {
  case SIOCGA80211: case SIOCSA80211: {
    apple80211req *rq = static_cast<apple80211req *>(data);
    if(!rq)return EINVAL;
    const uint32_t len = rq->req_len; const int32_t val = rq->req_val;
    const bool set=cmd==SIOCSA80211;
    // A user-page fault must not retain the driver state lock: scan/join
    // completions on the station worker need that lock too. The native
    // user-client tunnel already uses this copy-before/after-lock pattern.
#if PONG_WIFI_MACOS
    const uint32_t maximum = rq->req_type == kScanReqMultiple ? MacNamedScanBytes : 5120;
#else
    const uint32_t maximum = 5120;
#endif
    if(len>maximum || (len && !rq->req_data))return EINVAL;
    void *bytes=len?IOMallocZeroData(len):nullptr;
    if(len && !bytes)return ENOMEM;
    struct Buffer {void *p;size_t n;~Buffer(){if(p){bzero(p,n);IOFreeData(p,n);}}} buffer{bytes,len};
    if(set && len && copyin(rq->req_data,bytes,len))return EFAULT;
    apple80211req local=*rq;
    local.req_data=reinterpret_cast<user_addr_t>(bytes);
    lck_mtx_lock(gLock);
    int e=apple80211(set,local,true);
    // every request with its answer, for the first few hundred; then a type's first one only
    static unsigned shown; const int type = rq->req_type; const bool first = type >= 0 && type < 256 && !(gLogged[type / 32] & (1u << (type % 32)));
    if (type >= 0 && type < 256) gLogged[type / 32] |= 1u << (type % 32);
    if (shown < 300 || first) { ++shown; log(6, "wifi-net: request %u: type %d %s len %u val %d -> %d (len %u val %d)", shown, type, set ? "set" : "get", len, val, e, local.req_len, local.req_val); }
    lck_mtx_unlock(gLock);
    if(!e && !set && len) {
      const size_t n=local.req_len<len?local.req_len:len;
      if(n && copyout(bytes,rq->req_data,n))e=EFAULT;
    }
    rq->req_val=local.req_val;rq->req_len=local.req_len;
    return e;
  }
#if !PONG_WIFI_MACOS
  case SIOCGIFMEDIA: {
    struct ifmediareq *m = static_cast<struct ifmediareq *>(data);
    nw_wifi_status st; nw_wifi_status_get(&st);
    // the framework lists wireless interfaces by this media type
    m->ifm_current = IFM_IEEE80211 | IFM_AUTO; m->ifm_mask = 0; m->ifm_status = IFM_AVALID | (st.state == NW_STA_UP ? IFM_ACTIVE : 0);
    m->ifm_active = IFM_IEEE80211 | IFM_AUTO;
    const int requested=m->ifm_count;
    m->ifm_count = 1;
    // Darwin first asks for the count, then supplies ifm_ulist. Returning
    // count=1 without copying the entry leaves userspace's list uninitialized.
    if (requested > 0 && m->ifm_ulist) {
      const int medium=IFM_IEEE80211 | IFM_AUTO;
      return copyout(&medium, (user_addr_t)m->ifm_ulist, sizeof(medium));
    }
    return 0;
  }
  case SIOCSIFFLAGS: case SIOCSIFMTU: case SIOCADDMULTI: case SIOCDELMULTI: case SIOCSIFADDR: case SIOCSIFMEDIA: return 0;
#endif
  default: { static unsigned said; if (said++ < 16) log(6, "wifi-net: interface request %lx not handled", cmd); return EOPNOTSUPP; }
  }
}

// ---- registry entries (see the top of the file in the build: the classes are registered late) ----
}  // namespace

// 22H374's IO80211 library first binds through the interface user client.
// Its selector 0 tunnels the SAME Apple80211 requests as the socket path;
// refusing IOServiceOpen leaves modern CoreWiFi without a usable binding.
// Layout derived from the selected runtime, not an older IO80211 vtable.
struct Apple80211MethodRequest {
  uint32_t command, length;
  uint8_t bytes[0x3c00];
  apple80211req request;
};
static_assert(sizeof(Apple80211MethodRequest)==0x3c30 &&
              __builtin_offsetof(Apple80211MethodRequest,request)==0x3c08,
              "22H374 Apple80211 selector 0 layout");

class Pong80211UserClient : public IOUserClient {
  OSDeclareDefaultStructors(Pong80211UserClient);
#if PONG_WIFI_MACOS
  bool administrator = false;
#endif
  static uint32_t capacity(IOExternalMethodArguments *a) {
    return a->structureOutputDescriptor ? a->structureOutputDescriptorSize : a->structureOutputSize;
  }
  static bool output(IOExternalMethodArguments *a,const void *data,uint32_t bytes) {
    if(bytes>capacity(a))return false;
    if(a->structureOutputDescriptor) {
      // MIG supplies an unwired virtual descriptor for OOL requests.
      // writeBytes walks physical segments; it does not fault/wire pages.
      // Pair ownership locally and finish before returning to the caller.
      auto memory=a->structureOutputDescriptor;
      if(bytes) {
        IOReturn result=memory->prepare(kIODirectionIn);
        if(result!=kIOReturnSuccess)return false;
        const bool copied=memory->writeBytes(0,data,bytes)==bytes;
        memory->complete(kIODirectionIn);
        if(!copied)return false;
      }
      a->structureOutputDescriptorSize=bytes;
    } else {
      if(bytes && !a->structureOutput)return false;
      if(bytes)memcpy(a->structureOutput,data,bytes);
      a->structureOutputSize=bytes;
    }
    return true;
  }
public:
  bool initWithTask(task_t task,void *security,UInt32 type,OSDictionary *properties) override {
    if (type != 0 || !IOUserClient::initWithTask(task, security, type, properties)) return false;
#if PONG_WIFI_MACOS
    administrator = clientHasPrivilege(security, kIOClientPrivilegeAdministrator) == kIOReturnSuccess;
#endif
    return true;
  }
  IOReturn clientClose() override { terminate();return kIOReturnSuccess; }
  IOReturn externalMethod(uint32_t selector,IOExternalMethodArguments *a,
      IOExternalMethodDispatch *,OSObject *,void *) override {
    if(!a || a->scalarInputCount || a->scalarOutputCount)return kIOReturnBadArgument;
    const uint64_t inputBytes=a->structureInputDescriptor ?
        a->structureInputDescriptor->getLength() : a->structureInputSize;
    if(selector==1 || selector==7
#if PONG_WIFI_MACOS
       || selector==5
#endif
    ) {
      if(inputBytes || capacity(a)!=1)return kIOReturnBadArgument;
      // Standard ioctl tunnel implemented; Apple's separate fast-path is
      // not implemented. These describe this client, not radio abilities.
      const uint8_t supported=selector==1;
      return output(a,&supported,1)?kIOReturnSuccess:kIOReturnBadArgument;
    }
    if(selector!=0)return kIOReturnUnsupported;
    if(inputBytes!=sizeof(Apple80211MethodRequest) || capacity(a)>0x3c00 || !gLock)
      return kIOReturnBadArgument;
    auto packet=static_cast<Apple80211MethodRequest *>(IOMallocData(sizeof(Apple80211MethodRequest)));
    if(!packet)return kIOReturnNoMemory;
    struct Free {Apple80211MethodRequest *p;~Free(){
      auto bytes=reinterpret_cast<volatile uint8_t *>(p);
      for(size_t i=0;i<sizeof(*p);i++)bytes[i]=0;
      IOFreeData(p,sizeof(*p));}} release{packet};
    if(a->structureInputDescriptor) {
      // The native envelope is 15KiB, larger than MIG's in-band limit.
      // services88 read this descriptor without prepare(), which can reach
      // IOGMD's fatal "not wired for the IODMACommand" path. The pages
      // belong to this one request, never to the radio's DMA arena.
      auto memory=a->structureInputDescriptor;
      IOReturn result=memory->prepare(kIODirectionOut);
      if(result!=kIOReturnSuccess)return result;
      const bool copied=memory->readBytes(0,packet,sizeof(*packet))==sizeof(*packet);
      memory->complete(kIODirectionOut);
      if(!copied)return kIOReturnNotReadable;
    } else {
      if(!a->structureInput)return kIOReturnBadArgument;
      memcpy(packet,a->structureInput,sizeof(*packet));
    }
    char interfaceName[sizeof(packet->request.req_if_name)] = {};
    ifnet_t interface = active_ifnet();
    if (!interface) return kIOReturnNotReady;
    snprintf(interfaceName, sizeof(interfaceName), "%s%u", ifnet_name(interface), ifnet_unit(interface));
    if((packet->command!=SIOCGA80211 && packet->command!=SIOCSA80211) ||
       packet->length>sizeof(packet->bytes) ||
       strncmp(packet->request.req_if_name,interfaceName,sizeof(interfaceName)))
      return kIOReturnBadArgument;
    const bool set=packet->command==SIOCSA80211;
#if PONG_WIFI_MACOS
    if (set && !administrator) return kIOReturnNotPrivileged;
#endif
    const uint32_t outCapacity=capacity(a);
    // The library puts payload length at +4 and payload at +8. The copied
    // user pointer at +3c28 is never followed. Scalar GETs return req_val;
    // bind's version sanity query instead supplies a 256-byte output only.
    const bool scalar=!set && !packet->length && outCapacity==sizeof(uint32_t);
    apple80211req rq=packet->request;
    rq.req_len=scalar?0:(packet->length ? packet->length : (!set?outCapacity:0));
    if(!set && rq.req_len>outCapacity)return kIOReturnBadArgument;
    rq.req_data=rq.req_len?reinterpret_cast<user_addr_t>(packet->bytes):0;
    int result;
    {
      struct Guard {Guard(){lck_mtx_lock(gLock);}~Guard(){lck_mtx_unlock(gLock);}} guard;
      result=apple80211(set,rq,true);
    }
    static unsigned logged, scanLogged, errLogged, keyLogged;
    const bool scan = rq.req_type == kScanReq || rq.req_type == kScanReqMultiple || rq.req_type == kScanResult;
    const bool keyType = rq.req_type == kPower || rq.req_type == kCountryCode || rq.req_type == kChannelsInfo ||
                         rq.req_type == 85 || rq.req_type == 115 || rq.req_type == 469 || rq.req_type == 575;
    const bool interestingErr = result != 0 && result != 2;
    if(__atomic_fetch_add(&logged, 1, __ATOMIC_RELAXED)<96 ||
       (scan && __atomic_fetch_add(&scanLogged, 1, __ATOMIC_RELAXED)<64) ||
       (interestingErr && __atomic_fetch_add(&errLogged, 1, __ATOMIC_RELAXED)<128) ||
       (keyType && __atomic_fetch_add(&keyLogged, 1, __ATOMIC_RELAXED)<64) ||
       (set && (rq.req_type==kAssociate || rq.req_type==kCipherKey || rq.req_type==kAuthType)))log(6,"wifi-net: native client type %d %s bytes=%u -> %d",
        rq.req_type,set?"set":"get",packet->length,result);
    // IO80211's wrapper preserves these errno values; do not turn an
    // unsupported request or failed association into a successful result.
    if(result)return static_cast<IOReturn>(result);
    if(set)return output(a,nullptr,0)?kIOReturnSuccess:kIOReturnBadArgument;
    const uint32_t bytes=scalar?sizeof(rq.req_val):(rq.req_len<outCapacity?rq.req_len:outCapacity);
    return output(a,scalar?static_cast<const void *>(&rq.req_val):packet->bytes,bytes)?
        kIOReturnSuccess:kIOReturnBadArgument;
  }
};
OSDefineMetaClassAndStructors(Pong80211UserClient,IOUserClient);
#if PONG_WIFI_MACOS
extern "C" IOReturn pong_macos_wifi_client(IOService *provider, task_t task, void *security,
    UInt32 type, IOUserClient **out) {
  if (!out) return kIOReturnBadArgument;
  *out = nullptr;
  if (!__atomic_load_n(&gStationReady, __ATOMIC_ACQUIRE)) return kIOReturnNotReady;
  auto client = OSTypeAlloc(Pong80211UserClient);
  if (!client) return kIOReturnNoMemory;
  if (!client->initWithTask(task, security, type, nullptr)) {
    client->release();
    return kIOReturnNotPermitted;
  }
  if (!client->attach(provider)) {
    client->release();
    return kIOReturnError;
  }
  if (!client->start(provider)) {
    client->detach(provider);
    client->release();
    return kIOReturnError;
  }
  *out = client;
  return kIOReturnSuccess;
}

extern "C" int pong_macos_wifi_request(unsigned long command, void *request) {
  if (!__atomic_load_n(&gStationReady, __ATOMIC_ACQUIRE)) return ENXIO;
  return if_ioctl(nullptr, command, request);
}

extern "C" int pong_macos_wifi_tx(mbuf_t packet) {
  if (__atomic_load_n(&gStationReady, __ATOMIC_ACQUIRE)) return transmit(packet);
  mbuf_freem(packet);
  return ENETDOWN;
}
#else
class IO80211Controller : public IOService {OSDeclareDefaultStructors(IO80211Controller);};
OSDefineMetaClassAndStructors(IO80211Controller,IOService);
class IONetworkInterface : public IOService {OSDeclareDefaultStructors(IONetworkInterface);};
OSDefineMetaClassAndStructors(IONetworkInterface,IOService);
class IO80211Interface : public IONetworkInterface {
  OSDeclareDefaultStructors(IO80211Interface);
public:
  IOReturn newUserClient(task_t task,void *security,UInt32 type,OSDictionary *properties,IOUserClient **out) override {
    if(type!=0)return kIOReturnUnsupported;
    auto client=OSTypeAlloc(Pong80211UserClient);
    if(!client || !client->initWithTask(task,security,type,properties)) {
      OSSafeReleaseNULL(client);return kIOReturnNotPermitted;
    }
    if(!client->attach(this)){client->release();return kIOReturnError;}
    if(!client->start(this)){client->detach(this);client->release();return kIOReturnError;}
    *out=client;return kIOReturnSuccess;
  }
};
OSDefineMetaClassAndStructors(IO80211Interface,IONetworkInterface);

// InterfaceNamer uses the native IONetworkStack command dictionary even
// for an interface already attached/named in DLIL. Answer only a request
// for that actual object/unit. Do not acknowledge arbitrary properties or
// ask a userspace helper to invent an interface-completion marker.
static IOService *registeredWlan;
class IONetworkStackUserClient : public IOUserClient {
  OSDeclareDefaultStructors(IONetworkStackUserClient);
 public:
  IOReturn setProperties(OSObject *properties) APPLE_KEXT_OVERRIDE {
    if (clientHasPrivilege(current_task(), kIOClientPrivilegeAdministrator) != kIOReturnSuccess)
      return kIOReturnNotPrivileged;
    IOService *provider = getProvider();
    return provider ? provider->setProperties(properties) : kIOReturnNotReady;
  }
  IOReturn clientClose() APPLE_KEXT_OVERRIDE { terminate(); return kIOReturnSuccess; }
};
OSDefineMetaClassAndStructors(IONetworkStackUserClient, IOUserClient);
class IONetworkStack : public IOService {
  OSDeclareDefaultStructors(IONetworkStack);
 public:
  IOReturn setProperties(OSObject *properties) APPLE_KEXT_OVERRIDE {
    auto dictionary = OSDynamicCast(OSDictionary, properties);
    if (!dictionary) return kIOReturnBadArgument;
    auto command = OSDynamicCast(OSNumber, dictionary->getObject("IONetworkStackUserCommand"));
    const unsigned operation = command ? command->unsigned32BitValue() : 1u;
    if (operation > 2) return kIOReturnUnsupported;
    IOService *interface = __atomic_load_n(&registeredWlan, __ATOMIC_ACQUIRE);
    if (!interface || !gIf) return kIOReturnNotReady;
    // gIf is published only after the actual ifnet_attach(en0) succeeds.
    // This board never renames or detaches it behind the naming client.
    if (operation == 2) return kIOReturnSuccess;
    auto unit = OSDynamicCast(OSNumber, dictionary->getObject("IOInterfaceUnit"));
    if (!unit) return kIOReturnBadArgument;
    if (unit->unsigned32BitValue() != 0) return kIOReturnNoResources;
    auto identifier = OSDynamicCast(OSData, dictionary->getObject("IORegistryEntryID"));
    auto path = OSDynamicCast(OSString, dictionary->getObject("IOPathMatch"));
    bool selected = false;
    if (identifier) {
      if (identifier->getLength() != sizeof(uint64_t)) return kIOReturnBadArgument;
      uint64_t value = 0;memcpy(&value, identifier->getBytesNoCopy(), sizeof value);
      selected = value == interface->getRegistryEntryID();
    } else if (path && path->getLength() <= 4096) {
      IORegistryEntry *entry = IORegistryEntry::fromPath(path->getCStringNoCopy());
      selected = entry == interface;OSSafeReleaseNULL(entry);
    } else return kIOReturnBadArgument;
    return selected ? kIOReturnSuccess : kIOReturnNoDevice;
  }
  IOReturn newUserClient(task_t task, void *security, UInt32 type, OSDictionary *, IOUserClient **handler) APPLE_KEXT_OVERRIDE {
    if (type || !handler) return kIOReturnBadArgument;
    *handler = nullptr;
    IONetworkStackUserClient *client = OSTypeAlloc(IONetworkStackUserClient);
    if (!client || !client->initWithTask(task, security, type)) { OSSafeReleaseNULL(client); return kIOReturnNoMemory; }
    if (!client->attach(this)) { client->release(); return kIOReturnError; }
    if (!client->start(this)) { client->detach(this); client->release(); return kIOReturnError; }
    log(6, "wifi-net: the network stack was opened (type %u)", static_cast<unsigned>(type));
    *handler = client; return kIOReturnSuccess;
  }
};
OSDefineMetaClassAndStructors(IONetworkStack, IOService);

namespace {

IOService *publish(IOService *service, IOService *provider, const char *name) {
  if (!service || !service->attach(provider)) { OSSafeReleaseNULL(service); return nullptr; }
  service->setName(name);
  if (!service->start(provider)) { service->detach(provider); service->release(); return nullptr; }
  service->registerService();
  return service;
}
void publish_registry(const char *ifname) {
  IOService *platform = IOService::getPlatform();
  IO80211Controller *controller = OSTypeAlloc(IO80211Controller);
  IO80211Interface *wlan = OSTypeAlloc(IO80211Interface);
  if (!platform || !controller || !wlan || !controller->init() || !wlan->init()) { OSSafeReleaseNULL(controller); OSSafeReleaseNULL(wlan); log(3, "wifi-net: registry objects not made"); return; }
  if (OSData *mac = OSData::withBytes(gMac, 6)) { controller->setProperty("IOMACAddress", mac); mac->release(); }
  controller->setProperty("IOBuiltin", true);
  // This board already attached and named the real DLIL interface en0.
  // InterfaceNamer must not try to rename it through IONetworkStack.
  controller->setProperty("SelfNamed", true);
  controller = static_cast<IO80211Controller *>(publish(controller, platform, "PongWLANController"));
  if (!controller) { wlan->release(); log(3, "wifi-net: the controller did not start"); return; }
  wlan->setProperty("IOInterfaceName", ifname); wlan->setProperty("BSD Name", ifname); wlan->setProperty("IOInterfaceNamePrefix", "en");
  if (OSNumber *n = OSNumber::withNumber(static_cast<unsigned long long>(IFT_ETHER), 32)) { wlan->setProperty("IOInterfaceType", n); n->release(); }
  if (OSNumber *n = OSNumber::withNumber(0ULL, 32)) { wlan->setProperty("IOInterfaceUnit", n); n->release(); }
  if (OSData *mac = OSData::withBytes(gMac, 6)) {wlan->setProperty("IOMACAddress", mac);mac->release();}
  // IONetworkingFamily's public state contract: bit0 means DLIL
  // registration, not radio power, association or IP readiness. This path
  // is reached only after our actual ifnet_attach(en0) succeeded. Publish
  // it with BSD Name before the native InterfaceNamer matching callback.
  // The former userspace helper's SCDynamicStore completion/arrival writes
  // are not part of this kernel/native-client interface.
  if (!wlan->setProperty("IOInterfaceState", 1ULL, 32)) {
    wlan->release();controller->release();
    log(3,"wifi-net: registered interface state allocation failed");return;
  }
  wlan->setProperty("IOBuiltin", true); wlan->setProperty("IOPrimaryInterface", true); wlan->setProperty("IO80211InterfaceRole", "Infrastructure");
  wlan->setProperty("NativeSandboxGrantProcess","wifid,configd");
  wlan->setProperty("IOUserClientClass","Pong80211UserClient");
  IOService *published = publish(wlan, controller, "PongWLAN");
  if (!published) log(3, "wifi-net: the interface service did not start");
  else {
    published->retain();
    __atomic_store_n(&registeredWlan, published, __ATOMIC_RELEASE);
    wlan->release();
    // The native naming service becomes visible only after both the real
    // DLIL interface and its matching registry object exist.
    if (IONetworkStack *stack = OSTypeAlloc(IONetworkStack)) {
      if (!stack->init()) {stack->release();log(3, "wifi-net: network stack initialization failed");}
      else if (publish(stack, platform, "IONetworkStack")) stack->release();
      else log(3, "wifi-net: the network stack service did not start");
    }
  }
  controller->release();
}

// en0's IPv4 addresses and packet counts, for the log.
void log_traffic() {
  if (!gIf) return;
  char text[64] = "none"; ifaddr_t *list = nullptr;
  if (!ifnet_get_address_list_family(gIf, &list, AF_INET) && list) {
    if (list[0]) { struct sockaddr_in a; memset(&a, 0, sizeof a);
      if (!ifaddr_address(list[0], reinterpret_cast<struct sockaddr *>(&a), sizeof a)) { const uint8_t *b = reinterpret_cast<const uint8_t *>(&a.sin_addr); snprintf(text, sizeof text, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); } }
    ifnet_free_address_list(list); }
  struct ifnet_stats_param stats; memset(&stats, 0, sizeof stats); ifnet_stat(gIf, &stats);
  char tx[160]; nw_wifi_tx_reasons(tx, sizeof tx);
  log(6, "wifi-net: en0 address %s, packets in %llu out %llu; frames to the stack %u, refused %u (last %d)", text, static_cast<unsigned long long>(stats.packets_in),
      static_cast<unsigned long long>(stats.packets_out), gRxFrames, gRxErrors, gRxLastError);
  log(6, "wifi-net: tx %s", tx);
  log(6, "wifi-net: in arp %u ip4 %u dhcp %u ip6 %u other %u", gKindsIn.arp, gKindsIn.ip4, gKindsIn.dhcp, gKindsIn.ip6, gKindsIn.other);
  log(6, "wifi-net: out arp %u ip4 %u dhcp %u ip6 %u other %u", gKindsOut.arp, gKindsOut.ip4, gKindsOut.dhcp, gKindsOut.ip6, gKindsOut.other);
  log(6, "wifi-net: input stalls %u, kicks %u, cleared after a kick %u, longest %u s", gStall.count, gStall.kicks, gStall.cleared, gStall.longest);
  log(6, "wifi-net: rx no buffer %u, chained %u, longest frame %u", gRxNoBuffer, gRxChains, gRxLongest);
}

}  // namespace
#endif

// Install worker callbacks before nw_wifi_start. The interface and its MAC
// are published only after the real station is ready. RX already drops
// frames before gIf exists; those buffers remain owned by the station.
extern "C" void pong_wifi_net_flush_rx(void) { flush_rx_batch(); }

extern "C" bool pong_wifi_net_prepare(void) {
  { uint32_t hwCsum = 1; PE_parse_boot_argn("wifi-hw-csum", &hwCsum, sizeof hwCsum); gHwCsum = hwCsum != 0; }
  if (!gGrp) gGrp = lck_grp_alloc_init("pong-wifi-net", LCK_GRP_ATTR_NULL);
  if (!gGrp) return false;
  if (!gLock) gLock = lck_mtx_alloc_init(gGrp, LCK_ATTR_NULL);
  if (!gLock) return false;
  if (!gNotifications) gNotifications=thread_call_allocate(deliver_notifications,nullptr);
  if (!gNotifications) return false;
  nw_wifi_set_events(&gEvents);
  return true;
}

// Failure completes outstanding asynchronous requests; wifid must not wait
// indefinitely for scan/join events from a stopped firmware dispatcher.
extern "C" void pong_wifi_net_failed(void) {
  if (!gLock) return;
#if PONG_WIFI_MACOS
  __atomic_store_n(&gStationReady, false, __ATOMIC_RELEASE);
#endif
  lck_mtx_lock(gLock);
  __atomic_store_n(&gFailed,true,__ATOMIC_RELEASE); gPower = false;
  bool scanning = gScanning != 0;
  gScanning = 0; gScanCursor = 0; gAssocResult = kAssocFailed;
  if (gCachedScan) thread_call_cancel(gCachedScan);
  lck_mtx_unlock(gLock);
  post_link(false);
  if (!active_ifnet()) return;
  if (scanning) post_event(kEvScanDone, nullptr, 0);
  post_association_result(kAssocFailed);
  post_event(kEvPowerChanged, nullptr, 0);
}

// Called once the module has a station interface and a hardware address.
extern "C" void pong_wifi_net_start(const uint8_t mac[6]) {
#if PONG_WIFI_MACOS
  if (!pong_wifi_net_prepare()) { log(3, "wifi-net: event setup unavailable"); return; }
  memcpy(gMac, mac, sizeof(gMac));
  __atomic_store_n(&gStationReady, true, __ATOMIC_RELEASE);
  post_event(kEvPowerChanged, nullptr, 0);
  log(6, "wifi-net: QCA6490 station ready for the native macOS interface");
#else
  if (gIf) return;
  if (!pong_wifi_net_prepare()) { log(3, "wifi-net: event setup unavailable"); return; }
  memcpy(gMac, mac, 6);
  struct ifnet_init_eparams p; memset(&p, 0, sizeof p);
  p.ver = IFNET_INIT_CURRENT_VERSION; p.len = sizeof p; p.flags = IFNET_INIT_LEGACY | IFNET_INIT_NX_NOAUTO; p.name = "en"; p.unit = 0; p.family = IFNET_FAMILY_ETHERNET; p.subfamily = IFNET_SUBFAMILY_WIFI; p.type = IFT_ETHER;
  p.output = if_output; p.demux = ether_demux; p.add_proto = ether_add_proto; p.del_proto = ether_del_proto; p.check_multi = ether_check_multi; p.framer = ether_frameout;
  p.ioctl = if_ioctl; p.event = if_event_stub; static const uint8_t bcast[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff }; p.broadcast_addr = bcast; p.broadcast_len = 6;
  // Without NX_NOAUTO the stack puts a compatibility nexus in front of a Wi-Fi "en" interface, and its input no longer goes through the
  // interface's own input thread.
  ifnet_t ifp = nullptr; errno_t e = ifnet_allocate_extended(&p, &ifp);
  if (e || !ifp) { log(3, "wifi-net: ifnet allocation failed: %d", e); return; }
  ifnet_set_mtu(ifp, 1500); ifnet_set_flags(ifp, IFF_BROADCAST | IFF_SIMPLEX | IFF_MULTICAST, 0xffff); ifnet_set_baudrate(ifp, 54000000ULL);
  ifnet_set_hdrlen(ifp, 14); ifnet_set_addrlen(ifp, 6); ifnet_set_eflags(ifp, IFEF_ENQUEUE_MULTI, IFEF_ENQUEUE_MULTI);
  e = ifnet_attach(ifp, nullptr);
  if (e) { log(3, "wifi-net: ifnet attach failed: %d", e); ifnet_release(ifp); return; }
  ifnet_set_lladdr(ifp, mac, 6);
  // A driver of its own interface attaches the packet filter itself: the DHCP client sends through it while the interface has no address.
  e = bpf_attach(ifp, DLT_EN10MB, 14, nullptr, nullptr); if (e) log(3, "wifi-net: packet filter attach failed: %d", e);
  gIf = ifp; ifnet_set_flags(ifp, IFF_UP, IFF_UP);
  publish_registry("en0");
  log(6, "wifi-net: en0 is up, hardware address %02x:%02x:%02x:%02x:%02x:%02x, capabilities 0x%x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5],
      ifnet_capabilities_enabled(ifp));
#endif
}
