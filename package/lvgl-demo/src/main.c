/*
 * Simple LVGL 9 demo for LiuLianPi (F1C100s, 1024x600 RGB LCD, GT911).
 *
 * Display: Linux fbdev (/dev/fb0)
 * Touch:   Linux evdev (/dev/input/event0)
 */

#include <lvgl/lvgl.h>

#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

static lv_obj_t *count_label;
static int click_count;
static volatile sig_atomic_t quit;

static uint32_t tick_get_cb(void)
{
	struct timeval tv;

	gettimeofday(&tv, NULL);
	return (uint32_t)(tv.tv_sec * 1000 + tv.tv_usec / 1000);
}

static void on_signal(int sig)
{
	(void)sig;
	quit = 1;
}

/*
 * The kernel console is bound to fbcon, which would overwrite the UI with
 * kernel messages. Detach the framebuffer console while the demo runs and
 * restore it on exit.
 */
static void fbcon_set_bind(int bind)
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

static void btn_event_cb(lv_event_t *e)
{
	(void)e;

	click_count++;
	lv_label_set_text_fmt(count_label, "Touch count: %d", click_count);
}

static void create_ui(void)
{
	lv_obj_t *scr = lv_screen_active();
	lv_obj_t *title;
	lv_obj_t *btn;
	lv_obj_t *btn_label;
	lv_obj_t *hint;
	lv_obj_t *slider;

	lv_obj_set_style_bg_color(scr, lv_color_hex(0x101820), 0);

	title = lv_label_create(scr);
	lv_label_set_text(title, "LiuLianPi LVGL 9.6 - 1024x600");
	lv_obj_set_style_text_color(title, lv_color_white(), 0);
	lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 30);

	btn = lv_button_create(scr);
	lv_obj_set_size(btn, 260, 90);
	lv_obj_align(btn, LV_ALIGN_CENTER, 0, -40);
	lv_obj_add_event_cb(btn, btn_event_cb, LV_EVENT_CLICKED, NULL);

	btn_label = lv_label_create(btn);
	lv_label_set_text(btn_label, "Touch me");
	lv_obj_center(btn_label);

	count_label = lv_label_create(scr);
	lv_label_set_text(count_label, "Touch count: 0");
	lv_obj_set_style_text_color(count_label, lv_color_white(), 0);
	lv_obj_align(count_label, LV_ALIGN_CENTER, 0, 60);

	slider = lv_slider_create(scr);
	lv_obj_set_width(slider, 500);
	lv_obj_align(slider, LV_ALIGN_BOTTOM_MID, 0, -60);

	hint = lv_label_create(scr);
	lv_label_set_text(hint, "Ctrl+C to exit");
	lv_obj_set_style_text_color(hint, lv_color_hex(0x808080), 0);
	lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -20);
}

int main(void)
{
	lv_display_t *disp;

	signal(SIGINT, on_signal);
	signal(SIGTERM, on_signal);

	fbcon_set_bind(0);

	lv_init();
	lv_tick_set_cb(tick_get_cb);

	disp = lv_linux_fbdev_create();
	if (!disp) {
		fprintf(stderr, "lvgl-demo: cannot create fbdev display\n");
		fbcon_set_bind(1);
		return 1;
	}

	lv_linux_fbdev_set_skip_unblank(disp, true);
	if (lv_linux_fbdev_set_file(disp, "/dev/fb0") != LV_RESULT_OK) {
		fprintf(stderr, "lvgl-demo: cannot open /dev/fb0\n");
		fbcon_set_bind(1);
		return 1;
	}

	if (!lv_evdev_create(LV_INDEV_TYPE_POINTER, "/dev/input/event0"))
		fprintf(stderr, "lvgl-demo: cannot open /dev/input/event0\n");

	create_ui();

	printf("lvgl-demo: fbdev /dev/fb0, touch /dev/input/event0\n");
	printf("lvgl-demo: display %dx%d\n",
	       lv_display_get_horizontal_resolution(disp),
	       lv_display_get_vertical_resolution(disp));

	while (!quit) {
		lv_timer_handler();
		usleep(5000);
	}

	fbcon_set_bind(1);
	return 0;
}
