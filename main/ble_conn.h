#ifndef BLE_CONN_H
#define BLE_CONN_H

#ifdef __cplusplus
extern "C" {
#endif

void ble_conn_init(void);
void ble_conn_notify(const char *msg);
void ble_conn_notify_binary(uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif
