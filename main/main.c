
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "esp_log.h"

/* ADC channels */
#define TEMP_ADC_CHANNEL   ADC_CHANNEL_6   // GPIO34
#define RPM_ADC_CHANNEL    ADC_CHANNEL_7   // GPIO35
#define BATT_ADC_CHANNEL   ADC_CHANNEL_4   // GPIO32

/* Status LEDs */
#define LED_NORMAL         GPIO_NUM_25
#define LED_WARNING        GPIO_NUM_26
#define LED_FAULT          GPIO_NUM_27

/* Simulation ADC calibration */
#define TEMP_ADC_MAX_RAW   4095.0f
#define RPM_ADC_MAX_RAW    4095.0f
#define BATT_ADC_MAX_RAW   4095.0f

/* Temperature conversion range */
#define TEMP_MIN_C         20.0f
#define TEMP_MAX_C         130.0f

/* RPM conversion range */
#define RPM_MAX            6000.0f

/* Battery conversion range */
#define BATT_MIN_V         9.0f
#define BATT_MAX_V         15.0f

/* Temperature thresholds */
#define TEMP_WARNING_C     95.0f
#define TEMP_CRITICAL_C    105.0f

/* RPM thresholds */
#define RPM_WARNING        4500.0f
#define RPM_CRITICAL       5500.0f

/* Battery thresholds */
#define BATT_WARNING_V     12.0f
#define BATT_CRITICAL_V    11.5f

#define SENSOR_SAMPLE_MS   250
#define QUEUE_TIMEOUT_MS   1500

static const char *TAG = "AUTOMOTIVE_ECU";

/* Sensor data structure */
typedef struct {
    int temp_raw;
    int rpm_raw;
    int batt_raw;

    float temperature_c;
    float rpm;
    float battery_v;

    uint32_t sample_number;
    bool valid;

} sensor_data_t;

/* Global handles */
static QueueHandle_t sensor_queue;
static adc_oneshot_unit_handle_t adc1_handle;


/* Clamp ADC readings to the calibrated simulator range */
static int clamp_adc(int raw, float max_raw)
{
    if (raw < 0)
        return 0;

    if ((float)raw > max_raw)
        return (int)max_raw;

    return raw;
}


/* Convert temperature ADC reading to Celsius */
static float map_temperature_adc(int raw)
{
    raw = clamp_adc(raw, TEMP_ADC_MAX_RAW);

    return TEMP_MIN_C +
           ((float)raw / TEMP_ADC_MAX_RAW) *
           (TEMP_MAX_C - TEMP_MIN_C);
}


/* Convert RPM ADC reading to RPM */
static float map_rpm_adc(int raw)
{
    raw = clamp_adc(raw, RPM_ADC_MAX_RAW);

    return ((float)raw / RPM_ADC_MAX_RAW) * RPM_MAX;
}


/* Convert battery ADC reading to voltage */
static float map_battery_adc(int raw)
{
    raw = clamp_adc(raw, BATT_ADC_MAX_RAW);

    return BATT_MIN_V +
           ((float)raw / BATT_ADC_MAX_RAW) *
           (BATT_MAX_V - BATT_MIN_V);
}


/* Configure status LEDs */
static void configure_gpio(void)
{
    gpio_config_t output_config = {
        .pin_bit_mask = (1ULL << LED_NORMAL) |
                        (1ULL << LED_WARNING) |
                        (1ULL << LED_FAULT),

        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    ESP_ERROR_CHECK(gpio_config(&output_config));

    gpio_set_level(LED_NORMAL, 0);
    gpio_set_level(LED_WARNING, 0);
    gpio_set_level(LED_FAULT, 0);
}

/* Configure ADC1 */
static void configure_adc(void)
{
    adc_oneshot_unit_init_cfg_t unit_config = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE
    };

    ESP_ERROR_CHECK(
        adc_oneshot_new_unit(&unit_config, &adc1_handle)
    );

    adc_oneshot_chan_cfg_t channel_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12
    };

    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adc1_handle, TEMP_ADC_CHANNEL, &channel_config)
    );

    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adc1_handle, RPM_ADC_CHANNEL, &channel_config)
    );

    ESP_ERROR_CHECK(
        adc_oneshot_config_channel(
            adc1_handle, BATT_ADC_CHANNEL, &channel_config)
    );

    ESP_LOGI(TAG, "ADC1 configured: GPIO34, GPIO35, GPIO32");
}


/* Sensor acquisition task */
static void sensor_task(void *arg)
{
    (void)arg;

    sensor_data_t data = {0};

    ESP_LOGI(TAG, "Sensor acquisition task started");

    while (1) {

        esp_err_t e1 = adc_oneshot_read(
            adc1_handle, TEMP_ADC_CHANNEL, &data.temp_raw);

        esp_err_t e2 = adc_oneshot_read(
            adc1_handle, RPM_ADC_CHANNEL, &data.rpm_raw);

        esp_err_t e3 = adc_oneshot_read(
            adc1_handle, BATT_ADC_CHANNEL, &data.batt_raw);

        data.valid = (e1 == ESP_OK &&
                      e2 == ESP_OK &&
                      e3 == ESP_OK);

        if (data.valid) {

            data.temperature_c =
                map_temperature_adc(data.temp_raw);

            data.rpm =
                map_rpm_adc(data.rpm_raw);

            data.battery_v =
                map_battery_adc(data.batt_raw);

            data.sample_number++;
        }

        /* Keep the latest sensor sample in the queue */
        xQueueOverwrite(sensor_queue, &data);

        vTaskDelay(pdMS_TO_TICKS(SENSOR_SAMPLE_MS));
    }
}


