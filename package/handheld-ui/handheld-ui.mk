################################################################################
#
# handheld-ui
#
################################################################################

HANDHELD_UI_VERSION = 1.0
HANDHELD_UI_SITE = $(TOPDIR)/package/handheld-ui/src
HANDHELD_UI_SITE_METHOD = local
HANDHELD_UI_LICENSE = MIT, MiSans license, Apache-2.0
HANDHELD_UI_LICENSE_FILES = LICENSE LICENSE-MiSans.txt LICENSE-MaterialSymbols.txt
HANDHELD_UI_DEPENDENCIES = lvgl tinyalsa libdrm wpa_supplicant

HANDHELD_UI_FONTS = \
	font_cjk_a.c font_cjk_b.c font_mi_16.c font_mi_18.c font_mi_24.c \
	font_mi_48.c font_icon_22.c font_icon_44.c

HANDHELD_UI_IMAGES = \
	wallpaper_home_dark.c \
	wallpaper_home_light.c \
	wallpaper_app_dark.c \
	wallpaper_app_light.c \
	img_device_80.c \
	img_shadow_150.c \
	img_app_settings_150.c \
	img_app_files_150.c \
	img_app_clock_150.c \
	img_app_calc_150.c \
	img_app_about_150.c \
	img_app_music_150.c \
	img_app_photos_150.c \
	img_app_video_150.c

HANDHELD_UI_SOURCES = \
	main.c \
	app_registry.c app_activate.c \
	config.c platform.c \
	ui_common.c ui_nav.c ui_theme.c \
	wifi_status.c audio_route.c shell_home.c \
	apps/settings/app_settings.c apps/settings/app_logs.c \
	apps/files/app_files.c \
	apps/clock/app_clock.c \
	apps/calculator/app_calculator.c \
	apps/about/app_about.c \
	apps/music/app_music.c \
	apps/photos/app_photos.c \
	apps/video/app_video.c \
	services/session_client.c \
	wifi.c click-sound.c click-input.c \
	$(HANDHELD_UI_FONTS) $(HANDHELD_UI_IMAGES)


define HANDHELD_UI_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -O2 -ffunction-sections -fdata-sections \
		-DLV_CONF_INCLUDE_SIMPLE \
		-I$(@D) \
		-I$(STAGING_DIR)/usr/include \
		-I$(STAGING_DIR)/usr/include/lvgl \
		-I$(STAGING_DIR)/usr/include/libdrm \
		-o $(@D)/handheld-ui $(addprefix $(@D)/,$(HANDHELD_UI_SOURCES)) \
		$(TARGET_LDFLAGS) -L$(STAGING_DIR)/usr/lib -Wl,--gc-sections \
		-llvgl -ldrm -lstdc++ -lm -lpthread
	$(TARGET_CC) $(TARGET_CFLAGS) -O2 -Wall -Wextra -I$(STAGING_DIR)/usr/include \
		-o $(@D)/wifi-manager $(@D)/wifi-manager.c $(@D)/wifi.c \
		$(TARGET_LDFLAGS) -lwpa_client
	$(TARGET_CC) $(TARGET_CFLAGS) -O2 -Wall -Wextra \
		-o $(@D)/wifi-ctl $(@D)/wifi-cli.c $(@D)/wifi.c $(TARGET_LDFLAGS)
endef

define HANDHELD_UI_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/wifi-manager $(TARGET_DIR)/usr/bin/wifi-manager
	$(INSTALL) -D -m 0755 $(@D)/wifi-ctl $(TARGET_DIR)/usr/bin/wifi-ctl
	$(INSTALL) -D -m 0755 $(@D)/handheld-ui \
		$(TARGET_DIR)/usr/bin/handheld-ui
	$(INSTALL) -D -m 0644 $(@D)/click.wav \
		$(TARGET_DIR)/usr/share/handheld-ui/click.wav
	$(INSTALL) -D -m 0755 $(@D)/rootfs/etc/init.d/S99ui \
		$(TARGET_DIR)/etc/init.d/S99ui
	$(INSTALL) -D -m 0755 $(@D)/rootfs/usr/bin/ui-supervisor \
		$(TARGET_DIR)/usr/bin/ui-supervisor
	$(INSTALL) -D -m 0755 $(@D)/rootfs/usr/bin/session-run \
		$(TARGET_DIR)/usr/bin/session-run
endef

$(eval $(generic-package))
