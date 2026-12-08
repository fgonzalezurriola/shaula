#ifndef SHAULA_RUNTIME_CAPTURE_SESSION_LOCK_H
#define SHAULA_RUNTIME_CAPTURE_SESSION_LOCK_H

typedef enum {
  SHAULA_CAPTURE_SESSION_STATUS_OK = 0,
  SHAULA_CAPTURE_SESSION_STATUS_BUSY,
  SHAULA_CAPTURE_SESSION_STATUS_FILESYSTEM_ERROR,
} ShaulaCaptureSessionStatus;

/*
 * Takes a non-blocking exclusive flock() on path, creating it and its parent.
 * On OK, *out_fd owns the lock; otherwise it is -1. The kernel drops the lock
 * when the process dies, so a crash or SIGKILL cannot leave a stale lock. BUSY
 * becomes ERR_CAPTURE_IN_PROGRESS.
 */
ShaulaCaptureSessionStatus
shaula_capture_session_lock_acquire(const char *path, int *out_fd);

/*
 * Closes the descriptor and leaves the file in place: unlinking it would let a
 * second capture lock a new inode while another still holds the old one.
 */
void shaula_capture_session_lock_release(int fd);

#endif
