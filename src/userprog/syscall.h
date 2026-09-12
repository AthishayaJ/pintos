#ifndef USERPROG_SYSCALL_H
#define USERPROG_SYSCALL_H

#include <list.h>
#include "filesys/file.h"
#include "threads/thread.h"
#include "threads/synch.h"

struct file_descriptor
  {
    int fd;
    struct file *file;
    struct list_elem elem;
  };

extern struct lock filesys_lock;

void syscall_init (void);
void close_all_open_files (struct thread *t);

#endif /* userprog/syscall.h */