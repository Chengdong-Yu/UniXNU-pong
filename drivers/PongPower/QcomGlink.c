/* SPDX-License-Identifier: BSD-2-Clause-Patent */
#include "QcomGlink.h"

/* The sender keeps 8 bytes so a full FIFO never looks empty, and 16 more for a READ_NOTIF when it runs out of room. */
#define FULL_RESERVE 8u
#define BLOCKED_RESERVE 16u
#define GLINK_VERSION_1 1u

static void barrier(void)
{
#if defined(__aarch64__) && defined(KERNEL)
    __asm__ volatile("dmb osh" ::: "memory");
#endif
}
static uint64_t align8(uint64_t v) {return (v + 7u) & ~UINT64_C(7);}
static uint32_t le32(const uint8_t *p) {return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;}
static void put32(uint8_t *p, uint32_t v) {p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);}
static size_t name_length(const char *s) {size_t n = 0; while (n < QCOM_GLINK_NAME - 1 && s[n]) ++n; return n;}
/* Two channel names (NUL-terminated within QCOM_GLINK_NAME bytes) are the same. */
static int same_name(const char *a, const char *b)
{
    for (unsigned i = 0; i < QCOM_GLINK_NAME; ++i) {
        if (a[i] != b[i]) return 0;
        if (!a[i]) return 1;
    }
    return 1;
}

uint32_t qcom_glink_rx_avail(const QcomGlinkFifo *f)
{
    if (!f->data || !f->length) return 0;
    const uint32_t head = *f->head, tail = *f->tail;
    if (head >= f->length || tail >= f->length) return 0;
    return head >= tail ? head - tail : f->length - tail + head;
}

uint32_t qcom_glink_tx_avail(const QcomGlinkFifo *f)
{
    const uint32_t head = *f->head, tail = *f->tail;
    if (head >= f->length || tail >= f->length) return 0;
    const uint32_t avail = tail <= head ? f->length - head + tail : tail - head;
    return avail < FULL_RESERVE + BLOCKED_RESERVE ? 0 : avail - FULL_RESERVE - BLOCKED_RESERVE;
}

static void rx_peek(const QcomGlinkFifo *f, uint32_t offset, uint8_t *to, uint32_t count)
{
    uint32_t at = *f->tail + offset;
    if (at >= f->length) at -= f->length;
    for (uint32_t i = 0; i < count; ++i) {
        to[i] = f->data[at];
        if (++at == f->length) at = 0;
    }
}

static void rx_advance(QcomGlinkFifo *f, uint32_t count)
{
    uint32_t tail = *f->tail + count;
    if (tail >= f->length) tail -= f->length;
    barrier();
    *f->tail = tail;
}

/* Writes header and payload as one message (padded to 8 bytes); the caller checked the room. */
static void tx_write(QcomGlink *g, const uint8_t *header, uint32_t header_length, const uint8_t *data, uint32_t data_length)
{
    QcomGlinkFifo *f = &g->tx;
    uint32_t head = *f->head;
    for (uint32_t i = 0; i < header_length; ++i) {f->data[head] = header[i]; if (++head == f->length) head = 0;}
    for (uint32_t i = 0; i < data_length; ++i) {f->data[head] = data[i]; if (++head == f->length) head = 0;}
    const uint64_t padded_head = align8(head);
    barrier();
    *f->head = (uint32_t)(padded_head >= f->length ? padded_head - f->length : padded_head);
    g->tx_messages++;
    g->kick_pending = 1;
}

/* UniXNU-piano: the normal FIFO allowance leaves this notification's bytes untouched. The remote rings us after reading them. */
static void notify_read(QcomGlink *g)
{
    const uint32_t head = *g->tx.head, tail = *g->tx.tail;
    if (g->notify_sent || head >= g->tx.length || tail >= g->tx.length) return;
    const uint32_t raw = tail <= head ? g->tx.length - head + tail : tail - head;
    if (raw >= FULL_RESERVE + 8) {
        const uint8_t m[8] = {QCOM_GLINK_READ_NOTIF, 0, 0, 0, 0, 0, 0, 0};
        tx_write(g, m, 8, 0, 0);
        g->notify_sent = 1;
    }
}

