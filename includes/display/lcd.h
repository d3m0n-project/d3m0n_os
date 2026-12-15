#ifndef LCD_H
#define LCD_H

#include "types.h"
#include "platform.h"

#if D3M0N_QEMU
#define PIN_LCD_DC		25
#define PIN_LCD_RST		27

#define PIN_LCD_LIGHT	5
#else
#define PIN_LCD_DC		H616_LCD_DC_PIN
#define PIN_LCD_RST		H616_LCD_RST_PIN
#define PIN_LCD_LIGHT	H616_LCD_LIGHT_PIN
#endif

void	lcd_clear(uint16_t color);
int		lcd_init();
void	lcd_drawrect(int x, int y, int w, int h, uint16_t color);

void	lcd_blit_argb32_to_rgb565(int x, int y, int w, int h, const uint32_t *argb_pixels);

// TODO: remove me
void	lcd_cmd(uint8_t c);

void	lcd_backlight(bool status);


#endif
