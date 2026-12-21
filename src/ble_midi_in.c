/**
 * @file ble_midi_in.c
 * @brief BLE MIDI central: scan, GATT discovery, notify receive
 * @version 1.0
 * @date 2026-06-22
 * @copyright Copyright (c) Tuya Inc.
 */
#include "ble_midi_in.h"
#include "ble_midi_common.h"
#include "ble_midi_stack.h"
#include "ble_midi_profile.h"
#include "ble_midi_uuid.h"
#include "tal_api.h"
#include "tal_bluetooth.h"
#include "tkl_bluetooth.h"
#include "netcfg.h"
#include "ble_mgr.h"
#include <string.h>

#if defined(ENABLE_PIANO_LUX_BLE_MIDI) && (ENABLE_PIANO_LUX_BLE_MIDI == 1)

#define BLE_MIDI_THREAD_STACK  4096
#define BLE_MIDI_RECONNECT_MS  3000
#define BLE_MIDI_CONN_TIMEOUT_MS 30000
#define BLE_MIDI_SCAN_STOP_MS  2000
#define BLE_MIDI_SCAN_INTERVAL 0x0020
#define BLE_MIDI_SCAN_WINDOW   0x0020
#define BLE_MIDI_PEER_CACHE_MAX 32
#define BLE_MIDI_HOST_SYNC_MS  3000
#define BLE_MIDI_ADV_SETTLE_MS 200
#define BLE_MIDI_NEARBY_LOG_INTERVAL 1000
#define BLE_MIDI_CONNECT_RETRY_NONE    0
#define BLE_MIDI_CONNECT_RETRY_REVERSE 1
#define BLE_MIDI_CONNECT_RETRY_NOREV   2
#define BLE_MIDI_THREAD_JOIN_MS        3000
#define BLE_MIDI_TX_QUEUE_MAX          48
#define BLE_MIDI_TX_BATCH_MAX          8

typedef struct {
    uint8_t packet[5];
} ble_midi_tx_packet_t;

typedef struct {
    uint8_t addr[6];
    uint8_t addr_type;
    ble_midi_profile_ad_t ad;
    int8_t rssi;
    char name[BLE_MIDI_NAME_MAX];
    bool used;
} ble_midi_peer_cache_t;

typedef enum {
    BLE_PHASE_IDLE = 0,
    BLE_PHASE_SCAN,
    BLE_PHASE_CONNECTING,
    BLE_PHASE_DISC_SVC,
    BLE_PHASE_DISC_CHAR,
    BLE_PHASE_DISC_DESC,
    BLE_PHASE_READY,
} ble_midi_phase_e;

static MUTEX_HANDLE s_ble_mutex = NULL;
static THREAD_HANDLE s_ble_thread = NULL;
static bool s_ble_running = false;
static bool s_ble_stack_ok = false;
static ble_midi_phase_e s_phase = BLE_PHASE_IDLE;
static uint16_t s_conn_handle = TKL_BLE_GATT_INVALID_HANDLE;
static uint16_t s_midi_char_handle = TKL_BLE_GATT_INVALID_HANDLE;
static uint16_t s_svc_start = 0;
static uint16_t s_svc_end = 0;
static TKL_BLE_GAP_ADDR_T s_target_addr = {0};
static ble_midi_scan_entry_t s_scan_list[BLE_MIDI_SCAN_LIST_MAX];
static uint8_t s_scan_count = 0;
static ble_midi_status_t s_status = {0};
static uint32_t s_reconnect_at = 0;
static ble_midi_peer_cache_t s_peer_cache[BLE_MIDI_PEER_CACHE_MAX];
static uint32_t s_adv_total = 0;
static uint32_t s_adv_midi_hits = 0;
static bool s_connect_pending = false;
static volatile bool s_connect_pending_flag = false;
static volatile bool s_disconnect_req = false;
static volatile bool s_rescan_req = false;
static uint8_t s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NONE;
static uint8_t s_target_addr_type_saved = TKL_BLE_GAP_ADDR_TYPE_PUBLIC;
static bool s_notify_seen = false;
static volatile bool s_ble_thread_active = false;
static ble_midi_tx_packet_t s_tx_queue[BLE_MIDI_TX_QUEUE_MAX];
static uint8_t s_tx_head = 0;
static uint8_t s_tx_tail = 0;
static uint8_t s_tx_count = 0;

static void __ble_midi_gap_cb(TKL_BLE_GAP_PARAMS_EVT_T *p_event);
static void __ble_midi_gatt_cb(TKL_BLE_GATT_PARAMS_EVT_T *p_event);
static void __ble_midi_set_state(ble_midi_state_e st, const char *msg);
static void __ble_midi_thread(void *arg);
static bool __ble_midi_uuid_is_midi_svc(const TKL_BLE_UUID_T *uuid);
static bool __ble_midi_name_is_piano_candidate(const char *name);
static bool __ble_midi_uuid_is_midi_char(const TKL_BLE_UUID_T *uuid);
static void __ble_midi_scan_add(const ble_midi_peer_cache_t *peer, const TKL_BLE_GAP_ADV_REPORT_T *rep);
static OPERATE_RET __ble_midi_scan_start(void);
static OPERATE_RET __ble_midi_scan_stop_wait(void);
static OPERATE_RET __ble_midi_connect_target(void);
static ble_midi_peer_cache_t *__ble_midi_peer_get(const uint8_t *addr, uint8_t addr_type, int8_t rssi);
static void __ble_midi_peer_name_done(uint16_t conn_handle, const char *name, void *arg);
static void __ble_midi_log_nearby_peers(void);
static void __ble_midi_addr_swap(uint8_t addr[6]);
static void __ble_midi_tx_clear(void);
static void __ble_midi_tx_drain(void);

