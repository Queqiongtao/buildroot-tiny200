#ifndef HANDHELD_SESSION_CLIENT_H
#define HANDHELD_SESSION_CLIENT_H

/*
 * Ask ui-supervisor to run a full-screen engine after the UI exits.
 * Returns 0 on success; the caller must then request UI exit.
 */
int session_client_start(const char *app, const char *path);

/* True while a pending request exists (the UI is about to hand off DRM). */
int session_client_pending(void);

#endif /* HANDHELD_SESSION_CLIENT_H */
