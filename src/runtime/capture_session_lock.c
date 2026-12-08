#define _POSIX_C_SOURCE 200809L

#include "capture_session_lock.h"

#include "paths.h"

#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

ShaulaCaptureSessionStatus
shaula_capture_session_lock_acquire(const char *path, int *out_fd) {
  *out_fd = -1;
  if (shaula_runtime_path_ensure_parent((ShaulaRuntimePathSpan){
          .data = path, .length = strlen(path)}) !=
      SHAULA_RUNTIME_PATH_STATUS_OK)
    return SHAULA_CAPTURE_SESSION_STATUS_FILESYSTEM_ERROR;

  /* O_CLOEXEC keeps helpers such as wl-copy from extending the lock. O_NOFOLLOW
   * matters for the shared /tmp/shaula fallback. */
  int fd = open(path, O_CREAT | O_RDWR | O_CLOEXEC | O_NOFOLLOW, 0600);
  if (fd < 0)
    return SHAULA_CAPTURE_SESSION_STATUS_FILESYSTEM_ERROR;
  if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
    /* Linux defines EAGAIN and EWOULDBLOCK as the same value. */
    const int lock_error = errno;
    (void)close(fd);
    return lock_error == EWOULDBLOCK
               ? SHAULA_CAPTURE_SESSION_STATUS_BUSY
               : SHAULA_CAPTURE_SESSION_STATUS_FILESYSTEM_ERROR;
  }
  *out_fd = fd;
  return SHAULA_CAPTURE_SESSION_STATUS_OK;
}

void shaula_capture_session_lock_release(int fd) {
  if (fd >= 0)
    (void)close(fd);
}
