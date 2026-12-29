#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void ams_client_init(void);
uint16_t ams_conn_handle(void);
void ble_send_remote_command(uint16_t conn_handle, uint8_t command_id);

#ifdef __cplusplus
}
#endif