static void __ble_midi_addr_swap(uint8_t addr[6])
{
    uint8_t i = 0;
    uint8_t tmp = 0;

    if (addr == NULL) {
        return;
    }
    for (i = 0; i < 3; i++) {
        tmp = addr[i];
        addr[i] = addr[5U - i];
        addr[5U - i] = tmp;
    }
}

static void __ble_midi_tx_clear(void)
{
    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    s_tx_head = 0;
    s_tx_tail = 0;
    s_tx_count = 0;
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
}

static void __ble_midi_tx_drain(void)
{
    uint8_t sent = 0;

    while (sent < BLE_MIDI_TX_BATCH_MAX) {
        ble_midi_tx_packet_t packet;
        OPERATE_RET rt = OPRT_OK;

        if (s_ble_mutex != NULL) {
            tal_mutex_lock(s_ble_mutex);
        }
        if (s_tx_count == 0 || s_phase != BLE_PHASE_READY ||
            s_conn_handle == TKL_BLE_GATT_INVALID_HANDLE ||
            s_midi_char_handle == TKL_BLE_GATT_INVALID_HANDLE) {
            if (s_ble_mutex != NULL) {
                tal_mutex_unlock(s_ble_mutex);
            }
            break;
        }
        packet = s_tx_queue[s_tx_head];
        s_tx_head = (uint8_t)((s_tx_head + 1u) % BLE_MIDI_TX_QUEUE_MAX);
        s_tx_count--;
        if (s_ble_mutex != NULL) {
            tal_mutex_unlock(s_ble_mutex);
        }

        rt = tkl_ble_gattc_write_without_rsp(s_conn_handle, s_midi_char_handle, packet.packet,
                                             sizeof(packet.packet));
        if (rt != OPRT_OK) {
            PR_WARN("[PIANO] BLE MIDI TX failed: %d", (int)rt);
            break;
        }
        sent++;
    }
}

static void __ble_midi_set_state(ble_midi_state_e st, const char *msg)
{
    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    s_status.state = st;
    if (msg != NULL) {
        snprintf(s_status.status_msg, sizeof(s_status.status_msg), "%s", msg);
    }
    s_status.scan_count = s_scan_count;
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
}

static bool __ble_midi_uuid128_eq(const TKL_BLE_UUID_T *uuid, const uint8_t *ref)
{
    if (uuid == NULL || ref == NULL || uuid->uuid_type != TKL_BLE_UUID_TYPE_128) {
        return FALSE;
    }
    return (memcmp(uuid->uuid.uuid128, ref, 16) == 0);
}

static bool __ble_midi_uuid_is_midi_svc(const TKL_BLE_UUID_T *uuid)
{
    if (uuid == NULL) {
        return FALSE;
    }
    if (uuid->uuid_type == TKL_BLE_UUID_TYPE_16 && uuid->uuid.uuid16 == 0x03B8) {
        return TRUE;
    }
    return __ble_midi_uuid128_eq(uuid, g_ble_midi_svc_uuid128);
}

static bool __ble_midi_name_is_piano_candidate(const char *name)
{
    static const char *const keywords[] = {
        "Fingersonic", "Keys", "Piano", "Keyboard", "MIDI", "midi", "GZUT",
        "CASIO", "YAMAHA", "ROLAND", "KORG",
    };
    uint8_t i = 0;

    if (name == NULL || name[0] == '\0') {
        return false;
    }

    for (i = 0; i < (uint8_t)(sizeof(keywords) / sizeof(keywords[0])); i++) {
        if (strstr(name, keywords[i]) != NULL) {
            return true;
        }
    }

    return false;
}

static bool __ble_midi_uuid128_eq_rev(const TKL_BLE_UUID_T *uuid, const uint8_t *ref)
{
    uint8_t i = 0;

    if (uuid == NULL || ref == NULL || uuid->uuid_type != TKL_BLE_UUID_TYPE_128) {
        return FALSE;
    }
    for (i = 0; i < 16; i++) {
        if (uuid->uuid.uuid128[i] != ref[15U - i]) {
            return FALSE;
        }
    }
    return TRUE;
}

static bool __ble_midi_uuid_is_midi_char(const TKL_BLE_UUID_T *uuid)
{
    if (uuid == NULL) {
        return FALSE;
    }
    if (__ble_midi_uuid128_eq(uuid, g_ble_midi_char_uuid128)) {
        return TRUE;
    }
    return __ble_midi_uuid128_eq_rev(uuid, g_ble_midi_char_uuid128);
}

/**
 * @brief Find or allocate peer advertisement cache slot
 * @param[in] addr peer address
 * @param[in] addr_type address type
 * @param[in] rssi RSSI
 * @return cache slot or NULL
 */
static ble_midi_peer_cache_t *__ble_midi_peer_get(const uint8_t *addr, uint8_t addr_type, int8_t rssi)
{
    uint8_t i = 0;
    ble_midi_peer_cache_t *free_slot = NULL;

    if (addr == NULL) {
        return NULL;
    }

    for (i = 0; i < BLE_MIDI_PEER_CACHE_MAX; i++) {
        if (s_peer_cache[i].used && memcmp(s_peer_cache[i].addr, addr, 6) == 0) {
            if (rssi > s_peer_cache[i].rssi) {
                s_peer_cache[i].rssi = rssi;
            }
            return &s_peer_cache[i];
        }
        if (!s_peer_cache[i].used && free_slot == NULL) {
            free_slot = &s_peer_cache[i];
        }
    }

    if (free_slot == NULL) {
        return NULL;
    }

    memset(free_slot, 0, sizeof(*free_slot));
    memcpy(free_slot->addr, addr, 6);
    free_slot->addr_type = addr_type;
    free_slot->rssi = rssi;
    free_slot->used = true;
    return free_slot;
}

