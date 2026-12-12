#include "config.h"
#include "ui_theme.h"

lv_color_t color_hex(uint32_t v)
{
	return lv_color_hex(v);
}

lv_color_t theme_bg(void)
{
	return color_hex(config_dark_theme() ? 0x0A0C12 : 0xEEF2FA);
}

lv_color_t theme_text(void)
{
	return color_hex(config_dark_theme() ? 0xFFFFFF : 0x171A21);
}

lv_color_t theme_text2(void)
{
	return color_hex(config_dark_theme() ? 0xA9AEBC : 0x646A78);
}

lv_color_t theme_text3(void)
{
	return color_hex(config_dark_theme() ? 0x717787 : 0x8D93A2);
}

lv_color_t theme_accent(void)
{
	return color_hex(config_dark_theme() ? 0x3D8BFF : 0x2F6BFF);
}

lv_color_t theme_orange(void)
{
	return color_hex(0xFF6A00);
}

lv_color_t theme_green(void)
{
	return color_hex(0x00C48C);
}

lv_color_t theme_red(void)
{
	return color_hex(0xFF5C5C);
}

lv_color_t theme_glass_top(void)
{
	return color_hex(config_dark_theme() ? 0x232733 : 0xFFFFFF);
}

lv_color_t theme_glass_bottom(void)
{
	return color_hex(config_dark_theme() ? 0x171A22 : 0xF3F6FD);
}

lv_color_t theme_glass_border(void)
{
	return color_hex(config_dark_theme() ? 0x3A4050 : 0xD6DDEA);
}

lv_color_t theme_pressed(void)
{
	return color_hex(config_dark_theme() ? 0x2E3442 : 0xE7ECF7);
}

const lv_image_dsc_t *theme_home_wallpaper(void)
{
	return config_dark_theme() ? &wallpaper_home_dark :
				     &wallpaper_home_light;
}

const lv_image_dsc_t *theme_app_wallpaper(void)
{
	return config_dark_theme() ? &wallpaper_app_dark :
				     &wallpaper_app_light;
}