static int tx_room(QcomGlink *g, uint64_t bytes)
{
    if (bytes > qcom_glink_tx_avail(&g->tx)) {
        g->tx_blocked++;
        g->retry_pending = 1;
        notify_read(g);
        return 0;
    }
    return 1;
}

static int tx(QcomGlink *g, const uint8_t *header, uint32_t header_length, const uint8_t *data, uint32_t data_length)
{
    if (!tx_room(g, align8((uint64_t)header_length + data_length))) return QcomGlinkAgain;
    tx_write(g, header, header_length, data, data_length);
    return QcomGlinkOk;
}

static int command(QcomGlink *g, uint16_t cmd, uint16_t param1, uint32_t param2)
{
    uint8_t m[8];
    m[0] = (uint8_t)cmd; m[1] = (uint8_t)(cmd >> 8); m[2] = (uint8_t)param1; m[3] = (uint8_t)(param1 >> 8);
    put32(m + 4, param2);
    return tx(g, m, 8, 0, 0);
}

void qcom_glink_init(QcomGlink *g, QcomGlinkFifo txf, QcomGlinkFifo rxf, void (*kick)(void *), void *kick_context)
{
    for (size_t i = 0; i < sizeof *g; ++i) ((uint8_t *)g)[i] = 0;
    g->tx = txf;
    g->rx = rxf;
    g->kick = kick;
    g->kick_context = kick_context;
    g->features = QCOM_GLINK_FEATURE_INTENT_REUSE;
    g->next_lcid = 1;
    *g->tx.head = 0;
    *g->rx.tail = 0;
    barrier();
}

void qcom_glink_set_rx(QcomGlink *g, volatile uint8_t *data, uint32_t length)
{
    g->rx.data = data;
    g->rx.length = length;
}

QcomGlinkChannel *qcom_glink_channel(QcomGlink *g, const char *name, uint32_t intent_size, uint32_t intent_count, uint8_t *storage,
                                     const QcomGlinkClient *client, void *context, int open_now)
{
    if (!name || !client || intent_count > QCOM_GLINK_MAX_LOCAL_INTENTS || (intent_count && (!storage || !intent_size))) return 0;
    for (unsigned i = 0; i < QCOM_GLINK_MAX_CHANNELS; ++i) {
        QcomGlinkChannel *c = &g->channel[i];
        if (c->used) continue;
        for (size_t b = 0; b < sizeof *c; ++b) ((uint8_t *)c)[b] = 0;
        const size_t n = name_length(name);
        for (size_t b = 0; b < n; ++b) c->name[b] = name[b];
        c->used = 1;
        c->lcid = g->next_lcid++;
        c->client = *client;
        c->context = context;
        c->storage = storage;
        c->intent_size = intent_size;
        c->intent_count = intent_count;
        c->fixed_intent_count = intent_count;
        for (unsigned k = 0; k < intent_count; ++k) {
            c->local[k].data = storage + (size_t)k * intent_size;
            c->local[k].size = intent_size;
        }
        c->initiator = open_now != 0;
        c->open_sent = open_now ? 0 : 2;  /* 2: wait for the remote's OPEN before sending ours */
        for (unsigned k = 0; k < QCOM_GLINK_MAX_PENDING_OPENS; ++k) {   /* the remote opened it already: answered by progress() */
            if (!g->pending[k].used || !same_name(g->pending[k].name, c->name)) continue;
            c->rcid = g->pending[k].rcid;
            c->remote_open = 1;
            c->ack_due = 1;
            g->pending[k].used = 0;
            g->late_opens++;
            break;
        }
        return c;
    }
    return 0;
}