/* Control status LEDs */
static void set_status_leds(bool normal,
                            bool warning,
                            bool fault)
{
    gpio_set_level(LED_NORMAL, normal ? 1 : 0);
    gpio_set_level(LED_WARNING, warning ? 1 : 0);
    gpio_set_level(LED_FAULT, fault ? 1 : 0);
}

/* Test all three status LEDs at startup */
static void test_status_leds(void)
{
    ESP_LOGI(TAG, "LED TEST: GREEN ON");
    set_status_leds(true, false, false);
    vTaskDelay(pdMS_TO_TICKS(2000));

    ESP_LOGI(TAG, "LED TEST: YELLOW ON");
    set_status_leds(false, true, false);
    vTaskDelay(pdMS_TO_TICKS(2000));

    ESP_LOGI(TAG, "LED TEST: RED ON");
    set_status_leds(false, false, true);
    vTaskDelay(pdMS_TO_TICKS(2000));

    ESP_LOGI(TAG, "LED TEST: ALL ON");
    set_status_leds(true, true, true);
    vTaskDelay(pdMS_TO_TICKS(2000));

    set_status_leds(false, false, false);

    ESP_LOGI(TAG, "LED TEST COMPLETED");
}



/* Vehicle monitoring and diagnostic task */
static void monitor_task(void *arg)
{
    (void)arg;

    sensor_data_t data;

    ESP_LOGI(TAG, "Vehicle monitoring task started");

    while (1) {

        /*
         * Software supervision:
         * If sensor data does not arrive within 1500 ms,
         * activate fail-safe.
         */
        if (xQueueReceive(
                sensor_queue,
                &data,
                pdMS_TO_TICKS(QUEUE_TIMEOUT_MS)) != pdTRUE) {

            set_status_leds(false, false, true);

            ESP_LOGE(TAG,
                "FAIL-SAFE: SENSOR DATA TIMEOUT");

            continue;
        }

        /* Check sensor acquisition validity */
        if (!data.valid) {

            set_status_leds(false, false, true);

            ESP_LOGE(TAG,
                "DTC U0001: SENSOR_READ_FAILURE");

            continue;
        }


        /* Temperature diagnostics */
        bool over_temperature =
            (data.temperature_c >= TEMP_CRITICAL_C);

        bool temperature_warning =
            (data.temperature_c >= TEMP_WARNING_C &&
             !over_temperature);


        /* RPM diagnostics */
        bool over_speed =
            (data.rpm >= RPM_CRITICAL);

        bool rpm_warning =
            (data.rpm >= RPM_WARNING &&
             !over_speed);


        /* Battery diagnostics */
        bool low_battery =
            (data.battery_v <= BATT_CRITICAL_V);

        bool battery_warning =
            (data.battery_v > BATT_CRITICAL_V &&
             data.battery_v <= BATT_WARNING_V);


        /* Determine overall ECU state */
        bool critical =
            over_temperature ||
            over_speed ||
            low_battery;

        bool warning =
            temperature_warning ||
            rpm_warning ||
            battery_warning;


        /* State management */
        if (critical) {

            set_status_leds(false, false, true);

            ESP_LOGE(TAG,
                "ECU STATE: FAIL-SAFE ACTIVE");

        } else if (warning) {

            set_status_leds(false, true, false);

            ESP_LOGW(TAG,
                "ECU STATE: WARNING");

        } else {

            set_status_leds(true, false, false);

            ESP_LOGI(TAG,
                "ECU STATE: NORMAL");
        }


        /* Sensor monitoring output */
        ESP_LOGI(TAG,
            "Sample=%lu | Temp=%.1f C (raw=%d) | "
            "RPM=%.0f (raw=%d) | Battery=%.2f V (raw=%d)",

            (unsigned long)data.sample_number,

            data.temperature_c,
            data.temp_raw,

            data.rpm,
            data.rpm_raw,

            data.battery_v,
            data.batt_raw
        );


        /* Diagnostic trouble codes */
        if (over_temperature) {

            ESP_LOGE(TAG,
                "DTC P0217: ENGINE_OVER_TEMPERATURE");
        }

        if (low_battery) {

            ESP_LOGE(TAG,
                "DTC P0562: SYSTEM_VOLTAGE_LOW");
        }

        if (over_speed) {

            ESP_LOGE(TAG,
                "DTC P0219: ENGINE_OVERSPEED");
        }


        vTaskDelay(pdMS_TO_TICKS(250));
    }
}


/* Application entry point */
void app_main(void)
{
    ESP_LOGI(TAG, "======================================");
    ESP_LOGI(TAG, " VIRTUAL AUTOMOTIVE ECU - ESP-IDF");
    ESP_LOGI(TAG, "======================================");

    /* Configure GPIO pins */
    configure_gpio();

    /* Test all three LEDs before starting monitoring */
    test_status_leds();

    /* Configure ADC */
    configure_adc();

    /* Create sensor queue */
    sensor_queue = xQueueCreate(
        1, sizeof(sensor_data_t));

    if (sensor_queue == NULL) {

        ESP_LOGE(TAG, "Failed to create sensor queue");

        set_status_leds(false, false, true);

        return;
    }

    /* Create sensor acquisition task */
    BaseType_t sensor_created = xTaskCreate(
        sensor_task,
        "sensor_task",
        4096,
        NULL,
        5,
        NULL
    );

    /* Create vehicle monitoring task */
    BaseType_t monitor_created = xTaskCreate(
        monitor_task,
        "monitor_task",
        4096,
        NULL,
        4,
        NULL
    );

    if (sensor_created != pdPASS ||
        monitor_created != pdPASS) {

        ESP_LOGE(TAG, "Failed to create FreeRTOS tasks");

        set_status_leds(false, false, true);

        return;
    }

    ESP_LOGI(TAG, "FreeRTOS tasks created successfully");
}
