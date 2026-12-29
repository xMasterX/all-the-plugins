#include "subghz_wardriving_gps.h"

#define RPC_STREAM_FREQ       10
#define RPC_POLL_PERIOD_MS    1000
#define RPC_STREAM_TIMEOUT_MS 3000

static void subghz_gps_rpc_callback(GpsStatus status, const GpsLocation* location, void* context) {
    SubGhzGPS* subghz_gps = context;
    SubGhzGpsFacts* facts = &subghz_gps->facts;

    furi_mutex_acquire(subghz_gps->mutex, FuriWaitForever);
    subghz_gps->rpc_last_rx = furi_get_tick();
    facts->phone_linked = true;
    facts->phone_status = status;
    if(status == GpsStatusOk && location) {
        const SubGhzGeoPoint point = {location->latitude * 1e-7f, location->longitude * 1e-7f};
        facts->satellites = location->satellites;
        if(subghz_geo_is_known(point)) {
            // A phone sends no time
            DateTime datetime;
            furi_hal_rtc_get_datetime(&datetime);
            facts->point = point;
            facts->time = (SubGhzGpsTime){datetime.hour, datetime.minute, datetime.second};
            facts->point_at = furi_get_tick();
            facts->point_seen = true;
        }
    } else {
        // Turned off or forbidden: that is news, unlike a pause
        facts->point_seen = false;
    }
    furi_mutex_release(subghz_gps->mutex);
}

static void subghz_gps_rpc_request(SubGhzGPS* subghz_gps) {
    // Not under the lock: the service waits for the callback, which takes it
    const bool linked = gps_request_stream(subghz_gps->rpc, RPC_STREAM_FREQ);
    furi_mutex_acquire(subghz_gps->mutex, FuriWaitForever);
    subghz_gps->facts.phone_linked = linked;
    // What the last phone answered says nothing about the next one
    if(!linked) subghz_gps->facts.phone_status = GpsStatusOk;
    furi_mutex_release(subghz_gps->mutex);
}

static void subghz_gps_rpc_poll(void* context) {
    SubGhzGPS* subghz_gps = context;
    furi_mutex_acquire(subghz_gps->mutex, FuriWaitForever);
    const uint32_t last_rx = subghz_gps->rpc_last_rx;
    furi_mutex_release(subghz_gps->mutex);
    if(furi_get_tick() - last_rx >= furi_ms_to_ticks(RPC_STREAM_TIMEOUT_MS)) {
        subghz_gps_rpc_request(subghz_gps);
    }
}

SubGhzGPS* subghz_gps_rpc_start(void) {
    SubGhzGPS* subghz_gps = malloc(sizeof(SubGhzGPS));
    memset(subghz_gps, 0, sizeof(SubGhzGPS));

    subghz_gps->plugin_app = NULL;
    subghz_gps->protocol = SubGhzGpsProtocolRpc;
    subghz_gps->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    subghz_gps_facts_reset(&subghz_gps->facts, furi_get_tick());

    subghz_gps->rpc = furi_record_open(RECORD_GPS);
    gps_set_location_callback(subghz_gps->rpc, subghz_gps_rpc_callback, subghz_gps);

    subghz_gps_rpc_request(subghz_gps);
    subghz_gps->rpc_timer =
        furi_timer_alloc(subghz_gps_rpc_poll, FuriTimerTypePeriodic, subghz_gps);
    furi_timer_start(subghz_gps->rpc_timer, furi_ms_to_ticks(RPC_POLL_PERIOD_MS));

    return subghz_gps;
}

void subghz_gps_rpc_stop(SubGhzGPS* subghz_gps) {
    furi_assert(subghz_gps);

    furi_timer_stop(subghz_gps->rpc_timer);
    furi_timer_free(subghz_gps->rpc_timer);

    gps_stop_stream(subghz_gps->rpc);
    gps_set_location_callback(subghz_gps->rpc, NULL, NULL);
    furi_record_close(RECORD_GPS);

    furi_mutex_free(subghz_gps->mutex);
    free(subghz_gps);
}