/**
 * @brief GAP 0x2A00 read callback — update connected device label
 * @param[in] conn_handle connection handle
 * @param[in] name peer GAP device name
 * @param[in] arg unused
 * @return none
 */
static void __ble_midi_peer_name_done(uint16_t conn_handle, const char *name, void *arg)
{
    uint8_t i = 0;

    (void)conn_handle;
    (void)arg;
    if (name == NULL || name[0] == '\0') {
        return;
    }

    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    snprintf(s_status.device_name, sizeof(s_status.device_name), "%s", name);
    for (i = 0; i < s_scan_count; i++) {
        if (memcmp(s_scan_list[i].addr, s_target_addr.addr, 6) == 0) {
            snprintf(s_scan_list[i].name, sizeof(s_scan_list[i].name), "%s", name);
            break;
        }
    }
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
    PR_NOTICE("[PIANO] BLE peer GAP name: %s", name);
}

static void __ble_midi_log_nearby_peers(void)
{
    uint8_t i = 0;
    uint8_t shown = 0;

    if (s_adv_midi_hits > 0) {
        return;
    }

    PR_NOTICE("[PIANO] BLE scan: %u adv pkts, 0 MIDI UUID — nearby peers (max %u):",
              (unsigned)s_adv_total, (unsigned)BLE_MIDI_PEER_CACHE_MAX);
    for (i = 0; i < BLE_MIDI_PEER_CACHE_MAX && shown < 6; i++) {
        if (!s_peer_cache[i].used) {
            continue;
        }
        if (s_peer_cache[i].name[0] != '\0') {
            PR_NOTICE("[PIANO]   %s rssi=%d", s_peer_cache[i].name, (int)s_peer_cache[i].rssi);
        } else {
            PR_NOTICE("[PIANO]   ? %02X:%02X:%02X rssi=%d", s_peer_cache[i].addr[3], s_peer_cache[i].addr[4],
                      s_peer_cache[i].addr[5], (int)s_peer_cache[i].rssi);
        }
        shown++;
    }
    if (shown == 0) {
        PR_NOTICE("[PIANO]   (no named peers cached yet)");
    }
    PR_NOTICE("[PIANO] Only devices with MIDI UUID 0x03B8 appear in UI; phones/headsets are ignored.");
}

static void __ble_midi_scan_add(const ble_midi_peer_cache_t *peer, const TKL_BLE_GAP_ADV_REPORT_T *rep)
{
    uint8_t i = 0;
    ble_midi_scan_entry_t *slot = NULL;

    if (rep == NULL) {
        return;
    }

    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    for (i = 0; i < s_scan_count; i++) {
        if (memcmp(s_scan_list[i].addr, rep->peer_addr.addr, 6) == 0) {
            slot = &s_scan_list[i];
            break;
        }
    }
    if (slot == NULL && s_scan_count < BLE_MIDI_SCAN_LIST_MAX) {
        slot = &s_scan_list[s_scan_count++];
    }
    if (slot == NULL) {
        if (s_ble_mutex != NULL) {
            tal_mutex_unlock(s_ble_mutex);
        }
        return;
    }

    memcpy(slot->addr, rep->peer_addr.addr, 6);
    slot->addr_type = rep->peer_addr.type;
    slot->rssi = rep->rssi;
    ble_midi_profile_fill_scan_name(slot->name, sizeof(slot->name),
                                    peer != NULL ? &peer->ad : NULL,
                                    peer != NULL ? peer->name : NULL, slot->addr);
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
}

static bool __ble_midi_wait_host_ready(void)
{
    return ble_midi_stack_wait_sync(BLE_MIDI_HOST_SYNC_MS);
}

static OPERATE_RET __ble_midi_scan_stop_wait(void)
{
    uint32_t start = tal_system_get_millisecond();

    while (tkl_ble_gap_disc_active()) {
        (void)tkl_ble_gap_scan_stop();
        if ((tal_system_get_millisecond() - start) >= BLE_MIDI_SCAN_STOP_MS) {
            PR_ERR("[PIANO] BLE scan stop timeout");
            return OPRT_OS_ADAPTER_BLE_SCAN_STAOP_FAILED;
        }
        tal_system_sleep(20);
    }
    tal_system_sleep(BLE_MIDI_ADV_SETTLE_MS);
    return OPRT_OK;
}

static OPERATE_RET __ble_midi_scan_start(void)
{
    TKL_BLE_GAP_SCAN_PARAMS_T scan = {0};

    s_phase = BLE_PHASE_SCAN;
    s_adv_total = 0;
    s_adv_midi_hits = 0;
    ble_midi_scan_clear();
    memset(s_peer_cache, 0, sizeof(s_peer_cache));
    __ble_midi_set_state(BLE_MIDI_ST_SCANNING, "Scanning BLE MIDI...");
    PR_NOTICE("[PIANO] BLE scan start (active legacy MIDI UUID filter)");

    if (!__ble_midi_wait_host_ready()) {
        return OPRT_OS_ADAPTER_BLE_SCAN_START_FAILED;
    }

    /* Central scan cannot run while Tuya provisioning advertising is active. */
    (void)netcfg_stop(NETCFG_TUYA_BLE);
    (void)tal_ble_advertising_stop();
    (void)__ble_midi_scan_stop_wait();
    s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NONE;
    tkl_ble_gap_connect_set_addr_reverse(false);

    /* This keyboard is a legacy advertiser and already puts complete name + 128-bit MIDI UUID
     * in the ADV_IND or scan response. Active scan is still needed because several
     * keyboards only expose name/128-bit UUID in the scan response. */
    scan.extended = 0;
    scan.active = 1;
    scan.scan_phys = TKL_BLE_GAP_PHY_1MBPS;
    scan.interval = BLE_MIDI_SCAN_INTERVAL;
    scan.window = BLE_MIDI_SCAN_WINDOW;
    scan.timeout = 0;
    scan.scan_channel_map = 0x07;

    return tkl_ble_gap_scan_start(&scan);
}

