#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "session_client.h"

#define SESSION_REQUEST "/var/run/handheld-session.req"
#define SESSION_TEMP    "/var/run/handheld-session.tmp"

int session_client_start(const char *app, const char *path)
{
	FILE *f;
	int fd;

	if (!app || !app[0])
		return -1;

	f = fopen(SESSION_TEMP, "w");
	if (!f)
		return -1;

	fprintf(f, "version=1\n");
	fprintf(f, "app=%s\n", app);
	if (path)
		fprintf(f, "path=%s\n", path);

	if (fflush(f) != 0) {
		fclose(f);
		unlink(SESSION_TEMP);
		return -1;
	}
	fd = fileno(f);
	if (fd >= 0)
		(void)fsync(fd);
	if (fclose(f) != 0) {
		unlink(SESSION_TEMP);
		return -1;
	}

	if (rename(SESSION_TEMP, SESSION_REQUEST) < 0) {
		unlink(SESSION_TEMP);
		return -1;
	}
	return 0;
}

int session_client_pending(void)
{
	return access(SESSION_REQUEST, F_OK) == 0;
}
