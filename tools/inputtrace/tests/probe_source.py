"""The C program the recorder's tests trace."""

from __future__ import annotations

PROBE = r"""// A program for the recorder's tests to trace: it does what its arguments
// say, one operation after another, each an operation's name then its
// arguments.

#define _GNU_SOURCE
#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static void run(char** ops);

static void read_file(const char* path) {
  char buffer[16];
  int fd = open(path, O_RDONLY);
  if (fd >= 0) {
    if (read(fd, buffer, sizeof buffer) < 0) {
      perror("read");
    }
    close(fd);
  }
}

static void write_file(const char* path) {
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd >= 0) {
    if (write(fd, "x", 1) < 0) {
      perror("write");
    }
    close(fd);
  }
}

static void list_folder(const char* path) {
  DIR* dir = opendir(path);
  if (dir == NULL) {
    return;
  }
  while (readdir(dir) != NULL) {
  }
  closedir(dir);
}

static void* thread_main(void* ops) {
  run(ops);
  return NULL;
}

// Runs the operations in a child; the parent waits and goes no further.
static void in_child(char** ops) {
  pid_t pid = fork();
  if (pid == 0) {
    run(ops);
    _exit(0);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  _exit(WEXITSTATUS(status));
}

static void in_thread(char** ops) {
  pthread_t thread;
  pthread_create(&thread, NULL, thread_main, ops);
  pthread_join(thread, NULL);
  _exit(0);
}

static void write_pid(const char* path) {
  FILE* file = fopen(path, "w");
  if (file != NULL) {
    fprintf(file, "%d\n", (int)getpid());
    fclose(file);
  }
}

// Leaves a child and itself asleep, each with its process id in a file.
static void sleep_with_child(const char* path) {
  if (fork() == 0) {
    write_pid(path);
    sleep(1000);
    _exit(0);
  }
  sleep(1000);
}

static void relative_read(const char* folder, const char* name) {
  int dir = open(folder, O_RDONLY | O_DIRECTORY);
  int fd = openat(dir, name, O_RDONLY);
  if (fd >= 0) {
    close(fd);
  }
  close(dir);
}

static void run(char** ops) {
  while (*ops != NULL) {
    const char* op = *ops++;
    if (strcmp(op, "read") == 0) {
      read_file(*ops++);
    } else if (strcmp(op, "write") == 0) {
      write_file(*ops++);
    } else if (strcmp(op, "stat") == 0) {
      struct stat status;
      stat(*ops++, &status);
    } else if (strcmp(op, "lstat") == 0) {
      struct stat status;
      lstat(*ops++, &status);
    } else if (strcmp(op, "list") == 0) {
      list_folder(*ops++);
    } else if (strcmp(op, "at") == 0) {
      relative_read(ops[0], ops[1]);
      ops += 2;
    } else if (strcmp(op, "chdir") == 0) {
      if (chdir(*ops++) != 0) {
        perror("chdir");
      }
    } else if (strcmp(op, "exec") == 0) {
      execv(ops[0], ops);
      _exit(127);
    } else if (strcmp(op, "fork") == 0) {
      in_child(ops);
    } else if (strcmp(op, "thread") == 0) {
      in_thread(ops);
    } else if (strcmp(op, "exit") == 0) {
      _exit(atoi(*ops));
    } else if (strcmp(op, "abort") == 0) {
      raise(SIGABRT);
    } else if (strcmp(op, "sleep") == 0) {
      sleep((unsigned)atoi(*ops++));
    } else if (strcmp(op, "sleep-with-child") == 0) {
      sleep_with_child(*ops++);
    } else if (strcmp(op, "pid") == 0) {
      write_pid(*ops++);
    } else if (strcmp(op, "print") == 0) {
      puts(*ops++);
    } else if (strcmp(op, "bad-descriptor") == 0) {
      int fd = openat(99, *ops++, O_RDONLY);
      if (fd >= 0) {
        close(fd);
      }
    } else if (strcmp(op, "bad-pointer") == 0) {
      int fd = open((const char*)1, O_RDONLY);
      if (fd >= 0) {
        close(fd);
      }
    } else if (strcmp(op, "undumpable") == 0) {
      prctl(PR_SET_DUMPABLE, 0);
    } else if (strcmp(op, "unshare-mounts") == 0) {
      unshare(CLONE_NEWNS);
    } else if (strcmp(op, "chroot") == 0) {
      if (chroot(*ops++) != 0) {
        perror("chroot");
      }
    } else {
      fprintf(stderr, "probe: unknown operation %s\n", op);
      _exit(64);
    }
  }
}

int main(int argc, char** argv) {
  (void)argc;
  run(argv + 1);
  return 0;
}
"""