static QcomGlinkChannel *by_lcid(QcomGlink *g, uint32_t lcid)
{
    for (unsigned i = 0; i < QCOM_GLINK_MAX_CHANNELS; ++i)
        if (g->channel[i].used && g->channel[i].lcid == lcid) return &g->channel[i];
    return 0;
}
static QcomGlinkChannel *by_rcid(QcomGlink *g, uint32_t rcid)
{
    for (unsigned i = 0; i < QCOM_GLINK_MAX_CHANNELS; ++i)
        if (g->channel[i].used && g->channel[i].remote_open && g->channel[i].rcid == rcid) return &g->channel[i];
    return 0;
}

static int send_open(QcomGlink *g, QcomGlinkChannel *c)
{
    uint8_t m[8];
    const uint32_t n = (uint32_t)name_length(c->name) + 1;
    m[0] = QCOM_GLINK_OPEN; m[1] = 0; m[2] = (uint8_t)c->lcid; m[3] = (uint8_t)(c->lcid >> 8);
    put32(m + 4, n);
    if (align8(8 + n) > qcom_glink_tx_avail(&g->tx)) return QcomGlinkAgain;
    tx_write(g, m, 8, (const uint8_t *)c->name, n);
    c->open_sent = 1;
    return QcomGlinkOk;
}

static int advertise(QcomGlink *g, QcomGlinkChannel *c, unsigned index)
{
    uint8_t m[16];
    m[0] = QCOM_GLINK_INTENT; m[1] = 0; m[2] = (uint8_t)c->lcid; m[3] = (uint8_t)(c->lcid >> 8);
    put32(m + 4, 1);
    put32(m + 8, c->local[index].size);
    put32(m + 12, index + 1);
    const int rc = tx(g, m, 16, 0, 0);
    if (!rc) {c->local[index].advertised = 1; c->local[index].fill = 0;}
    return rc;
}

static void reset_channel(QcomGlink *g, QcomGlinkChannel *c)
{
    for (unsigned i = c->fixed_intent_count; i < c->intent_count; ++i) {
        g->intent_free(c->local[i].data, c->local[i].size);
        g->dynamic_bytes -= c->local[i].size;
        c->local[i].data = 0;
        c->local[i].size = 0;
    }
    c->intent_count = c->fixed_intent_count;
    c->open_acked = c->remote_open = c->up = c->intent_asked = c->ack_due = 0;
    c->open_sent = c->initiator ? 0 : 2;
    for (unsigned i = 0; i < QCOM_GLINK_MAX_LOCAL_INTENTS; ++i) c->local[i].advertised = c->local[i].busy = c->local[i].done_due = 0, c->local[i].fill = 0;
    for (unsigned i = 0; i < QCOM_GLINK_MAX_REMOTE_INTENTS; ++i) c->remote[i].valid = 0;
}

int qcom_glink_unregister(QcomGlink *g, QcomGlinkChannel *c, int notify)
{
    if (!c || !c->used) return QcomGlinkNotOpen;
    const int rc = notify && !g->broken && c->open_sent == 1 ?
                   command(g, QCOM_GLINK_CLOSE, c->lcid, 0) : QcomGlinkOk;
    if (notify && g->kick_pending && g->kick) {g->kick_pending = 0; g->kick(g->kick_context);}
    if (rc) return rc;
    if (g->reply_due && g->reply_cid == c->lcid) {
        g->reply_due = 0;
        g->reply_offer = 0;
    }
    if (c->client.state) c->client.state(c->context, c, 0);
    reset_channel(g, c);
    c->used = 0;
    return QcomGlinkOk;
}

static int return_intent(QcomGlink *g, QcomGlinkChannel *c, unsigned index)
{
    const int reuse = (g->features & QCOM_GLINK_FEATURE_INTENT_REUSE) != 0;
    if (command(g, reuse ? QCOM_GLINK_RX_DONE_W_REUSE : QCOM_GLINK_RX_DONE, c->lcid, index + 1)) return QcomGlinkAgain;
    c->local[index].done_due = c->local[index].busy = 0;
    if (!reuse) c->local[index].advertised = 0;
    return QcomGlinkOk;
}

