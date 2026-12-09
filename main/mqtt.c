/*
 * MQTT telemetry client (plain MQTT to the development broker).
 */
#include <stdbool.h>
#include <stdio.h>

#include "esp_log.h"
#include "esp_timer.h"
#include "mqtt_client.h"

#include "mqtt.h"

static const char *TAG = "mqtt";

#define TOPIC_STATUS  CONFIG_AUTO_PIT_MQTT_TOPIC_PREFIX "/status"
#define TOPIC_IRMS    CONFIG_AUTO_PIT_MQTT_TOPIC_PREFIX "/irms"

static esp_mqtt_client_handle_t client;
static volatile bool connected;

static void on_mqtt_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    switch ((esp_mqtt_event_id_t)id) {
    case MQTT_EVENT_CONNECTED:
        connected = true;
        ESP_LOGI(TAG, "connected to %s", CONFIG_AUTO_PIT_MQTT_BROKER_URI);
        esp_mqtt_client_publish(client, TOPIC_STATUS, "online", 0, 1, 1);
        break;
    case MQTT_EVENT_DISCONNECTED:
        if (connected) {
            ESP_LOGW(TAG, "disconnected, retrying");
        }
        connected = false;
        break;
    case MQTT_EVENT_ERROR: {
        const esp_mqtt_event_t *ev = data;
        if (ev->error_handle->error_type == MQTT_ERROR_TYPE_TCP_TRANSPORT) {
            ESP_LOGW(TAG, "cannot reach broker (errno %d)",
                     ev->error_handle->esp_transport_sock_errno);
        } else {
            ESP_LOGW(TAG, "error type %d", ev->error_handle->error_type);
        }
        break;
    }
    default:
        break;
    }
}

esp_err_t mqtt_start(void)
{
    const esp_mqtt_client_config_t cfg = {
        .broker.address.uri = CONFIG_AUTO_PIT_MQTT_BROKER_URI,
        .session.last_will = {
            .topic = TOPIC_STATUS,
            .msg = "offline",
            .qos = 1,
            .retain = 1,
        },
        .network.reconnect_timeout_ms = 5000,
    };
    client = esp_mqtt_client_init(&cfg);
    if (client == NULL) {
        return ESP_FAIL;
    }
    esp_mqtt_client_register_event(client, ESP_EVENT_ANY_ID, on_mqtt_event, NULL);
    ESP_LOGI(TAG, "broker %s", CONFIG_AUTO_PIT_MQTT_BROKER_URI);
    return esp_mqtt_client_start(client);
}

bool mqtt_is_connected(void)
{
    return connected;
}

void mqtt_publish_irms(double irms, double irms_raw, double offset_v, int samples)
{
    if (!connected) {
        return;
    }
    char payload[128];
    snprintf(payload, sizeof(payload),
             "{\"irms\":%.3f,\"irms_raw\":%.3f,\"offset_mv\":%.1f,\"samples\":%d,\"uptime_ms\":%lld}",
             irms, irms_raw, offset_v * 1000.0, samples, esp_timer_get_time() / 1000);
    esp_mqtt_client_publish(client, TOPIC_IRMS, payload, 0, 0, 0);
}
