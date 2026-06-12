/**
 * @file oled_ssd1306.h
 * @brief Minimal SSD1306 OLED display driver via I2C
 *
 * All functions are no-ops when ENABLE_OLED is 0 in app_config.h.
 * This keeps the display optional without #ifdef in calling code.
 */

#ifndef OLED_SSD1306_H
#define OLED_SSD1306_H

#include <stdint.h>
#include <stdbool.h>
#include "esp_err.h"

/**
 * @brief Initialize the SSD1306 OLED display.
 *
 * Configures I2C, sends initialization commands, clears the display.
 * Returns ESP_OK on success, ESP_FAIL or ESP_ERR_NOT_SUPPORTED if OLED
 * is disabled or initialization fails.
 *
 * @return esp_err_t
 */
esp_err_t oled_init(void);

/**
 * @brief Clear the entire OLED display buffer and update.
 */
void oled_clear(void);

/**
 * @brief Draw a string at the specified position.
 *
 * Uses a built-in 6x8 pixel monospace font.
 * Characters are drawn into an internal frame buffer.
 * Call oled_update() after all drawing to push to the display.
 *
 * @param x     X position in pixels (0-127)
 * @param y     Y position in pixels (0-63), aligned to 8-pixel rows
 * @param text  Null-terminated string to draw
 */
void oled_draw_string(uint8_t x, uint8_t y, const char *text);

/**
 * @brief Push the internal frame buffer to the OLED display.
 */
void oled_update(void);

/**
 * @brief Check if the OLED display is available/initialized.
 *
 * @return true if OLED is initialized and working
 */
bool oled_is_available(void);

#endif /* OLED_SSD1306_H */