/* UniXNU-piano: ownership returns precede new offers/data. A completed callback is never run again just to retry its return. */
static void progress(QcomGlink *g)
{
    if (g->reply_due) {
        if (g->reply_offer) {
            QcomGlinkChannel *c = by_lcid(g, g->reply_cid);
            if (advertise(g, c, g->reply_offer - 1)) return;
            g->reply_offer = 0;
        }
        if (command(g, g->reply_cmd, g->reply_cid, g->reply_value)) return;
        g->reply_due = 0;
        g->reply_retried++;
    }
    for (unsigned i = 0; i < QCOM_GLINK_MAX_CHANNELS; ++i) {
        QcomGlinkChannel *c = &g->channel[i];
        if (!c->used) continue;
        for (unsigned k = 0; k < c->intent_count; ++k) {
            if (!c->local[k].done_due) continue;
            if (return_intent(g, c, k)) return;
            g->done_retried++;
        }
    }
    if (!g->version_sent) {
        if (command(g, QCOM_GLINK_VERSION, GLINK_VERSION_1, g->features)) return;
        g->version_sent = 1;
    }
    if (!g->version_agreed) return;
    for (unsigned i = 0; i < QCOM_GLINK_MAX_CHANNELS; ++i) {
        QcomGlinkChannel *c = &g->channel[i];
        if (!c->used) continue;
        if (c->ack_due) {
            if (command(g, QCOM_GLINK_OPEN_ACK, c->rcid, 0)) return;
            c->ack_due = 0;
        }
        if (c->open_sent == 0 || (c->open_sent == 2 && c->remote_open)) {
            if (send_open(g, c)) return;
        }
        if (c->open_sent == 1 && c->open_acked && c->remote_open && !c->up) {
            for (unsigned k = 0; k < c->intent_count; ++k)
                if (!c->local[k].advertised && advertise(g, c, k)) return;
            c->up = 1;
            if (c->client.state) c->client.state(c->context, c, 1);
        }
        if (c->up)
            for (unsigned k = 0; k < c->intent_count; ++k)
                if (!c->local[k].advertised && !c->local[k].busy && advertise(g, c, k)) return;
    }
}

/* A frame includes its padding, and the producer must leave room to distinguish full from empty. */
static int rx_frame(const QcomGlink *g, uint64_t bytes, uint32_t avail, uint32_t *padded)
{
    bytes = align8(bytes);
    if (bytes + FULL_RESERVE > g->rx.length) return QcomGlinkCorrupt;
    *padded = (uint32_t)bytes;
    return avail >= *padded;
}

static int handle_data(QcomGlink *g, uint16_t cmd, uint32_t rcid, uint32_t liid, uint32_t avail)
{
    uint8_t h[16];
    if (avail < 16) return 0;
    rx_peek(&g->rx, 0, h, 16);
    const uint32_t chunk = le32(h + 8), left = le32(h + 12);
    uint32_t padded;
    const int complete = rx_frame(g, 16ull + chunk, avail, &padded);
    if (complete <= 0) return complete;
    QcomGlinkChannel *c = by_rcid(g, rcid);
    const unsigned index = liid - 1;
    if (!c || !liid || index >= c->intent_count || !c->local[index].advertised || c->local[index].busy) {
        g->dropped++;
    } else {
        uint32_t fill = cmd == QCOM_GLINK_TX_DATA ? 0 : c->local[index].fill;
        if ((uint64_t)fill + chunk + left > c->local[index].size) {
            g->dropped++;
            fill = 0;
        } else {
            rx_peek(&g->rx, 16, c->local[index].data + fill, chunk);
            fill += chunk;
            if (!left) {
                c->local[index].busy = 1;
                g->rx_data++;
                if (c->client.receive) c->client.receive(c->context, c, c->local[index].data, fill);
                fill = 0;
                /* The remote still owns the intent until DONE actually fits in the shared FIFO. */
                if (return_intent(g, c, index)) {
                    c->local[index].done_due = 1;
                    g->done_deferred++;
                }
            }
        }
        c->local[index].fill = fill;
    }
    rx_advance(&g->rx, padded);
    return 1;
}

