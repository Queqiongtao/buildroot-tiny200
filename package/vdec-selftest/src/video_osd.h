#ifndef VIDEO_OSD_H
#define VIDEO_OSD_H

#include <stdbool.h>
#include <stdint.h>

struct video_osd;

enum video_osd_action {
	VIDEO_OSD_NONE = 0,
	VIDEO_OSD_EXIT,
	VIDEO_OSD_TOGGLE_PAUSE,
	VIDEO_OSD_SEEK,
	VIDEO_OSD_VOLUME,
	VIDEO_OSD_BRIGHTNESS,
};

struct video_osd *video_osd_open(int drm_fd, uint32_t crtc_id,
				 int video_plane, unsigned int screen_w,
				 unsigned int screen_h);
void video_osd_close(struct video_osd *osd);

void video_osd_set_duration(struct video_osd *osd, int64_t duration_us);
void video_osd_set_position(struct video_osd *osd, int64_t position_us);
void video_osd_set_paused(struct video_osd *osd, int paused);
void video_osd_set_volume(struct video_osd *osd, int volume);
int video_osd_get_volume(struct video_osd *osd);
void video_osd_set_brightness(struct video_osd *osd, int brightness);
int video_osd_get_brightness(struct video_osd *osd);
void video_osd_set_resolution(struct video_osd *osd, unsigned int width,
			      unsigned int height);
void video_osd_show(struct video_osd *osd);
void video_osd_hide(struct video_osd *osd);

/*
 * Read touch input, update the control bar and return a user action.
 * `*seek_us` is filled for VIDEO_OSD_SEEK.
 */
enum video_osd_action video_osd_poll(struct video_osd *osd, int64_t *seek_us);

/* Sleep up to timeout_ms, waking early when touch input is available. */
void video_osd_wait(struct video_osd *osd, int timeout_ms);

#endif /* VIDEO_OSD_H */
