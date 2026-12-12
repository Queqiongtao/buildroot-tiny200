/* One bounded background worker; the UI never waits for an audio device. */
#include "click-sound.h"
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;
#ifndef CLICK_SOUND_PLAYER
#define CLICK_SOUND_PLAYER "/usr/bin/tinyplay"
#endif
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static pthread_t worker;
static bool started, stopping, enabled, pending;
static int current_volume;
static pid_t child_pid;

static void *play_worker(void *unused)
{
 (void)unused;
 pthread_mutex_lock(&lock);
 while (!stopping) {
  while (!pending && !stopping) pthread_cond_wait(&wake, &lock);
  if (stopping) break;
  pending = false;
  if (!enabled || current_volume <= 0) continue;
  pthread_mutex_unlock(&lock);
  posix_spawn_file_actions_t actions;
  pid_t pid = 0;
  char *const args[] = {"tinyplay", "/usr/share/handheld-ui/click.wav", NULL};
  int rc = posix_spawn_file_actions_init(&actions);
  if (!rc) {
   rc = posix_spawn_file_actions_addopen(&actions, 1, "/dev/null", O_WRONLY, 0);
   if (!rc) rc = posix_spawn_file_actions_addopen(&actions, 2, "/dev/null", O_WRONLY, 0);
   if (!rc) rc = posix_spawn(&pid, CLICK_SOUND_PLAYER, &actions, NULL, args, environ);
   posix_spawn_file_actions_destroy(&actions);
  }
  pthread_mutex_lock(&lock);
  if (!rc) {
   child_pid = pid;
   if (stopping || !enabled || current_volume <= 0) kill(pid, SIGKILL);
   pthread_mutex_unlock(&lock);
   int status, elapsed = 0;
   for (;;) {
    pthread_mutex_lock(&lock);
    pid_t ret = waitpid(pid, &status, WNOHANG);
    if (ret == pid || (ret < 0 && errno != EINTR)) {
     child_pid = 0; pthread_mutex_unlock(&lock); break;
    }
    if (elapsed >= 600) kill(pid, SIGKILL);
    pthread_mutex_unlock(&lock);
    struct timespec delay = {0, 10000000}; nanosleep(&delay, NULL); elapsed += 10;
   }
   pthread_mutex_lock(&lock);
  }
 }
 pthread_mutex_unlock(&lock);
 return NULL;
}
void click_sound_init(void)
{
 if (!pthread_create(&worker, NULL, play_worker, NULL)) started = true;
}
void click_sound_set_enabled(bool value)
{
 pthread_mutex_lock(&lock); enabled = value;
 if (!value) { pending = false; if (child_pid > 0) kill(child_pid, SIGKILL); }
 pthread_mutex_unlock(&lock);
}
void click_sound_set_volume(int value)
{
 pthread_mutex_lock(&lock); current_volume = value;
 if (value <= 0) { pending = false; if (child_pid > 0) kill(child_pid, SIGKILL); }
 pthread_mutex_unlock(&lock);
}
void click_sound_play(void)
{
 pthread_mutex_lock(&lock);
 if (started && !stopping && enabled && current_volume > 0) { pending = true; pthread_cond_signal(&wake); }
 pthread_mutex_unlock(&lock);
}
void click_sound_shutdown(void)
{
 if (!started) return;
 pthread_mutex_lock(&lock); stopping = true; pending = false;
 if (child_pid > 0) kill(child_pid, SIGKILL);
 pthread_cond_signal(&wake); pthread_mutex_unlock(&lock);
 pthread_join(worker, NULL); started = false;
}