static OPERATE_RET __ble_midi_connect_target(void)
{
    TKL_BLE_GAP_SCAN_PARAMS_T scan = {0};
    TKL_BLE_GAP_CONN_PARAMS_T conn = {0};
    TKL_BLE_GAP_ADDR_T peer = {0};
    OPERATE_RET rc = OPRT_OK;

    if (tkl_ble_gap_conn_active() || s_phase == BLE_PHASE_CONNECTING) {
        PR_NOTICE("[PIANO] BLE connect already in progress");
        return OPRT_OK;
    }

    if (__ble_midi_scan_stop_wait() != OPRT_OK) {
        PR_ERR("[PIANO] BLE connect aborted: scan stop failed");
        return OPRT_COM_ERROR;
    }

    s_phase = BLE_PHASE_CONNECTING;
    __ble_midi_set_state(BLE_MIDI_ST_CONNECTING, "Connecting...");

    scan.interval = 0x0010;
    scan.window = 0x0010;
    scan.active = 1;

    conn.conn_interval_min = 0x0018;
    conn.conn_interval_max = 0x0028;
    conn.conn_latency = 0;
    conn.conn_sup_timeout = 0x0258;
    conn.connection_timeout = BLE_MIDI_CONN_TIMEOUT_MS;

    PR_NOTICE("[PIANO] BLE connecting %02X:%02X:%02X:%02X:%02X:%02X type=%u",
              s_target_addr.addr[5], s_target_addr.addr[4], s_target_addr.addr[3], s_target_addr.addr[2],
              s_target_addr.addr[1], s_target_addr.addr[0], (unsigned)s_target_addr.type);

    memcpy(&peer, &s_target_addr, sizeof(peer));
    peer.type = s_target_addr_type_saved;
    if (s_connect_retry_stage == BLE_MIDI_CONNECT_RETRY_NOREV) {
        __ble_midi_addr_swap(peer.addr);
    }
    if (s_connect_retry_stage == BLE_MIDI_CONNECT_RETRY_REVERSE) {
        tkl_ble_gap_connect_set_addr_reverse(true);
    } else {
        tkl_ble_gap_connect_set_addr_reverse(false);
    }

    rc = tkl_ble_gap_connect(&peer, &scan, &conn);
    if (rc != OPRT_OK) {
        PR_ERR("[PIANO] BLE connect start failed: %d", (int)rc);
        s_phase = BLE_PHASE_IDLE;
        s_reconnect_at = tal_system_get_millisecond() + BLE_MIDI_RECONNECT_MS;
        __ble_midi_set_state(BLE_MIDI_ST_ERROR, "Connect failed");
    }
    return rc;
}

