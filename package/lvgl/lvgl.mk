################################################################################
#
# lvgl
#
################################################################################

LVGL_VERSION = 9.6.0
LVGL_SITE = $(call github,lvgl,lvgl,v$(LVGL_VERSION))
LVGL_LICENSE = MIT
LVGL_LICENSE_FILES = LICENCE.txt COPYRIGHTS.md
LVGL_INSTALL_STAGING = YES
LVGL_INSTALL_TARGET = NO

# Build only the library and install it to staging. The Linux fbdev/evdev
# drivers are part of LVGL 9, so no separate lv_drivers package is needed.
LVGL_CONF_OPTS = \
	-DCMAKE_BUILD_TYPE=Release \
	-DLV_BUILD_CONF_PATH=$(TOPDIR)/package/lvgl/lv_conf.h \
	-DLV_BUILD_INSTALL=ON \
	-DBUILD_SHARED_LIBS=OFF \
	-DCONFIG_LV_BUILD_DEMOS=OFF \
	-DCONFIG_LV_BUILD_EXAMPLES=OFF \
	-DCONFIG_LV_USE_THORVG=OFF \
	-DLV_BUILD_LVGL_H_SYSTEM_INCLUDE=ON \
	-DLV_BUILD_LVGL_H_SIMPLE_INCLUDE=OFF \
	-DLV_USE_FIND_PACKAGE=OFF \
	-DLV_USE_PKG_CONFIG=OFF \
	-DLV_FETCH_DEPENDENCIES=OFF

$(eval $(cmake-package))
