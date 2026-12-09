/*
 * auto-pit - well pump automation firmware (ESP32-C3 SuperMini).
 *
 * Bring-up test: join Wi-Fi, read the current sensor through the ADS1115
 * and publish Irms over MQTT.
 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "mqtt.h"
#include "wifi.h"

static const char *TAG = "auto-pit";

/* Pin map: see "Mapa de ligações" in the Obsidian project note. */
#define I2C_SDA_GPIO    GPIO_NUM_8
#define I2C_SCL_GPIO    GPIO_NUM_9
#define I2C_FREQ_HZ     400000

#define ADS1115_ADDR    0x48        /* ADDR tied to GND */
#define ADS_REG_CONV    0x00
#define ADS_REG_CONFIG  0x01

/*
 * Config: OS=1 (start single-shot), MUX=000 (AIN0 - AIN1 differential),
 * PGA=010 (+/-2.048 V), MODE=1 (single-shot), DR=111 (860 SPS),
 * comparator disabled (COMP_QUE=11).
 * Differential input removes the 1.65 V bias, so +/-2.048 V covers the
 * sensor's 1 Vrms (1.41 V peak) full scale with twice the resolution of
 * the +/-4.096 V range used in the Arduino example.
 */
#define ADS_CONFIG_START   0x85E3
#define ADS_OS_READY       0x8000
#define ADS_LSB_VOLTS      (2.048 / 32768.0)

#define SENSOR_AMPS_PER_VOLT  50.0  /* 50 A : 1 V current transformer */
/*
 * With no load the sensor + ADC noise alone reads as a small Irms. Noise and
 * signal are uncorrelated, so they add in quadrature: subtract the noise floor
 * that way and report 0 for anything below it.
 */
#define IRMS_NOISE_FLOOR_A    (CONFIG_AUTO_PIT_IRMS_NOISE_FLOOR_MA / 1000.0)
#define WINDOW_MS             500   /* ~30 cycles at 60 Hz */
#define REPORT_PERIOD_MS      500

static i2c_master_dev_handle_t ads;

static esp_err_t ads_write_reg(uint8_t reg, uint16_t value)
{
    const uint8_t buf[3] = { reg, value >> 8, value & 0xFF };
    return i2c_master_transmit(ads, buf, sizeof(buf), 50);
}

static esp_err_t ads_read_reg(uint8_t reg, uint16_t *value)
{
    uint8_t buf[2];
    ESP_RETURN_ON_ERROR(i2c_master_transmit_receive(ads, &reg, 1, buf, 2, 50),
                        TAG, "read reg 0x%02x", reg);
    *value = ((uint16_t)buf[0] << 8) | buf[1];
    return ESP_OK;
}

static esp_err_t i2c_init(void)
{
    i2c_master_bus_handle_t bus;
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = I2C_SDA_GPIO,
        .scl_io_num = I2C_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus), TAG, "new bus");

    if (i2c_master_probe(bus, ADS1115_ADDR, 50) != ESP_OK) {
        ESP_LOGE(TAG, "ADS1115 not found at 0x%02x", ADS1115_ADDR);
        return ESP_ERR_NOT_FOUND;
    }

    const i2c_device_config_t dev_cfg = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = ADS1115_ADDR,
        .scl_speed_hz = I2C_FREQ_HZ,
    };
    return i2c_master_bus_add_device(bus, &dev_cfg, &ads);
}

/* One single-shot differential conversion, in volts. */
static esp_err_t ads_read_volts(double *volts)
{
    ESP_RETURN_ON_ERROR(ads_write_reg(ADS_REG_CONFIG, ADS_CONFIG_START), TAG, "start");
    uint16_t cfg;
    do {    /* conversion takes ~1.2 ms at 860 SPS */
        ESP_RETURN_ON_ERROR(ads_read_reg(ADS_REG_CONFIG, &cfg), TAG, "poll");
    } while (!(cfg & ADS_OS_READY));

    uint16_t raw;
    ESP_RETURN_ON_ERROR(ads_read_reg(ADS_REG_CONV, &raw), TAG, "conv");
    *volts = (int16_t)raw * ADS_LSB_VOLTS;
    return ESP_OK;
}

/* Raw Irms minus the noise floor (see IRMS_NOISE_FLOOR_A). */
static double remove_noise_floor(double raw)
{
    const double floor_a = IRMS_NOISE_FLOOR_A;
    const double clean = sqrt(fmax(0.0, raw * raw - floor_a * floor_a));
    return clean < floor_a ? 0.0 : clean;
}

/*
 * RMS of the AC component over WINDOW_MS, before noise-floor removal; also
 * returns the DC offset and sample count.
 */
static esp_err_t read_irms(double *irms, double *offset, int *samples)
{
    double sum = 0, sum_sq = 0;
    int n = 0;
    const TickType_t t0 = xTaskGetTickCount();
    while (xTaskGetTickCount() - t0 < pdMS_TO_TICKS(WINDOW_MS)) {
        double v;
        ESP_RETURN_ON_ERROR(ads_read_volts(&v), TAG, "sample");
        sum += v;
        sum_sq += v * v;
        n++;
    }
    const double mean = sum / n;
    const double vrms = sqrt(fmax(0.0, sum_sq / n - mean * mean));
    *irms = vrms * SENSOR_AMPS_PER_VOLT;
    *offset = mean;
    *samples = n;
    return ESP_OK;
}

void app_main(void)
{
    ESP_ERROR_CHECK(wifi_start());
    ESP_ERROR_CHECK(mqtt_start());

    if (i2c_init() != ESP_OK) {
        ESP_LOGE(TAG, "current sensor unavailable; Wi-Fi keeps running");
        return;
    }
    ESP_LOGI(TAG, "ADS1115 ready: AIN0-AIN1, +/-2.048 V, 860 SPS");

    while (true) {
        double raw, offset;
        int n;
        if (read_irms(&raw, &offset, &n) == ESP_OK) {
            const double irms = remove_noise_floor(raw);
            ESP_LOGI(TAG, "Irms = %.2f A  (raw %.3f A, offset %.1f mV, %d samples)",
                     irms, raw, offset * 1000.0, n);
            mqtt_publish_irms(irms, raw, offset, n);
        }
        vTaskDelay(pdMS_TO_TICKS(REPORT_PERIOD_MS));
    }
}
