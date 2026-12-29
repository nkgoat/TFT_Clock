#pragma once
#include "Arduino.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include <stdint.h>

typedef enum {
    AMS_EV_CONNECTED,
    AMS_EV_DISCONNECTED,
    AMS_EV_TRACK,
    AMS_EV_PLAYBACK,
    AMS_EV_QUEUE,
    AMS_EV_VOLUME,
} ams_event_type_t;

typedef struct {
    ams_event_type_t type;
    char title[128];
    char artist[128];
    char album[128];
    uint32_t duration_ms;
    uint8_t playback_state;
    uint8_t shuffle, repeat, volume;
    uint32_t elapsed_sec;
} ams_event_t;

void ams_bridge_init(void);
#ifdef __cplusplus
extern "C"
#endif
void ams_bridge_post(const ams_event_t *ev);
void ams_bridge_poll(void);