/* One message at the FIFO tail: 1 handled, 0 incomplete (wait for more), negative on a broken stream. */

/* Adds name to the list of opens nobody serves unless it is there already or does not fit. */
static void note_unknown(QcomGlink *g, const char *name)
{
    char *list = g->unknown_names;
    const unsigned cap = sizeof g->unknown_names;
    unsigned n = 0, used = 0;
    while (n < QCOM_GLINK_NAME && name[n]) ++n;
    while (used < cap && list[used]) ++used;
    for (unsigned at = 0; at < used;) {
        unsigned end = at;
        while (end < used && list[end] != ' ') ++end;
        unsigned same = end - at == n;
        for (unsigned b = 0; same && b < n; ++b) same = list[at + b] == name[b];
        if (same) return;
        at = end + 1;
    }
    if (!n || used + (used ? 1 : 0) + n + 1 > cap) return;
    if (used) list[used++] = ' ';
    for (unsigned b = 0; b < n; ++b) list[used++] = name[b];
    list[used] = 0;
}
static void note_request(QcomGlinkIntentStats *s, uint32_t size, int granted)
{
    if (!s->requests || size < s->min_size) s->min_size = size;
    if (size > s->max_size) s->max_size = size;
    s->requests++;
    s->last_size = size;
    s->size_sum += size;
    if (granted) s->granted++; else s->refused++;
}
static void note_ack(QcomGlinkIntentStats *s, uint32_t granted)
{
    s->acks++;
    if (granted) s->ack_granted++; else s->ack_refused++;
}
/* Independent implementation of the requested-size allocation behaviour. Bounds cover the whole edge,
 * not just one channel. The fixed pool and its default-off grant decision are unchanged. */
