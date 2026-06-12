/**
 * @file oled_ssd1306.c
 * @brief Minimal SSD1306 OLED display driver via I2C
 *
 * Provides basic text rendering on a 128x64 OLED display using the
 * ESP-IDF I2C driver. All functions are safe no-ops when ENABLE_OLED=0.
 *
 * The built-in font is a 6x8 monospace bitmap font covering ASCII 32-127.
 */

#include "oled_ssd1306.h"
#include "app_config.h"

#if ENABLE_OLED

#include <string.h>
#include "driver/i2c.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = TAG_OLED;

/* I2C configuration */
#define I2C_PORT        I2C_NUM_0
#define WRITE_BIT       I2C_MASTER_WRITE

/* SSD1306 commands */
#define SSD1306_CMD_DISPLAY_OFF     0xAE
#define SSD1306_CMD_DISPLAY_ON      0xAF
#define SSD1306_CMD_SET_MUX_RATIO   0xA8
#define SSD1306_CMD_SET_OFFSET      0xD3
#define SSD1306_CMD_SET_START_LINE  0x40
#define SSD1306_CMD_SET_SEG_REMAP   0xA1
#define SSD1306_CMD_SET_COM_SCAN    0xC8
#define SSD1306_CMD_SET_COM_PINS    0xDA
#define SSD1306_CMD_SET_CONTRAST    0x81
#define SSD1306_CMD_ENTIRE_ON       0xA4
#define SSD1306_CMD_SET_NORMAL      0xA6
#define SSD1306_CMD_SET_CLK_DIV     0xD5
#define SSD1306_CMD_SET_CHARGE_PUMP 0x8D
#define SSD1306_CMD_SET_MEM_ADDR    0x20
#define SSD1306_CMD_SET_COL_ADDR    0x21
#define SSD1306_CMD_SET_PAGE_ADDR   0x22

/* Display frame buffer (128 x 64 / 8 = 1024 bytes) */
static uint8_t frame_buffer[OLED_WIDTH * (OLED_HEIGHT / 8)];

static bool oled_initialized = false;

/* =============================================================================
 * 6x8 Monospace Font (ASCII 32-127)
 * Each character is 6 bytes wide, 8 pixels tall.
 * ============================================================================= */

