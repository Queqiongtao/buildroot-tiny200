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
LVGL_DEPENDENCIES = libdrm host-pkgconf

# Build only the library and install it to staging. The Linux DRM/fbdev/evdev
# drivers are part of LVGL 9, so no separate lv_drivers package is needed.
# DRM uses dumb buffers (no GBM/EGL) and atomic page flip on the target.
LVGL_CONF_OPTS = \
	-DCMAKE_BUILD_TYPE=Release \
	-DLV_BUILD_CONF_PATH=$(TOPDIR)/package/lvgl/lv_conf.h \
	-DLV_BUILD_INSTALL=ON \
	-DBUILD_SHARED_LIBS=OFF \
	-DCONFIG_LV_BUILD_DEMOS=OFF \
	-DCONFIG_LV_BUILD_EXAMPLES=OFF \
	-DCONFIG_LV_USE_THORVG=OFF \
	-DCONFIG_LV_USE_LINUX_DRM=ON \
	-DCONFIG_LV_LINUX_DRM_AUTO_BACKEND=OFF \
	-DCONFIG_LV_LINUX_DRM_BACKEND=0 \
	-DCONFIG_LV_USE_LINUX_DRM_GBM_BUFFERS=OFF \
	-DLV_BUILD_LVGL_H_SYSTEM_INCLUDE=ON \
	-DLV_BUILD_LVGL_H_SIMPLE_INCLUDE=OFF \
	-DLV_USE_FIND_PACKAGE=OFF \
	-DLV_USE_PKG_CONFIG=ON \
	-DLV_FETCH_DEPENDENCIES=OFF

# Buildroot's default is -Os. The software renderer is CPU-bound, so use -O2
# for LVGL only while keeping the rest of the image size optimized.
LVGL_CONF_OPTS += -DCMAKE_C_FLAGS_RELEASE="-O2 -DNDEBUG"

$(eval $(cmake-package))