static unsigned requested_intent(QcomGlink *g, QcomGlinkChannel *c, uint32_t size, const char **reason)
{
    const unsigned none = QCOM_GLINK_MAX_LOCAL_INTENTS;
    if (!c) {*reason = "unknown-channel"; return none;}
    if (!c->up) {*reason = "channel-down"; return none;}
    if (!g->dynamic_intents) {
        if (size > c->intent_size) {*reason = "exceeds-fixed-size"; return none;}
        for (unsigned k = 0; k < c->intent_count; ++k)
            if (!c->local[k].advertised && !c->local[k].busy) {*reason = "fixed-idle"; return k;}
        *reason = "no-idle-unadvertised";
        return none;
    }
    if (!size) {*reason = "zero-size"; return none;}
    if (size > QCOM_GLINK_DYNAMIC_INTENT_MAX) {*reason = "size-cap"; return none;}
    if (c->intent_count == QCOM_GLINK_MAX_LOCAL_INTENTS) {*reason = "slot-cap"; return none;}
    if (g->dynamic_bytes > QCOM_GLINK_DYNAMIC_TOTAL_MAX - size) {*reason = "total-cap"; return none;}
    if (!g->intent_alloc || !g->intent_free) {*reason = "no-allocator"; return none;}
    uint8_t *data = g->intent_alloc(size);
    if (!data) {*reason = "allocation-failed"; return none;}
    const unsigned k = c->intent_count++;
    c->local[k].data = data;
    c->local[k].size = size;
    g->dynamic_bytes += size;
    *reason = "allocated-requested-size";
    return k;
}
static int receive_one(QcomGlink *g)
{
    if (g->reply_due) return 0;   /* one remembered side-effecting reply; do not overwrite it */
    const uint32_t avail = qcom_glink_rx_avail(&g->rx);
    uint8_t m[8];
    if (avail < 8) return 0;
    rx_peek(&g->rx, 0, m, 8);
    const uint16_t cmd = (uint16_t)(m[0] | m[1] << 8), param1 = (uint16_t)(m[2] | m[3] << 8);
    const uint32_t param2 = le32(m + 4);
    QcomGlinkChannel *c;
    switch (cmd) {
    case QCOM_GLINK_VERSION:
        if (param1 == GLINK_VERSION_1) g->features &= param2;
        if (param1 && command(g, QCOM_GLINK_VERSION_ACK, GLINK_VERSION_1, g->features)) return 0;
        g->version_agreed = param1 != 0;
        break;
    case QCOM_GLINK_VERSION_ACK:
        if (param1 == GLINK_VERSION_1 && param2 != g->features) {
            g->features &= param2;
            if (command(g, QCOM_GLINK_VERSION, GLINK_VERSION_1, g->features)) return 0;
        }
        g->version_agreed = param1 != 0;
        break;
    case QCOM_GLINK_OPEN: {
        const uint32_t n = param2 & 0xffff;
        if (!n) return QcomGlinkCorrupt;
        uint32_t padded;
        const int complete = rx_frame(g, 8u + n, avail, &padded);
        if (complete <= 0) return complete;
        char name[QCOM_GLINK_NAME] = {0};
        rx_peek(&g->rx, 8, (uint8_t *)name, n < QCOM_GLINK_NAME ? n : QCOM_GLINK_NAME - 1);
        name[QCOM_GLINK_NAME - 1] = 0;
        c = 0;
        for (unsigned i = 0; i < QCOM_GLINK_MAX_CHANNELS && !c; ++i) {
            QcomGlinkChannel *k = &g->channel[i];
            unsigned same = k->used;
            for (unsigned b = 0; same && b < QCOM_GLINK_NAME; ++b) {
                if (k->name[b] != name[b]) same = 0;
                if (!name[b]) break;
            }
            if (same) c = k;
        }
        if (!c) {
            g->unknown_opens++;
            for (unsigned b = 0; b < QCOM_GLINK_NAME; ++b) g->last_unknown[b] = name[b];
            note_unknown(g, name);
            /* Kept for a later registration: the same name's entry, else a free one, else the oldest (slot 0) is replaced. */
            unsigned k = 0, slot = QCOM_GLINK_MAX_PENDING_OPENS;
            for (; k < QCOM_GLINK_MAX_PENDING_OPENS; ++k) {
                if (g->pending[k].used && same_name(g->pending[k].name, name)) {slot = k; break;}
                if (!g->pending[k].used && slot == QCOM_GLINK_MAX_PENDING_OPENS) slot = k;
            }
            if (slot == QCOM_GLINK_MAX_PENDING_OPENS) {
                for (k = 1; k < QCOM_GLINK_MAX_PENDING_OPENS; ++k) g->pending[k - 1] = g->pending[k];
                slot = QCOM_GLINK_MAX_PENDING_OPENS - 1;
            }
            g->pending[slot].used = 1;
            g->pending[slot].rcid = (uint16_t)param1;
            for (unsigned b = 0; b < QCOM_GLINK_NAME; ++b) g->pending[slot].name[b] = name[b];
        } else {
            /* Keep the live state while the ACK waits for TX room. A repeated OPEN
             * for the same peer ID is a retry of that half of the handshake. */
            if (command(g, QCOM_GLINK_OPEN_ACK, param1, 0)) return 0;
            if (c->remote_open && c->rcid != param1) {
                if (c->up && c->client.state) c->client.state(c->context, c, 0);
                reset_channel(g, c);
            }
            c->rcid = param1;
            c->remote_open = 1;
        }
        rx_advance(&g->rx, padded);
        g->rx_messages++;
        return 1;
    }
    case QCOM_GLINK_OPEN_ACK:
        if ((c = by_lcid(g, param1)) && c->open_sent == 1) c->open_acked = 1;
        break;
    case QCOM_GLINK_CLOSE:
        c = by_rcid(g, param1);
        /* Both commands must fit before acknowledging a close that also closes our side. */
        if (c && c->open_sent == 1 && !tx_room(g, 16)) return 0;
        if (command(g, QCOM_GLINK_CLOSE_ACK, param1, 0)) return 0;
        if (c) {
            const int was = c->up;
            if (c->open_sent == 1 && command(g, QCOM_GLINK_CLOSE, c->lcid, 0)) return 0;
            reset_channel(g, c);
            if (was && c->client.state) c->client.state(c->context, c, 0);
        } else {
            for (unsigned k = 0; k < QCOM_GLINK_MAX_PENDING_OPENS; ++k)   /* a pending open withdrawn */
                if (g->pending[k].used && g->pending[k].rcid == param1) g->pending[k].used = 0;
        }
        break;
    case QCOM_GLINK_CLOSE_ACK:
        break;
    case QCOM_GLINK_INTENT: {
        uint32_t padded;
        const int complete = rx_frame(g, 8ull + 8ull * param2, avail, &padded);
        if (complete <= 0) return complete;
        c = by_rcid(g, param1);
        for (uint32_t i = 0; i < param2; ++i) {
            uint8_t pair[8];
            rx_peek(&g->rx, 8 + 8 * i, pair, 8);
            if (!c) continue;
            unsigned slot = QCOM_GLINK_MAX_REMOTE_INTENTS;
            for (unsigned k = 0; k < QCOM_GLINK_MAX_REMOTE_INTENTS; ++k)
                if (!c->remote[k].valid) {slot = k; break;}
            /* Full: a larger intent (the one a send asked for) replaces the smallest idle one, so it is never lost. */
            if (slot == QCOM_GLINK_MAX_REMOTE_INTENTS)
                for (unsigned k = 0; k < QCOM_GLINK_MAX_REMOTE_INTENTS; ++k)
                    if (!c->remote[k].busy && c->remote[k].size < le32(pair) &&
                        (slot == QCOM_GLINK_MAX_REMOTE_INTENTS || c->remote[k].size < c->remote[slot].size)) slot = k;
            if (slot == QCOM_GLINK_MAX_REMOTE_INTENTS) {g->dropped++; continue;}
            c->remote[slot].size = le32(pair);
            c->remote[slot].id = le32(pair + 4);
            c->remote[slot].valid = 1;
            c->remote[slot].busy = 0;
        }
        if (c) c->intent_asked = 0;
        rx_advance(&g->rx, padded);
        g->rx_messages++;
        return 1;
    }
    case QCOM_GLINK_RX_DONE:
    case QCOM_GLINK_RX_DONE_W_REUSE:
        if ((c = by_rcid(g, param1)))
            for (unsigned k = 0; k < QCOM_GLINK_MAX_REMOTE_INTENTS; ++k)
                if (c->remote[k].valid && c->remote[k].id == param2) {
                    c->remote[k].busy = 0;
                    if (cmd == QCOM_GLINK_RX_DONE) c->remote[k].valid = 0;
                    break;
                }
        break;
    case QCOM_GLINK_RX_INTENT_REQ: {
        c = by_rcid(g, param1);
        const char *reason = 0;
        const unsigned slot = requested_intent(g, c, param2, &reason);
        const int granted = slot != QCOM_GLINK_MAX_LOCAL_INTENTS;
        note_request(&g->intents, param2, granted);
        if (c) note_request(&c->intents, param2, granted);
        if (g->intent_event) g->intent_event(g->intent_context, c, cmd, param1, param2, (uint32_t)granted, reason);
        const uint16_t cid = c ? c->lcid : param1;
        const int offer_due = granted && advertise(g, c, slot);
        if (offer_due || command(g, QCOM_GLINK_RX_INTENT_REQ_ACK, cid, (uint32_t)granted)) {
            /* Consume/count the request once. Retry an owed offer before ACK=1, without allocating again. */
            g->reply_due = 1;
            g->reply_offer = offer_due ? slot + 1 : 0;
            g->reply_cmd = QCOM_GLINK_RX_INTENT_REQ_ACK;
            g->reply_cid = cid;
            g->reply_value = (uint32_t)granted;
            g->reply_deferred++;
        }
        break;
    }
    case QCOM_GLINK_RX_INTENT_REQ_ACK:
        c = by_rcid(g, param1);
        note_ack(&g->intents, param2);
        if (c) {note_ack(&c->intents, param2); if (!param2) c->intent_asked = 0;}
        if (g->intent_event) g->intent_event(g->intent_context, c, cmd, param1, c ? c->intents.last_tx_size : 0, param2,
                                          c ? (param2 ? "remote-granted" : "remote-refused") : "unknown-channel");
        break;
    case QCOM_GLINK_TX_DATA:
    case QCOM_GLINK_TX_DATA_CONT: {
        const int rc = handle_data(g, cmd, param1, param2, avail);
        if (rc == 1) g->rx_messages++;
        return rc;
    }
    case QCOM_GLINK_READ_NOTIF:
        g->kick_pending = 1;
        break;
    case QCOM_GLINK_SIGNALS:
        break;
    default:
        return QcomGlinkCorrupt;
    }
    rx_advance(&g->rx, 8);
    g->rx_messages++;
    return 1;
}

