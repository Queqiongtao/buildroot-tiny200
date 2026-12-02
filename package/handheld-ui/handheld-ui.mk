################################################################################
#
# handheld-ui
#
################################################################################

HANDHELD_UI_VERSION = 1.0
HANDHELD_UI_SITE = $(TOPDIR)/package/handheld-ui/src
HANDHELD_UI_SITE_METHOD = local
HANDHELD_UI_LICENSE = MIT, OFL-1.1
HANDHELD_UI_LICENSE_FILES = LICENSE LICENSE-OFL.txt LICENSE-FontAwesome.txt
HANDHELD_UI_DEPENDENCIES = lvgl tinyalsa libdrm

define HANDHELD_UI_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -O2 -ffunction-sections -fdata-sections \
		-DLV_CONF_INCLUDE_SIMPLE \
		-I$(STAGING_DIR)/usr/include \
		-I$(STAGING_DIR)/usr/include/lvgl \
		-I$(STAGING_DIR)/usr/include/libdrm \
		-o $(@D)/handheld-ui $(@D)/main.c $(@D)/font_zh_16.c \
		$(@D)/font_zh_20.c $(@D)/font_icon_20.c \
		$(@D)/font_icon_28.c $(@D)/font_icon_44.c \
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
