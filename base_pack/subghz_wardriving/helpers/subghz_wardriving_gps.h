#pragma once

#include <furi_hal.h>
#include <flipper_application/flipper_application.h>
#include <gps/gps.h>
#include "subghz_wardriving_geo.h"
#include "ubox.h"

#define RX_BUF_SIZE 1024

// The app and the plugin share the structs below: raise it whenever one of them changes
#define SUBGHZ_GPS_PLUGIN_VERSION 4

// Order matches the config menu.
typedef enum {
    SubGhzGpsProtocolOff,
    SubGhzGpsProtocolRpc,
    SubGhzGpsProtocolNmea,
    SubGhzGpsProtocolUbox,
} SubGhzGpsProtocol;

// UART pins the GPS module is wired to. Order matches the config menu.
typedef enum {
    SubGhzGpsPinsUsart, // 13/14 (TX/RX)
    SubGhzGpsPinsLpuart, // 15/16 (TX/RX), e.g. boards with an ESP32 on 13/14
    SubGhzGpsPinsCount,
} SubGhzGpsPins;

#define SUBGHZ_GPS_BAUDRATE_COUNT 6
extern const uint32_t subghz_gps_baudrates[SUBGHZ_GPS_BAUDRATE_COUNT];

/** Everything GPS can be. All screens show one of these, see subghz_gps_report() */
typedef enum {
    SubGhzGpsStateOff,
    SubGhzGpsStateFailed, // the plugin did not load
    SubGhzGpsStateWaiting, // the module was just started
    SubGhzGpsStateNoData, // nothing comes from the module
    SubGhzGpsStateUnreadable, // bytes come, but no message
    SubGhzGpsStateSearching, // the module talks, but has no position
    SubGhzGpsStateNoPhone,
    SubGhzGpsStatePhoneQuiet, // connected, but no position came
    SubGhzGpsStatePhoneDenied,
    SubGhzGpsStatePhoneDisabled,
    SubGhzGpsStatePhoneUnsupported,
    SubGhzGpsStateReady,
    SubGhzGpsStateCount,
} SubGhzGpsState;

// UTC from a module, the Flipper's own clock for a phone. hour is -1 while not known
typedef struct {
    int8_t hour;
    int8_t minute;
    int8_t second;
} SubGhzGpsTime;

/** What the source has told so far. Only the source writes it, times are in ticks */
typedef struct {
    uint32_t started;

    SubGhzGeoPoint point; // the last one that was valid
    SubGhzGpsTime time; // of that point
    uint32_t point_at;
    bool point_seen;

    int16_t satellites; // -1 until told

    // A module
    uint32_t message_at;
    bool message_seen;
    volatile uint32_t byte_at; // these two are written in the UART interrupt
    volatile uint32_t bytes_unread; // since the last message

    // A phone
    bool phone_linked;
    GpsStatus phone_status;
} SubGhzGpsFacts;

typedef struct {
    SubGhzGpsState state;
    SubGhzGeoPoint here; // known only when Ready
    SubGhzGpsTime time;
    int16_t satellites;
} SubGhzGpsReport;

typedef struct SubGhzGPS SubGhzGPS;

struct SubGhzGPS {
    FlipperApplication* plugin_app; // set for the UART plugin, NULL for inline RPC
    FuriThread* thread;
    FuriStreamBuffer* rx_stream;
    uint8_t rx_buf[RX_BUF_SIZE];
    FuriHalSerialHandle* serial_handle;
    SubGhzGpsProtocol protocol;
    uint32_t baudrate;
    SubGhzGpsPins pins;
    UboxRx ubox;

    // inline RPC transport (RECORD_GPS), unused by the UART plugin
    Gps* rpc;
    FuriTimer* rpc_timer;
    uint32_t rpc_last_rx;

    FuriMutex* mutex; // guards the facts
    SubGhzGpsFacts facts;

    void (*deinit)(SubGhzGPS* subghz_gps);
};

/** The one answer to "how is GPS doing", for a source started from @p protocol.
 *
 * @param subghz_gps  the source, NULL if off or failed
 */
SubGhzGpsReport subghz_gps_report(SubGhzGPS* subghz_gps, SubGhzGpsProtocol protocol);

/** The same without the source, at tick @p now */
SubGhzGpsState
    subghz_gps_facts_state(const SubGhzGpsFacts* facts, SubGhzGpsProtocol protocol, uint32_t now);

/** A source that has told nothing yet */
void subghz_gps_facts_reset(SubGhzGpsFacts* facts, uint32_t now);

/**
 * Load the UART GPS plugin (.fal) for NMEA or Ubox.
 *
 * @return SubGhzGPS* object, or NULL on load failure
*/
SubGhzGPS*
    subghz_gps_plugin_init(SubGhzGpsProtocol protocol, uint32_t baudrate, SubGhzGpsPins pins);

/**
 * Unload the UART GPS plugin.
*/
void subghz_gps_plugin_deinit(SubGhzGPS* subghz_gps);

/**
 * Start the inline RPC GPS source (RECORD_GPS, companion over USB/BLE).
 * No plugin is loaded. Returns a SubGhzGPS with the same data contract.
*/
SubGhzGPS* subghz_gps_rpc_start(void);

/**
 * Stop the inline RPC GPS source.
*/
void subghz_gps_rpc_stop(SubGhzGPS* subghz_gps);

/**
 * Stop and free whatever GPS source is active (UART plugin or inline RPC).
 * NULL-safe.
*/
void subghz_gps_stop(SubGhzGPS* subghz_gps);

/**
 * Reconcile the active GPS source with the current settings.
 *
 * Loads, reloads (on protocol, baudrate or pins change) or unloads the source
 * so it matches @p protocol / @p baudrate / @p pins. A no-op when the running
 * source already matches, so it is cheap to call before every Read. Call as:
 *     subghz->gps = subghz_gps_apply(subghz->gps, protocol, baudrate, pins);
 *
 * @param current  currently active source, or NULL if none
 * @return the source that now matches the settings, or NULL if protocol is off
 *         (or a UART plugin failed to load)
*/
SubGhzGPS* subghz_gps_apply(
    SubGhzGPS* current,
    SubGhzGpsProtocol protocol,
    uint32_t baudrate,
    SubGhzGpsPins pins);
