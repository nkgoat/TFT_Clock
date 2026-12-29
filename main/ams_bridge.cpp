#include "ams_bridge.h"
#include "ble_ams.h"
#include "main_ui.h"

static QueueHandle_t q = nullptr;

void ams_bridge_init() {
    q=xQueueCreate(16, sizeof(ams_event_t));
}

void ams_bridge_post(const ams_event_t *ev) {
    if (q) xQueueSend(q, ev, 0);
}

void ams_bridge_poll() {
    ams_event_t ev;
    while (q && xQueueReceive(q, &ev, 0) == pdTRUE) {
        switch (ev.type) {
            case AMS_EV_CONNECTED:
                setConnectionState(true);
                break;
            case AMS_EV_DISCONNECTED:
                setConnectionState(false);
                break;
            case AMS_EV_TRACK:
                setTrack(ev.title, ev.artist, ev.album, ev.duration_ms/1000);
                break;
            case AMS_EV_PLAYBACK:
                setPlaying(ev.playback_state == PlaybackStatePlaying);
                setElapsedFromAms(ev.elapsed_sec);
                break;
            case AMS_EV_QUEUE:
            case AMS_EV_VOLUME: break;
        }
    }
}