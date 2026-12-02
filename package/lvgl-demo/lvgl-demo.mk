################################################################################
#
# lvgl-demo
#
################################################################################

LVGL_DEMO_VERSION = 1.0
LVGL_DEMO_SITE = $(TOPDIR)/package/lvgl-demo/src
LVGL_DEMO_SITE_METHOD = local
LVGL_DEMO_LICENSE = MIT
LVGL_DEMO_LICENSE_FILES = LICENSE
LVGL_DEMO_DEPENDENCIES = lvgl

define LVGL_DEMO_BUILD_CMDS
	$(TARGET_CC) $(TARGET_CFLAGS) -Os -ffunction-sections -fdata-sections \
		-DLV_CONF_INCLUDE_SIMPLE \
		-I$(STAGING_DIR)/usr/include \
		-o $(@D)/lvgl-demo $(@D)/main.c \
		$(TARGET_LDFLAGS) -L$(STAGING_DIR)/usr/lib -Wl,--gc-sections \
		-llvgl -lstdc++ -lm -lpthread
endef

define LVGL_DEMO_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/lvgl-demo \
		$(TARGET_DIR)/usr/bin/lvgl-demo
endef

$(eval $(generic-package))
