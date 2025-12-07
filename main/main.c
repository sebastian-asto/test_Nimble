#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "ble_conn.h"

static const char* TAG = "MAIN";

typedef struct __attribute__((packed)){
    int16_t temperatura;
    int16_t humedad;
    float bateria_voltaje;
}DataServer;
//__attribute__((packed)) elimina todo el padding interno
//| temperatura(2 bytes) | humedad(2 bytes) | bateria_voltaje(4 bytes) |

void app_main(void)
{
    DataServer data;
    data.temperatura = 26;
    data.humedad = 60;
    data.bateria_voltaje = 4.2;

    ESP_LOGI("MAIN", "Iniciando BLE servidor...");
    ble_conn_init();

    while (1)
    {
        // Ejemplo: enviar notificación cada 3 segundos
        //ble_conn_notify("Hola desde ESP32!");
        ble_conn_notify_binary((uint8_t *)&data, sizeof(data));
        //ESP_LOGI(TAG,"While Principal");
        vTaskDelay(pdMS_TO_TICKS(3000));
    }
}