static void __ble_midi_gap_cb(TKL_BLE_GAP_PARAMS_EVT_T *p_event)
{
    if (p_event == NULL || !s_ble_running) {
        return;
    }

    switch (p_event->type) {
    case TKL_BLE_GAP_EVT_ADV_REPORT: {
        const TKL_BLE_GAP_ADV_REPORT_T *rep = &p_event->gap_event.adv_report;
        ble_midi_peer_cache_t *peer = NULL;
        ble_midi_peer_cache_t direct = {0};
        char direct_name[BLE_MIDI_NAME_MAX] = {0};
        bool direct_has_service = false;
        bool direct_is_candidate = false;
        uint8_t idx = 0;

        if (rep->data.p_data == NULL || rep->data.length == 0) {
            break;
        }

        s_adv_total++;
        if ((s_adv_total % 50) == 1) {
            PR_DEBUG("[PIANO] BLE adv packets: %u (MIDI hits: %u)", (unsigned)s_adv_total,
                     (unsigned)s_adv_midi_hits);
        }
        if ((s_adv_total % BLE_MIDI_NEARBY_LOG_INTERVAL) == 0 && s_adv_midi_hits == 0) {
            __ble_midi_log_nearby_peers();
        }

        direct_has_service = ble_midi_profile_ad_has_service(rep->data.p_data, rep->data.length);
        (void)ble_midi_profile_ad_parse_name(rep->data.p_data, rep->data.length,
                                             direct_name, sizeof(direct_name));
        direct_is_candidate = __ble_midi_name_is_piano_candidate(direct_name);

        peer = __ble_midi_peer_get(rep->peer_addr.addr, rep->peer_addr.type, rep->rssi);
        if (peer == NULL && (direct_has_service || direct_is_candidate)) {
            memcpy(direct.addr, rep->peer_addr.addr, 6);
            direct.addr_type = rep->peer_addr.type;
            direct.rssi = rep->rssi;
            snprintf(direct.name, sizeof(direct.name), "%s", direct_name);
            peer = &direct;
        } else if (peer == NULL) {
            break;
        }

        ble_midi_profile_ad_store(&peer->ad, rep->adv_type == TKL_BLE_RSP_DATA, rep->data.p_data,
                                  rep->data.length);
        (void)ble_midi_profile_ad_cache_get_name(&peer->ad, peer->name, sizeof(peer->name));

        if (!direct_has_service && !ble_midi_profile_ad_cache_has_service(&peer->ad)) {
            if (!__ble_midi_name_is_piano_candidate(peer->name)) {
                break;
            }
            PR_NOTICE("[PIANO] BLE MIDI name-only candidate: %s", peer->name);
        }

        s_adv_midi_hits++;
        __ble_midi_scan_add(peer, rep);
        idx = (s_scan_count > 0) ? (uint8_t)(s_scan_count - 1) : 0;
        PR_NOTICE("[PIANO] BLE MIDI device: %s rssi=%d", s_scan_list[idx].name, (int)rep->rssi);

        if (s_phase == BLE_PHASE_SCAN) {
            __ble_midi_set_state(BLE_MIDI_ST_SCANNING, "Tap Connect on a device");
        }
        break;
    }
    case TKL_BLE_GAP_EVT_CONNECT: {
        if (p_event->result != 0) {
            PR_ERR("[PIANO] BLE connect failed: status=0x%02x", (unsigned)p_event->result);
            if (s_connect_retry_stage == BLE_MIDI_CONNECT_RETRY_NONE) {
                s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_REVERSE;
                s_target_addr.type = s_target_addr_type_saved;
                s_phase = BLE_PHASE_IDLE;
                s_connect_pending = true;
                __ble_midi_set_state(BLE_MIDI_ST_CONNECTING, "Retry reversed addr...");
                PR_NOTICE("[PIANO] BLE connect retry with byte-reversed addr");
                break;
            }
            if (s_connect_retry_stage == BLE_MIDI_CONNECT_RETRY_REVERSE) {
                s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NOREV;
                s_target_addr.type = s_target_addr_type_saved;
                s_phase = BLE_PHASE_IDLE;
                s_connect_pending = true;
                __ble_midi_set_state(BLE_MIDI_ST_CONNECTING, "Retry swapped addr...");
                PR_NOTICE("[PIANO] BLE connect retry with alternate addr byte order");
                break;
            }
            s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NONE;
            tkl_ble_gap_connect_set_addr_reverse(false);
            s_target_addr.type = s_target_addr_type_saved;
            __ble_midi_set_state(BLE_MIDI_ST_ERROR, "Connect failed");
            s_phase = BLE_PHASE_IDLE;
            s_connect_pending = false;
            s_reconnect_at = tal_system_get_millisecond() + BLE_MIDI_RECONNECT_MS;
            break;
        }
        s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NONE;
        s_conn_handle = p_event->conn_handle;
        s_phase = BLE_PHASE_DISC_SVC;
        (void)tkl_ble_gattc_read_peer_device_name(s_conn_handle, __ble_midi_peer_name_done, NULL);
        (void)tkl_ble_gattc_all_service_discovery(s_conn_handle);
        break;
    }
    case TKL_BLE_GAP_EVT_DISCONNECT: {
        s_conn_handle = TKL_BLE_GATT_INVALID_HANDLE;
        s_midi_char_handle = TKL_BLE_GATT_INVALID_HANDLE;
        s_notify_seen = false;
        __ble_midi_tx_clear();
        if (s_ble_running) {
            __ble_midi_set_state(BLE_MIDI_ST_SCANNING, "Disconnected, rescanning...");
            s_phase = BLE_PHASE_IDLE;
            s_reconnect_at = tal_system_get_millisecond() + 500;
        }
        break;
    }
    default:
        break;
    }
}