static const uint8_t font_6x8[][6] = {
    {0x00,0x00,0x00,0x00,0x00,0x00}, /* space */
    {0x00,0x00,0x5F,0x00,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00,0x00}, /* " */
    {0x14,0x7F,0x14,0x7F,0x14,0x00}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12,0x00}, /* $ */
    {0x23,0x13,0x08,0x64,0x62,0x00}, /* % */
    {0x36,0x49,0x55,0x22,0x50,0x00}, /* & */
    {0x00,0x05,0x03,0x00,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00,0x00}, /* ( */
    {0x00,0x41,0x22,0x1C,0x00,0x00}, /* ) */
    {0x08,0x2A,0x1C,0x2A,0x08,0x00}, /* * */
    {0x08,0x08,0x3E,0x08,0x08,0x00}, /* + */
    {0x00,0x50,0x30,0x00,0x00,0x00}, /* , */
    {0x08,0x08,0x08,0x08,0x08,0x00}, /* - */
    {0x00,0x60,0x60,0x00,0x00,0x00}, /* . */
    {0x20,0x10,0x08,0x04,0x02,0x00}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E,0x00}, /* 0 */
    {0x00,0x42,0x7F,0x40,0x00,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46,0x00}, /* 2 */
    {0x21,0x41,0x45,0x4B,0x31,0x00}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10,0x00}, /* 4 */
    {0x27,0x45,0x45,0x45,0x39,0x00}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30,0x00}, /* 6 */
    {0x01,0x71,0x09,0x05,0x03,0x00}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36,0x00}, /* 8 */
    {0x06,0x49,0x49,0x29,0x1E,0x00}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00,0x00}, /* : */
    {0x00,0x56,0x36,0x00,0x00,0x00}, /* ; */
    {0x00,0x08,0x14,0x22,0x41,0x00}, /* < */
    {0x14,0x14,0x14,0x14,0x14,0x00}, /* = */
    {0x41,0x22,0x14,0x08,0x00,0x00}, /* > */
    {0x02,0x01,0x51,0x09,0x06,0x00}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E,0x00}, /* @ */
    {0x7E,0x11,0x11,0x11,0x7E,0x00}, /* A */
    {0x7F,0x49,0x49,0x49,0x36,0x00}, /* B */
    {0x3E,0x41,0x41,0x41,0x22,0x00}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C,0x00}, /* D */
    {0x7F,0x49,0x49,0x49,0x41,0x00}, /* E */
    {0x7F,0x09,0x09,0x01,0x01,0x00}, /* F */
    {0x3E,0x41,0x41,0x51,0x32,0x00}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F,0x00}, /* H */
    {0x00,0x41,0x7F,0x41,0x00,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01,0x00}, /* J */
    {0x7F,0x08,0x14,0x22,0x41,0x00}, /* K */
    {0x7F,0x40,0x40,0x40,0x40,0x00}, /* L */
    {0x7F,0x02,0x04,0x02,0x7F,0x00}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F,0x00}, /* N */
    {0x3E,0x41,0x41,0x41,0x3E,0x00}, /* O */
    {0x7F,0x09,0x09,0x09,0x06,0x00}, /* P */
    {0x3E,0x41,0x51,0x21,0x5E,0x00}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46,0x00}, /* R */
    {0x46,0x49,0x49,0x49,0x31,0x00}, /* S */
    {0x01,0x01,0x7F,0x01,0x01,0x00}, /* T */
    {0x3F,0x40,0x40,0x40,0x3F,0x00}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F,0x00}, /* V */
    {0x3F,0x40,0x38,0x40,0x3F,0x00}, /* W */
    {0x63,0x14,0x08,0x14,0x63,0x00}, /* X */
    {0x07,0x08,0x70,0x08,0x07,0x00}, /* Y */
    {0x61,0x51,0x49,0x45,0x43,0x00}, /* Z */
    {0x00,0x7F,0x41,0x41,0x00,0x00}, /* [ */
    {0x02,0x04,0x08,0x10,0x20,0x00}, /* \ */
    {0x00,0x41,0x41,0x7F,0x00,0x00}, /* ] */
    {0x04,0x02,0x01,0x02,0x04,0x00}, /* ^ */
    {0x40,0x40,0x40,0x40,0x40,0x00}, /* _ */
    {0x00,0x01,0x02,0x04,0x00,0x00}, /* ` */
    {0x20,0x54,0x54,0x54,0x78,0x00}, /* a */
    {0x7F,0x48,0x44,0x44,0x38,0x00}, /* b */
    {0x38,0x44,0x44,0x44,0x20,0x00}, /* c */
    {0x38,0x44,0x44,0x48,0x7F,0x00}, /* d */
    {0x38,0x54,0x54,0x54,0x18,0x00}, /* e */
    {0x08,0x7E,0x09,0x01,0x02,0x00}, /* f */
    {0x08,0x14,0x54,0x54,0x3C,0x00}, /* g */
    {0x7F,0x08,0x04,0x04,0x78,0x00}, /* h */
    {0x00,0x44,0x7D,0x40,0x00,0x00}, /* i */
    {0x20,0x40,0x44,0x3D,0x00,0x00}, /* j */
    {0x7F,0x10,0x28,0x44,0x00,0x00}, /* k */
    {0x00,0x41,0x7F,0x40,0x00,0x00}, /* l */
    {0x7C,0x04,0x18,0x04,0x78,0x00}, /* m */
    {0x7C,0x08,0x04,0x04,0x78,0x00}, /* n */
    {0x38,0x44,0x44,0x44,0x38,0x00}, /* o */
    {0x7C,0x14,0x14,0x14,0x08,0x00}, /* p */
    {0x08,0x14,0x14,0x18,0x7C,0x00}, /* q */
    {0x7C,0x08,0x04,0x04,0x08,0x00}, /* r */
    {0x48,0x54,0x54,0x54,0x20,0x00}, /* s */
    {0x04,0x3F,0x44,0x40,0x20,0x00}, /* t */
    {0x3C,0x40,0x40,0x20,0x7C,0x00}, /* u */
    {0x1C,0x20,0x40,0x20,0x1C,0x00}, /* v */
    {0x3C,0x40,0x30,0x40,0x3C,0x00}, /* w */
    {0x44,0x28,0x10,0x28,0x44,0x00}, /* x */
    {0x0C,0x50,0x50,0x50,0x3C,0x00}, /* y */
    {0x44,0x64,0x54,0x4C,0x44,0x00}, /* z */
    {0x00,0x08,0x36,0x41,0x00,0x00}, /* { */
    {0x00,0x00,0x7F,0x00,0x00,0x00}, /* | */
    {0x00,0x41,0x36,0x08,0x00,0x00}, /* } */
    {0x08,0x08,0x2A,0x1C,0x08,0x00}, /* ~ */
    {0x08,0x1C,0x2A,0x08,0x08,0x00}, /* DEL (arrow) */
};