int qcom_glink_poll(QcomGlink *g)
{
    if (g->broken) return QcomGlinkCorrupt;
    int handled = 0;
    g->notify_sent = g->retry_pending = 0;
    progress(g);
    /* Bounded: at most one FIFO's worth of minimal messages per call. */
    for (uint32_t budget = g->rx.length / 8 + 1; g->rx.data && budget; --budget) {
        const int rc = receive_one(g);
        if (rc < 0) {
            g->broken = 1;
            handled = rc;
            for (unsigned i = 0; i < QCOM_GLINK_MAX_CHANNELS; ++i) {
                QcomGlinkChannel *c = &g->channel[i];
                if (!c->used) continue;
                const int up = c->up;
                reset_channel(g, c);
                if (up && c->client.state) c->client.state(c->context, c, 0);
            }
            break;
        }
        if (!rc) break;
        ++handled;
    }
    if (!g->broken) progress(g);
    if (!g->broken && g->kick_pending && g->kick) {g->kick_pending = 0; g->kick(g->kick_context);}
    return handled;
}

int qcom_glink_send(QcomGlink *g, QcomGlinkChannel *c, const void *data, uint32_t length)
{
    if (!g || !c || (!data && length)) return QcomGlinkArgument;
    if (g->broken || !c->up) return QcomGlinkNotOpen;
    if (align8(16ull + length) > g->tx.length / 2) return QcomGlinkTooBig;
    unsigned best = QCOM_GLINK_MAX_REMOTE_INTENTS;
    for (unsigned k = 0; k < QCOM_GLINK_MAX_REMOTE_INTENTS; ++k)
        if (c->remote[k].valid && !c->remote[k].busy && c->remote[k].size >= length &&
            (best == QCOM_GLINK_MAX_REMOTE_INTENTS || c->remote[k].size < c->remote[best].size))
            best = k;
    if (best == QCOM_GLINK_MAX_REMOTE_INTENTS) {
        if (!c->intent_asked && command(g, QCOM_GLINK_RX_INTENT_REQ, c->lcid, length) == QcomGlinkOk) {
            c->intent_asked = 1;
            c->intents.requests_tx++; c->intents.last_tx_size = length;
            g->intents.requests_tx++; g->intents.last_tx_size = length;
        }
        if (g->kick_pending && g->kick) {g->kick_pending = 0; g->kick(g->kick_context);}
        return QcomGlinkAgain;
    }
    uint8_t h[16];
    h[0] = QCOM_GLINK_TX_DATA; h[1] = 0; h[2] = (uint8_t)c->lcid; h[3] = (uint8_t)(c->lcid >> 8);
    put32(h + 4, c->remote[best].id);
    put32(h + 8, length);
    put32(h + 12, 0);
    if (tx(g, h, 16, (const uint8_t *)data, length)) {
        if (g->kick_pending && g->kick) {g->kick_pending = 0; g->kick(g->kick_context);}
        return QcomGlinkAgain;
    }
    c->remote[best].busy = 1;
    if (g->kick) {g->kick_pending = 0; g->kick(g->kick_context);}
    return QcomGlinkOk;
}