static void __ble_midi_gatt_cb(TKL_BLE_GATT_PARAMS_EVT_T *p_event)
{
    uint8_t i = 0;
    uint8_t cccd_on[2] = {0x01, 0x00};

    if (p_event == NULL || !s_ble_running) {
        return;
    }

    switch (p_event->type) {
    case TKL_BLE_GATT_EVT_PRIM_SEV_DISCOVERY: {
        if (p_event->result != OPRT_OK) {
            __ble_midi_set_state(BLE_MIDI_ST_ERROR, "Service discovery failed");
            break;
        }
        for (i = 0; i < p_event->gatt_event.svc_disc.svc_num; i++) {
            if (__ble_midi_uuid_is_midi_svc(&p_event->gatt_event.svc_disc.services[i].uuid)) {
                s_svc_start = p_event->gatt_event.svc_disc.services[i].start_handle;
                s_svc_end = p_event->gatt_event.svc_disc.services[i].end_handle;
                s_phase = BLE_PHASE_DISC_CHAR;
                (void)tkl_ble_gattc_all_char_discovery(p_event->conn_handle, s_svc_start, s_svc_end);
                return;
            }
        }
        __ble_midi_set_state(BLE_MIDI_ST_ERROR, "MIDI service not found");
        break;
    }
    case TKL_BLE_GATT_EVT_CHAR_DISCOVERY: {
        if (p_event->result != OPRT_OK) {
            __ble_midi_set_state(BLE_MIDI_ST_ERROR, "Char discovery failed");
            break;
        }
        for (i = 0; i < p_event->gatt_event.char_disc.char_num; i++) {
            if (__ble_midi_uuid_is_midi_char(&p_event->gatt_event.char_disc.characteristics[i].uuid)) {
                s_midi_char_handle = p_event->gatt_event.char_disc.characteristics[i].handle;
                s_phase = BLE_PHASE_DISC_DESC;
                (void)tkl_ble_gattc_char_desc_discovery(p_event->conn_handle, s_midi_char_handle, 0xFFFF);
                return;
            }
        }
        /* BLE-MIDI service exposes a single I/O characteristic; accept sole result if UUID layout differs. */
        if (p_event->gatt_event.char_disc.char_num == 1) {
            s_midi_char_handle = p_event->gatt_event.char_disc.characteristics[0].handle;
            s_phase = BLE_PHASE_DISC_DESC;
            PR_NOTICE("[PIANO] BLE MIDI char fallback handle=0x%04x", (unsigned)s_midi_char_handle);
            (void)tkl_ble_gattc_char_desc_discovery(p_event->conn_handle, s_midi_char_handle, 0xFFFF);
            return;
        }
        PR_ERR("[PIANO] MIDI char not found (count=%u)", (unsigned)p_event->gatt_event.char_disc.char_num);
        __ble_midi_set_state(BLE_MIDI_ST_ERROR, "MIDI char not found");
        break;
    }
    case TKL_BLE_GATT_EVT_CHAR_DESC_DISCOVERY: {
        if (p_event->result != OPRT_OK) {
            __ble_midi_set_state(BLE_MIDI_ST_ERROR, "CCCD discovery failed");
            break;
        }
        if (p_event->gatt_event.desc_disc.cccd_handle == 0) {
            PR_ERR("[PIANO] MIDI CCCD handle missing");
            __ble_midi_set_state(BLE_MIDI_ST_ERROR, "CCCD not found");
            break;
        }
        /* CCCD requires ATT Write Request (nRF: enable Notifications on 0x2902). */
        if (tkl_ble_gattc_write(p_event->conn_handle, p_event->gatt_event.desc_disc.cccd_handle, cccd_on,
                                sizeof(cccd_on)) != OPRT_OK) {
            PR_ERR("[PIANO] BLE CCCD write failed handle=0x%04x",
                   (unsigned)p_event->gatt_event.desc_disc.cccd_handle);
            __ble_midi_set_state(BLE_MIDI_ST_ERROR, "CCCD write failed");
            break;
        }
        s_notify_seen = false;
        s_phase = BLE_PHASE_READY;
        __ble_midi_set_state(BLE_MIDI_ST_CONNECTED, "BLE MIDI connected");
        PR_NOTICE("[PIANO] BLE MIDI ready: %s (CCCD=0x%04x char=0x%04x notify on)",
                  s_status.device_name, (unsigned)p_event->gatt_event.desc_disc.cccd_handle,
                  (unsigned)s_midi_char_handle);
        break;
    }
    case TKL_BLE_GATT_EVT_NOTIFY_INDICATE_RX: {
        const TKL_BLE_DATA_REPORT_T *rep = &p_event->gatt_event.data_report;
        uint16_t n = 0;

        if (rep->report.p_data == NULL || rep->report.length == 0) {
            break;
        }
        if (!s_notify_seen) {
            uint8_t dump_len = rep->report.length > 8 ? 8 : rep->report.length;

            s_notify_seen = true;
            PR_NOTICE("[PIANO] BLE MIDI first notify len=%u handle=0x%04x",
                      (unsigned)rep->report.length, (unsigned)rep->char_handle);
            for (n = 0; n < dump_len; n++) {
                PR_DEBUG("[PIANO]   notify[%u]=0x%02x", (unsigned)n, (unsigned)rep->report.p_data[n]);
            }
        }
        ble_midi_pipe_feed_pdu(rep->report.p_data, rep->report.length);
        break;
    }
    default:
        break;
    }
}

static void __ble_midi_thread(void *arg)
{
    uint32_t now = 0;

    (void)arg;
    s_ble_thread_active = true;

    if (!s_ble_stack_ok) {
        if (ble_midi_stack_boot_central() != OPRT_OK) {
            __ble_midi_set_state(BLE_MIDI_ST_ERROR, "BLE stack init failed");
            s_ble_running = false;
            s_ble_thread_active = false;
            return;
        }
        s_ble_stack_ok = true;
        PR_NOTICE("[PIANO] BLE MIDI central ready (reuse Tuya BLE stack)");
    }
    /* Peripheral mode registers its own handlers; re-bind central on every start. */
    tkl_ble_gap_callback_register(__ble_midi_gap_cb);
    tkl_ble_gatt_callback_register(__ble_midi_gatt_cb);

    if (!__ble_midi_wait_host_ready()) {
        __ble_midi_set_state(BLE_MIDI_ST_ERROR, "BLE host not synced");
        s_ble_running = false;
        s_ble_thread_active = false;
        return;
    }

    tuya_ble_set_central_busy(true);

    if (__ble_midi_scan_start() != OPRT_OK) {
        __ble_midi_set_state(BLE_MIDI_ST_ERROR, "BLE scan failed");
    }

    while (s_ble_running) {
        now = tal_system_get_millisecond();
        __ble_midi_tx_drain();
        if (s_rescan_req) {
            s_rescan_req = false;
            s_connect_pending = false;
            s_connect_pending_flag = false;
            s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NONE;
            tkl_ble_gap_connect_set_addr_reverse(false);
            if (s_conn_handle != TKL_BLE_GATT_INVALID_HANDLE) {
                (void)tkl_ble_gap_disconnect(s_conn_handle,
                                             TKL_BLE_HCI_LOCAL_HOST_TERMINATED_CONNECTION);
                s_phase = BLE_PHASE_IDLE;
                s_reconnect_at = now + 500;
                __ble_midi_set_state(BLE_MIDI_ST_SCANNING, "Restarting scan...");
            } else if (s_phase == BLE_PHASE_CONNECTING) {
                s_phase = BLE_PHASE_IDLE;
                s_reconnect_at = now + 500;
                __ble_midi_set_state(BLE_MIDI_ST_SCANNING, "Connect retry...");
            } else {
                (void)__ble_midi_scan_start();
            }
        }
        if (s_disconnect_req) {
            s_disconnect_req = false;
            if (s_conn_handle != TKL_BLE_GATT_INVALID_HANDLE) {
                (void)tkl_ble_gap_disconnect(s_conn_handle,
                                             TKL_BLE_HCI_LOCAL_HOST_TERMINATED_CONNECTION);
                __ble_midi_set_state(BLE_MIDI_ST_SCANNING, "Disconnecting...");
            } else {
                s_phase = BLE_PHASE_IDLE;
                s_reconnect_at = now + 500;
                __ble_midi_set_state(BLE_MIDI_ST_SCANNING, "Disconnected, rescanning...");
            }
        }
        if (s_connect_pending_flag) {
            s_connect_pending = true;
            s_connect_pending_flag = false;
        }
        if (s_connect_pending && (s_phase == BLE_PHASE_SCAN || s_phase == BLE_PHASE_IDLE)) {
            s_connect_pending = false;
            if (__ble_midi_connect_target() != OPRT_OK) {
                s_connect_pending = true;
            }
        }
        if (s_phase == BLE_PHASE_IDLE && s_reconnect_at != 0 && now >= s_reconnect_at) {
            s_reconnect_at = 0;
            (void)__ble_midi_scan_start();
        }
        tal_system_sleep(10);
    }

    if (s_conn_handle != TKL_BLE_GATT_INVALID_HANDLE) {
        (void)tkl_ble_gap_disconnect(s_conn_handle, TKL_BLE_HCI_LOCAL_HOST_TERMINATED_CONNECTION);
        s_conn_handle = TKL_BLE_GATT_INVALID_HANDLE;
    }
    (void)tkl_ble_gap_scan_stop();
    tuya_ble_set_central_busy(false);
    s_ble_thread_active = false;
}

