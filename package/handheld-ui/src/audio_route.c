#include <stdio.h>
#include <stdlib.h>

#include "audio_route.h"

void audio_route_set_volume(int volume)
{
	char cmd[160];
	int hw;

	if (volume < 0)
		volume = 0;
	if (volume > 100)
		volume = 100;
	hw = (volume * 63 + 50) / 100;

	snprintf(cmd, sizeof(cmd),
		 "tinymix set 'Headphone Playback Volume' %d", hw);
	(void)system(cmd);
	snprintf(cmd, sizeof(cmd),
		 "tinymix set 'Headphone PA Enable' 1");
	(void)system(cmd);
}