/* =============================================================================
 * I2C Communication Helpers
 * ============================================================================= */

/**
 * @brief Send a single command byte to the SSD1306.
 */
static esp_err_t ssd1306_send_cmd(uint8_t cmd)
{
    i2c_cmd_handle_t handle = i2c_cmd_link_create();
    i2c_master_start(handle);
    i2c_master_write_byte(handle, (OLED_I2C_ADDR << 1) | WRITE_BIT, true);
    i2c_master_write_byte(handle, 0x00, true);  /* Co=0, D/C#=0 (command) */
    i2c_master_write_byte(handle, cmd, true);
    i2c_master_stop(handle);
    esp_err_t ret = i2c_master_cmd_begin(I2C_PORT, handle, pdMS_TO_TICKS(100));
    i2c_cmd_link_delete(handle);
    return ret;
}

/**
 * @brief Send the entire frame buffer to the display.
 */
static esp_err_t ssd1306_send_data(const uint8_t *data, size_t len)
{
    /* Send in chunks to avoid I2C buffer limits */
    const size_t chunk_size = 128;
    for (size_t offset = 0; offset < len; offset += chunk_size) {
        size_t send_len = (len - offset) < chunk_size ? (len - offset) : chunk_size;

        i2c_cmd_handle_t handle = i2c_cmd_link_create();
        i2c_master_start(handle);
        i2c_master_write_byte(handle, (OLED_I2C_ADDR << 1) | WRITE_BIT, true);
        i2c_master_write_byte(handle, 0x40, true);  /* Co=0, D/C#=1 (data) */
        i2c_master_write(handle, data + offset, send_len, true);
        i2c_master_stop(handle);
        esp_err_t ret = i2c_master_cmd_begin(I2C_PORT, handle, pdMS_TO_TICKS(100));
        i2c_cmd_link_delete(handle);

        if (ret != ESP_OK) {
            return ret;
        }
    }
    return ESP_OK;
}

/* =============================================================================
 * Public API Implementation
 * ============================================================================= */

