/*
 * Small platform helpers: console handoff, boot-time waits, clock
 * persistence and the requested-exit flag.
 */
#include <fcntl.h>
#include <linux/fb.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "platform.h"

static volatile sig_atomic_t quit;

void platform_fbcon_bind(int bind)
{
	char name_path[64];
	char bind_path[64];
	char name[128];
	int i;

	for (i = 0; i < 16; i++) {
		int fd;
		ssize_t n;

		snprintf(name_path, sizeof(name_path),
			 "/sys/class/vtconsole/vtcon%d/name", i);
		fd = open(name_path, O_RDONLY);
		if (fd < 0)
			continue;

		n = read(fd, name, sizeof(name) - 1);
		close(fd);
		if (n <= 0)
			continue;
		name[n] = '\0';

		if (!strstr(name, "frame buffer"))
			continue;

		snprintf(bind_path, sizeof(bind_path),
			 "/sys/class/vtconsole/vtcon%d/bind", i);
		fd = open(bind_path, O_WRONLY);
		if (fd < 0)
			continue;
		(void)write(fd, bind ? "1" : "0", 1);
		close(fd);
	}
}

/*
 * The DRM fbdev emulation keeps the old console text in /dev/fb0 even after
 * fbcon is unbound.  When the UI releases DRM, the kernel restores that
 * buffer and briefly shows the stale text over the black handoff screen.
 * Clear it so the handoff stays black until the engine draws.
 */
void platform_fbdev_clear(void)
{
	struct fb_fix_screeninfo fix;
	struct fb_var_screeninfo var;
	static char zeros[16384];
	size_t total;
	size_t done = 0;
	int fd;

	fd = open("/dev/fb0", O_WRONLY | O_CLOEXEC);
	if (fd < 0)
		return;
	if (ioctl(fd, FBIOGET_FSCREENINFO, &fix) < 0 ||
	    ioctl(fd, FBIOGET_VSCREENINFO, &var) < 0) {
		close(fd);
		return;
	}

	total = fix.smem_len;
	if (!total && fix.line_length && var.yres_virtual)
		total = (size_t)fix.line_length * var.yres_virtual;
	while (done < total) {
		size_t chunk = total - done;
		ssize_t n;

		if (chunk > sizeof(zeros))
			chunk = sizeof(zeros);
		n = write(fd, zeros, chunk);
		if (n <= 0)
			break;
		done += (size_t)n;
	}
	close(fd);
}

void platform_printk_set(int level)
{
	char value[16];
	int fd;
	int len;

	fd = open("/proc/sys/kernel/printk", O_WRONLY);
	if (fd < 0)
		return;
	len = snprintf(value, sizeof(value), "%d\n", level);
	if (len > 0)
		(void)write(fd, value, (size_t)len);
	close(fd);
}

void platform_wait_for_path(const char *path, int ms)
{
	int i;

	for (i = 0; i < ms / 100; i++) {
		if (access(path, F_OK) == 0)
			return;
		usleep(100000);
	}
}

uint32_t platform_tick_get(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (uint32_t)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
}

void platform_time_load(void)
{
	FILE *f = fopen(HANDHELD_HWCLOCK_PATH, "r");
	long long t = 0;

	if (!f)
		return;
	if (fscanf(f, "%lld", &t) == 1 && t > 0) {
		struct timeval tv;

		tv.tv_sec = (time_t)t;
		tv.tv_usec = 0;
		(void)settimeofday(&tv, NULL);
	}
	fclose(f);
}

void platform_time_save(void)
{
	FILE *f = fopen(HANDHELD_HWCLOCK_PATH, "w");

	if (!f)
		return;
	fprintf(f, "%lld\n", (long long)time(NULL));
	fclose(f);
}

void platform_request_exit(void)
{
	quit = 1;
}

bool platform_exit_requested(void)
{
	return quit != 0;
}