OPERATE_RET ble_midi_init(void)
{
    if (s_ble_mutex == NULL) {
        if (tal_mutex_create_init(&s_ble_mutex) != OPRT_OK) {
            return OPRT_MALLOC_FAILED;
        }
    }
    memset(&s_status, 0, sizeof(s_status));
    s_status.state = BLE_MIDI_ST_OFF;
    snprintf(s_status.status_msg, sizeof(s_status.status_msg), "%s", "BLE off");
    return OPRT_OK;
}

OPERATE_RET ble_midi_start(void)
{
    THREAD_CFG_T thrd = {0};

    if (s_ble_running || s_ble_thread != NULL) {
        return OPRT_OK;
    }

    s_ble_running = true;
    thrd.stackDepth = BLE_MIDI_THREAD_STACK;
    thrd.priority = 4;
    thrd.thrdname = "ble_midi";
    thrd.psram_mode = 0;

    if (tal_thread_create_and_start(&s_ble_thread, NULL, NULL, __ble_midi_thread, NULL, &thrd) != OPRT_OK) {
        s_ble_running = false;
        return OPRT_COM_ERROR;
    }
    return OPRT_OK;
}

void ble_midi_stop(void)
{
    uint32_t start = 0;

    s_ble_running = false;
    s_connect_pending = false;
    s_connect_pending_flag = false;
    s_disconnect_req = false;
    s_rescan_req = false;
    s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NONE;
    __ble_midi_tx_clear();
    tuya_ble_set_central_busy(false);
    if (s_conn_handle != TKL_BLE_GATT_INVALID_HANDLE) {
        (void)tkl_ble_gap_disconnect(s_conn_handle, TKL_BLE_HCI_LOCAL_HOST_TERMINATED_CONNECTION);
        s_conn_handle = TKL_BLE_GATT_INVALID_HANDLE;
    }
    (void)tkl_ble_gap_scan_stop();

    start = tal_system_get_millisecond();
    while (s_ble_thread_active && (tal_system_get_millisecond() - start) < BLE_MIDI_THREAD_JOIN_MS) {
        tal_system_sleep(20);
    }

    if (s_ble_thread != NULL) {
        tal_thread_delete(s_ble_thread);
        s_ble_thread = NULL;
    }
    s_phase = BLE_PHASE_IDLE;
    __ble_midi_set_state(BLE_MIDI_ST_OFF, "BLE off");
}

OPERATE_RET ble_midi_disconnect(void)
{
    if (!s_ble_running) {
        return OPRT_OK;
    }
    s_disconnect_req = true;
    PR_NOTICE("[PIANO] BLE MIDI disconnect requested");
    return OPRT_OK;
}

OPERATE_RET ble_midi_rescan(void)
{
    if (!s_ble_running) {
        return OPRT_OK;
    }
    s_rescan_req = true;
    PR_NOTICE("[PIANO] BLE MIDI rescan requested");
    return OPRT_OK;
}

BOOL_T ble_midi_is_running(void)
{
    return s_ble_running ? TRUE : FALSE;
}

BOOL_T ble_midi_is_connected(void)
{
    if (!s_ble_running || s_phase != BLE_PHASE_READY ||
        s_conn_handle == TKL_BLE_GATT_INVALID_HANDLE ||
        s_midi_char_handle == TKL_BLE_GATT_INVALID_HANDLE) {
        return FALSE;
    }
    return TRUE;
}

OPERATE_RET ble_midi_get_status(ble_midi_status_t *out)
{
    if (out == NULL) {
        return OPRT_INVALID_PARM;
    }
    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    *out = s_status;
    out->scan_count = s_scan_count;
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
    return OPRT_OK;
}

uint8_t ble_midi_scan_count(void)
{
    uint8_t count = 0;

    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    count = s_scan_count;
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
    return count;
}

void ble_midi_scan_clear(void)
{
    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    s_scan_count = 0;
    memset(s_scan_list, 0, sizeof(s_scan_list));
    s_status.scan_count = 0;
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
}

