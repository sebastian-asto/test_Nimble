#include <string.h>
#include "esp_log.h"
#include "nvs_flash.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "ble_conn.h"

static const char *TAG = "BLE_CONN";

/************************************************************
 * UUIDs de 128 bits personalizados (invertidos para NimBLE)
 ************************************************************/

// Servicio: B2BBC642-46DA-11ED-B878-0242AC120002
static const ble_uuid128_t SERVICE_UUID = BLE_UUID128_INIT(
    0x02, 0x00, 0x12, 0xAC,
    0x42, 0x02, 0x78, 0xB8,
    0xED, 0x11, 0xDA, 0x46,
    0x42, 0xC6, 0xBB, 0xB2
);

// Característica: C9AF9C76-46DE-11ED-B878-0242AC120002
static const ble_uuid128_t CHAR_UUID = BLE_UUID128_INIT(
    0x02, 0x00, 0x12, 0xAC,
    0x42, 0x02, 0x78, 0xB8,
    0xED, 0x11, 0xDE, 0x46,
    0x76, 0x9C, 0xAF, 0xC9
);

/************************************************************
 * Variables globales BLE
 ************************************************************/
static uint8_t own_addr_type;
static uint16_t chr_handle;
static uint16_t conn_id = 0;
static bool notify_enabled = false;

static uint8_t characteristic_value[64] = "45";

/************************************************************
 * READ / WRITE callbacks
 ************************************************************/
static int gatt_cb(uint16_t conn_handle, uint16_t attr_handle,struct ble_gatt_access_ctxt *ctxt, void *arg){

    if (attr_handle != chr_handle)
        return BLE_ATT_ERR_UNLIKELY;

    switch (ctxt->op){
        case BLE_GATT_ACCESS_OP_READ_CHR:
            ESP_LOGI(TAG, "📖 READ solicitado");
            return os_mbuf_append(ctxt->om,characteristic_value,strlen((char *)characteristic_value));
        
        case BLE_GATT_ACCESS_OP_WRITE_CHR:
            ESP_LOGI(TAG, "✏ WRITE recibido (%d bytes)", ctxt->om->om_len);
            ble_hs_mbuf_to_flat(ctxt->om,characteristic_value,sizeof(characteristic_value),NULL);
            ESP_LOGI(TAG, "Nuevo valor escrito: %s", characteristic_value);
            return 0;
            
        default:
            return BLE_ATT_ERR_UNLIKELY;
    }
}

/************************************************************
 * Definición del servicio con UNA característica
 ************************************************************/
static const struct ble_gatt_svc_def gatt_svcs[] = {
{
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &SERVICE_UUID.u,

        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &CHAR_UUID.u,
                .access_cb = gatt_cb,
                .val_handle = &chr_handle,
                .flags = BLE_GATT_CHR_F_READ |
                         BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_NOTIFY,
            },
            {0}
        }
    },
    {0}
};

/************************************************************
 * Eventos GAP (conexión, desconexión, suscripción)
 ************************************************************/
static int gap_event(struct ble_gap_event *event, void *arg){

    switch (event->type){

        case BLE_GAP_EVENT_CONNECT:
            ESP_LOGI(TAG, "🔗 Cliente conectado!");
            conn_id = event->connect.conn_handle;
            return 0;

        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(TAG, "❌ Cliente desconectado, reiniciando advertising");
            notify_enabled = false;
            ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER,&(struct ble_gap_adv_params){0}, gap_event, NULL);
            return 0;

        case BLE_GAP_EVENT_SUBSCRIBE:
            notify_enabled = event->subscribe.cur_notify;
            ESP_LOGI(TAG, "📡 Notificaciones %s",notify_enabled ? "ENABLED" : "DISABLED");
            return 0;
        }

        return 0;
}

/************************************************************
 * Advertise fields (aquí se envía el NOMBRE REAL)
 ************************************************************/
static void start_advertising(void)
{
    struct ble_hs_adv_fields fields = {0};

    fields.name = (uint8_t *)"marse";
    fields.name_len = strlen("marse");
    fields.name_is_complete = 1;

    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;

    ble_gap_adv_set_fields(&fields);

    struct ble_gap_adv_params adv = {0};
    adv.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv.disc_mode = BLE_GAP_DISC_MODE_GEN;

    ble_gap_adv_start(
        own_addr_type, NULL, BLE_HS_FOREVER,
        &adv, gap_event, NULL);

    ESP_LOGI(TAG, "📢 Advertising iniciado (nombre: marse)");
}

/************************************************************
 * Sync: se llama cuando NimBLE está listo
 ************************************************************/
static void on_sync(void)
{
    ble_hs_id_infer_auto(0, &own_addr_type);

    // Nombre interno GAP
    ble_svc_gap_device_name_set("marse");

    start_advertising();
}

/************************************************************
 * Envía notificación si está habilitada
 ************************************************************/

void ble_conn_notify(const char *msg){
    if (!notify_enabled)
        return;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(msg, strlen(msg));

    ble_gatts_notify_custom(conn_id, chr_handle, om);

    ESP_LOGI(TAG, "📤 Notificación enviada: %s", msg);
}


void ble_conn_notify_binary(uint8_t *data, size_t len)
{
    if (!notify_enabled) return;

    struct os_mbuf *om = ble_hs_mbuf_from_flat(data, len);
    ble_gatts_notify_custom(conn_id, chr_handle, om);
}


/************************************************************
 * Task del host BLE
 ************************************************************/
static void host_task(void *param)
{
    nimble_port_run();
    nimble_port_freertos_deinit();
}

/************************************************************
 * Inicialización principal BLE
 ************************************************************/
void ble_conn_init(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(nimble_port_init());

    ble_hs_cfg.sync_cb = on_sync;

    ble_svc_gap_init();
    ble_svc_gatt_init();

    ble_gatts_count_cfg(gatt_svcs);
    ble_gatts_add_svcs(gatt_svcs);

    nimble_port_freertos_init(host_task);
}
