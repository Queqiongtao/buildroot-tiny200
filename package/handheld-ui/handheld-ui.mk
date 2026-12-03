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
HANDHELD_UI_DEPENDENCIES = lvgl tinyalsa libdrm

HANDHELD_UI_FONTS = \
	font_mi_16.c font_mi_18.c font_mi_20.c font_mi_24.c \
	font_mi_28.c font_mi_48.c font_icon_22.c font_icon_44.c

HANDHELD_UI_IMAGES = \
	wallpaper_home_dark.c \
	wallpaper_home_light.c \
	wallpaper_app_dark.c \
	wallpaper_app_light.c \
	img_device_80.c \
	img_shadow_140.c \
	img_shadow_72.c \
	img_app_settings_140.c \
	img_app_settings_72.c \
	img_app_files_140.c \
	img_app_files_72.c \
	img_app_clock_140.c \
	img_app_clock_72.c \
	img_app_calc_140.c \
	img_app_calc_72.c \
	img_app_about_140.c \
	img_app_about_72.c \
	img_app_music_140.c \
	img_app_music_72.c \
	img_app_photos_140.c \
	img_app_photos_72.c \
	img_app_video_140.c \
	img_app_video_72.c

HANDHELD_UI_SOURCES = main.c $(HANDHELD_UI_FONTS) $(HANDHELD_UI_IMAGES)


define HANDHELD_UI_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -O2 -ffunction-sections -fdata-sections \
		-DLV_CONF_INCLUDE_SIMPLE \
		-I$(STAGING_DIR)/usr/include \
		-I$(STAGING_DIR)/usr/include/lvgl \
		-I$(STAGING_DIR)/usr/include/libdrm \
		-o $(@D)/handheld-ui $(addprefix $(@D)/,$(HANDHELD_UI_SOURCES)) \
		$(TARGET_LDFLAGS) -L$(STAGING_DIR)/usr/lib -Wl,--gc-sections \
		-llvgl -ldrm -lstdc++ -lm -lpthread
endef

define HANDHELD_UI_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/handheld-ui \
		$(TARGET_DIR)/usr/bin/handheld-ui
	$(INSTALL) -D -m 0755 $(@D)/rootfs/etc/init.d/S99ui \
		$(TARGET_DIR)/etc/init.d/S99ui
	$(INSTALL) -D -m 0755 $(@D)/rootfs/usr/bin/ui-supervisor \
		$(TARGET_DIR)/usr/bin/ui-supervisor
endef

$(eval $(generic-package))