esp_err_t oled_init(void)
{
    ESP_LOGI(TAG, "Initializing OLED SSD1306 (SDA=%d, SCL=%d, RST=%d)",
             OLED_SDA_GPIO, OLED_SCL_GPIO, OLED_RST_GPIO);

    /* Hardware reset if RST pin is configured */
    if (OLED_RST_GPIO >= 0) {
        gpio_set_direction((gpio_num_t)OLED_RST_GPIO, GPIO_MODE_OUTPUT);
        gpio_set_level((gpio_num_t)OLED_RST_GPIO, 0);
        vTaskDelay(pdMS_TO_TICKS(10));
        gpio_set_level((gpio_num_t)OLED_RST_GPIO, 1);
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    /* Configure I2C master */
    i2c_config_t conf = {
        .mode             = I2C_MODE_MASTER,
        .sda_io_num       = OLED_SDA_GPIO,
        .scl_io_num       = OLED_SCL_GPIO,
        .sda_pullup_en    = GPIO_PULLUP_ENABLE,
        .scl_pullup_en    = GPIO_PULLUP_ENABLE,
        .master.clk_speed = OLED_I2C_FREQ_HZ,
    };

    esp_err_t ret = i2c_param_config(I2C_PORT, &conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C param config failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = i2c_driver_install(I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "I2C driver install failed: %s", esp_err_to_name(ret));
        return ret;
    }

    /* SSD1306 initialization sequence */
    const uint8_t init_cmds[] = {
        SSD1306_CMD_DISPLAY_OFF,
        SSD1306_CMD_SET_CLK_DIV, 0x80,
        SSD1306_CMD_SET_MUX_RATIO, 0x3F,       /* 64 lines */
        SSD1306_CMD_SET_OFFSET, 0x00,
        SSD1306_CMD_SET_START_LINE,             /* 0x40 */
        SSD1306_CMD_SET_CHARGE_PUMP, 0x14,      /* Enable charge pump */
        SSD1306_CMD_SET_MEM_ADDR, 0x00,         /* Horizontal addressing */
        SSD1306_CMD_SET_SEG_REMAP,              /* 0xA1 */
        SSD1306_CMD_SET_COM_SCAN,               /* 0xC8 */
        SSD1306_CMD_SET_COM_PINS, 0x12,
        SSD1306_CMD_SET_CONTRAST, 0xCF,
        0xD9, 0xF1,                             /* Pre-charge period */
        0xDB, 0x40,                             /* VCOMH deselect */
        SSD1306_CMD_ENTIRE_ON,
        SSD1306_CMD_SET_NORMAL,
        SSD1306_CMD_DISPLAY_ON,
    };

    for (size_t i = 0; i < sizeof(init_cmds); i++) {
        ret = ssd1306_send_cmd(init_cmds[i]);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "SSD1306 init cmd[%d]=0x%02X failed: %s",
                     (int)i, init_cmds[i], esp_err_to_name(ret));
            return ret;
        }
    }

    /* Clear the frame buffer and display */
    memset(frame_buffer, 0, sizeof(frame_buffer));
    oled_update();

    oled_initialized = true;
    ESP_LOGI(TAG, "OLED initialized successfully (%dx%d)", OLED_WIDTH, OLED_HEIGHT);
    return ESP_OK;
}

void oled_clear(void)
{
    memset(frame_buffer, 0, sizeof(frame_buffer));
}

void oled_draw_string(uint8_t x, uint8_t y, const char *text)
{
    if (!oled_initialized || text == NULL) return;

    uint8_t page = y / 8;
    uint8_t col  = x;

    while (*text && col < OLED_WIDTH) {
        char c = *text;
        if (c < 32 || c > 127) c = '?';

        int font_idx = c - 32;
        for (int i = 0; i < 6 && col < OLED_WIDTH; i++) {
            frame_buffer[page * OLED_WIDTH + col] = font_6x8[font_idx][i];
            col++;
        }
        text++;
    }
}

void oled_update(void)
{
    if (!oled_initialized) return;

    /* Set column address range: 0 to 127 */
    ssd1306_send_cmd(SSD1306_CMD_SET_COL_ADDR);
    ssd1306_send_cmd(0x00);
    ssd1306_send_cmd(0x7F);

    /* Set page address range: 0 to 7 */
    ssd1306_send_cmd(SSD1306_CMD_SET_PAGE_ADDR);
    ssd1306_send_cmd(0x00);
    ssd1306_send_cmd(0x07);

    /* Send frame buffer */
    ssd1306_send_data(frame_buffer, sizeof(frame_buffer));
}

bool oled_is_available(void)
{
    return oled_initialized;
}

#else /* ENABLE_OLED == 0 */

/* =============================================================================
 * Stub implementations when OLED is disabled
 * ============================================================================= */

esp_err_t oled_init(void)
{
    return ESP_ERR_NOT_SUPPORTED;
}

void oled_clear(void) {}

void oled_draw_string(uint8_t x, uint8_t y, const char *text)
{
    (void)x; (void)y; (void)text;
}

void oled_update(void) {}

bool oled_is_available(void)
{
    return false;
}

#endif /* ENABLE_OLED */