OPERATE_RET ble_midi_scan_get(uint8_t index, ble_midi_scan_entry_t *out)
{
    OPERATE_RET rt = OPRT_OK;

    if (out == NULL) {
        return OPRT_INVALID_PARM;
    }
    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    if (index >= s_scan_count) {
        rt = OPRT_INVALID_PARM;
    } else {
        *out = s_scan_list[index];
    }
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }
    return rt;
}

OPERATE_RET ble_midi_connect_index(uint8_t index)
{
    ble_midi_scan_entry_t pick = {0};

    if (!s_ble_running) {
        PR_ERR("[PIANO] BLE connect ignored: not running");
        return OPRT_INVALID_PARM;
    }
    if (s_ble_mutex != NULL) {
        tal_mutex_lock(s_ble_mutex);
    }
    if (index >= s_scan_count) {
        if (s_ble_mutex != NULL) {
            tal_mutex_unlock(s_ble_mutex);
        }
        PR_ERR("[PIANO] BLE connect ignored: index %u >= count %u", (unsigned)index, (unsigned)s_scan_count);
        return OPRT_INVALID_PARM;
    }
    pick = s_scan_list[index];
    if (s_ble_mutex != NULL) {
        tal_mutex_unlock(s_ble_mutex);
    }

    memcpy(s_target_addr.addr, pick.addr, 6);
    s_target_addr.type = pick.addr_type;
    s_target_addr_type_saved = pick.addr_type;
    snprintf(s_status.device_name, sizeof(s_status.device_name), "%s", pick.name);
    s_status.rssi = pick.rssi;
    s_connect_retry_stage = BLE_MIDI_CONNECT_RETRY_NONE;
    tkl_ble_gap_connect_set_addr_reverse(false);
    s_connect_pending_flag = true;
    PR_NOTICE("[PIANO] BLE connect requested: #%u %s %02X:%02X:%02X:%02X:%02X:%02X type=%u",
              (unsigned)index, pick.name, pick.addr[5], pick.addr[4], pick.addr[3], pick.addr[2], pick.addr[1],
              pick.addr[0], (unsigned)pick.addr_type);
    return OPRT_OK;
}

OPERATE_RET ble_midi_send_note(uint8_t channel, uint8_t note, uint8_t velocity, bool active)
{
    ble_midi_tx_packet_t packet = {0};
    uint16_t timestamp = 0;
    uint8_t tail = 0;

    if (channel > 15u || note > 127u) {
        return OPRT_INVALID_PARM;
    }
    if (velocity > 127u) {
        velocity = 127u;
    }
    if (active && velocity == 0u) {
        velocity = 1u;
    }
    if (!active) {
        velocity = 0u;
    }
    if (s_ble_mutex == NULL) {
        return OPRT_NOT_FOUND;
    }

    timestamp = (uint16_t)((tal_system_get_millisecond() / 3u) & 0x1FFFu);
    packet.packet[0] = (uint8_t)(0x80u | (timestamp >> 7));
    packet.packet[1] = (uint8_t)(0x80u | (timestamp & 0x7Fu));
    packet.packet[2] = (uint8_t)((active ? 0x90u : 0x80u) | (channel & 0x0Fu));
    packet.packet[3] = note;
    packet.packet[4] = velocity;

    tal_mutex_lock(s_ble_mutex);
    if (!s_ble_running || s_phase != BLE_PHASE_READY ||
        s_conn_handle == TKL_BLE_GATT_INVALID_HANDLE ||
        s_midi_char_handle == TKL_BLE_GATT_INVALID_HANDLE) {
        tal_mutex_unlock(s_ble_mutex);
        return OPRT_NOT_FOUND;
    }
    if (s_tx_count >= BLE_MIDI_TX_QUEUE_MAX) {
        tal_mutex_unlock(s_ble_mutex);
        return OPRT_MALLOC_FAILED;
    }
    tail = s_tx_tail;
    s_tx_queue[tail] = packet;
    s_tx_tail = (uint8_t)((s_tx_tail + 1u) % BLE_MIDI_TX_QUEUE_MAX);
    s_tx_count++;
    tal_mutex_unlock(s_ble_mutex);
    return OPRT_OK;
}

#else

OPERATE_RET ble_midi_init(void)
{
    return OPRT_NOT_SUPPORTED;
}

OPERATE_RET ble_midi_start(void)
{
    return OPRT_NOT_SUPPORTED;
}

void ble_midi_stop(void)
{
}

OPERATE_RET ble_midi_disconnect(void)
{
    return OPRT_NOT_SUPPORTED;
}

OPERATE_RET ble_midi_rescan(void)
{
    return OPRT_NOT_SUPPORTED;
}

BOOL_T ble_midi_is_running(void)
{
    return FALSE;
}

BOOL_T ble_midi_is_connected(void)
{
    return FALSE;
}

OPERATE_RET ble_midi_get_status(ble_midi_status_t *out)
{
    (void)out;
    return OPRT_NOT_SUPPORTED;
}

uint8_t ble_midi_scan_count(void)
{
    return 0;
}

void ble_midi_scan_clear(void)
{
}

OPERATE_RET ble_midi_scan_get(uint8_t index, ble_midi_scan_entry_t *out)
{
    (void)index;
    (void)out;
    return OPRT_NOT_SUPPORTED;
}

OPERATE_RET ble_midi_connect_index(uint8_t index)
{
    (void)index;
    return OPRT_NOT_SUPPORTED;
}

OPERATE_RET ble_midi_send_note(uint8_t channel, uint8_t note, uint8_t velocity, bool active)
{
    (void)channel;
    (void)note;
    (void)velocity;
    (void)active;
    return OPRT_NOT_SUPPORTED;
}

#endif
