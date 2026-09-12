#include "userprog/syscall.h"
#include <stdio.h>
#include <syscall-nr.h>
#include "threads/interrupt.h"
#include "threads/thread.h"
#include "threads/vaddr.h"
#include "threads/malloc.h"
#include "threads/synch.h"
#include "userprog/pagedir.h"
#include "userprog/process.h"
#include "devices/shutdown.h"
#include "devices/input.h"
#include "filesys/filesys.h"
#include "filesys/file.h"

static void syscall_handler (struct intr_frame *);

static bool is_valid_uaddr (const void *uaddr);
static bool is_valid_user_buffer (const void *uaddr, unsigned size);
static bool is_valid_user_string (const char *str);
static uint32_t get_arg (struct intr_frame *f, int idx);
static struct file_descriptor *find_fd (int fd);

static void     sys_halt (void);
static void     sys_exit (int status);
static int      sys_write (int fd, const void *buffer, unsigned size);
static bool     sys_create (const char *file, unsigned initial_size);
static bool     sys_remove (const char *file);
static int      sys_open (const char *file);
static int      sys_filesize (int fd);
static int      sys_read (int fd, void *buffer, unsigned size);
static void     sys_seek (int fd, unsigned position);
static unsigned sys_tell (int fd);
static void     sys_close (int fd);
static int     sys_exec (const char *cmd_line);
static int     sys_wait (int pid);

struct lock filesys_lock;

void
syscall_init (void) 
{
  lock_init (&filesys_lock);
  intr_register_int (0x30, 3, INTR_ON, syscall_handler, "syscall");
}

/* ---------- User memory validation ---------- */

static bool
is_valid_uaddr (const void *uaddr)
{
  return uaddr != NULL
      && is_user_vaddr (uaddr)
      && pagedir_get_page (thread_current ()->pagedir, uaddr) != NULL;
}

static bool
is_valid_user_buffer (const void *uaddr, unsigned size)
{
  const uint8_t *start = uaddr;
  unsigned i;

  if (size == 0)
    return is_valid_uaddr (start);

  for (i = 0; i < size; i += PGSIZE)
    if (!is_valid_uaddr (start + i))
      return false;

  return is_valid_uaddr (start + size - 1);
}

/* Validates a NUL-terminated string, byte by byte, without ever
   dereferencing an unmapped or kernel address. */
static bool
is_valid_user_string (const char *str)
{
  if (!is_valid_uaddr (str))
    return false;
  while (*str != '\0')
    {
      str++;
      if (!is_valid_uaddr (str))
        return false;
    }
  return true;
}

static uint32_t
get_arg (struct intr_frame *f, int idx)
{
  uint32_t *ptr = (uint32_t *) f->esp + idx;
  if (!is_valid_user_buffer (ptr, sizeof (uint32_t)))
    sys_exit (-1);
  return *ptr;
}

/* ---------- fd table helper ---------- */

static struct file_descriptor *
find_fd (int fd)
{
  struct thread *cur = thread_current ();
  struct list_elem *e;

  for (e = list_begin (&cur->open_files); e != list_end (&cur->open_files);
       e = list_next (e))
    {
      struct file_descriptor *desc = list_entry (e, struct file_descriptor, elem);
      if (desc->fd == fd)
        return desc;
    }
  return NULL;
}

void
close_all_open_files (struct thread *t)
{
  while (!list_empty (&t->open_files))
    {
      struct list_elem *e = list_pop_front (&t->open_files);
      struct file_descriptor *desc = list_entry (e, struct file_descriptor, elem);
      lock_acquire (&filesys_lock);
      file_close (desc->file);
      lock_release (&filesys_lock);
      free (desc);
    }
}

/* ---------- Dispatch ---------- */

static void
syscall_handler (struct intr_frame *f) 
{
  uint32_t syscall_no = get_arg (f, 0);

  switch (syscall_no)
    {
    case SYS_HALT:
      sys_halt ();
      break;

    case SYS_EXIT:
      sys_exit ((int) get_arg (f, 1));
      break;

    case SYS_WRITE:
      f->eax = sys_write ((int) get_arg (f, 1),
                           (const void *) get_arg (f, 2),
                           (unsigned) get_arg (f, 3));
      break;

    case SYS_CREATE:
      f->eax = sys_create ((const char *) get_arg (f, 1),
                            (unsigned) get_arg (f, 2));
      break;

    case SYS_REMOVE:
      f->eax = sys_remove ((const char *) get_arg (f, 1));
      break;

    case SYS_OPEN:
      f->eax = sys_open ((const char *) get_arg (f, 1));
      break;

    case SYS_FILESIZE:
      f->eax = sys_filesize ((int) get_arg (f, 1));
      break;

    case SYS_READ:
      f->eax = sys_read ((int) get_arg (f, 1),
                          (void *) get_arg (f, 2),
                          (unsigned) get_arg (f, 3));
      break;

    case SYS_SEEK:
      sys_seek ((int) get_arg (f, 1), (unsigned) get_arg (f, 2));
      break;

    case SYS_TELL:
      f->eax = sys_tell ((int) get_arg (f, 1));
      break;

    case SYS_CLOSE:
      sys_close ((int) get_arg (f, 1));
      break;

    case SYS_EXEC:
      f->eax = sys_exec ((const char *) get_arg (f, 1));
      break;

    case SYS_WAIT:
      f->eax = sys_wait ((int) get_arg (f, 1));
      break;

    default:
      /* Not implemented yet (exec, wait). */
      sys_exit (-1);
    }
}

/* ---------- Syscall implementations ---------- */

static void
sys_halt (void)
{
  shutdown_power_off ();
}

static void
sys_exit (int status)
{
  thread_current ()->exit_status = status;
  thread_exit ();
}

static int
sys_write (int fd, const void *buffer, unsigned size)
{
  if (!is_valid_user_buffer (buffer, size))
    sys_exit (-1);

  if (fd == STDOUT_FILENO)
    {
      putbuf (buffer, size);
      return size;
    }

  struct file_descriptor *desc = find_fd (fd);
  if (desc == NULL)
    return -1;

  lock_acquire (&filesys_lock);
  int bytes = file_write (desc->file, buffer, size);
  lock_release (&filesys_lock);
  return bytes;
}

static bool
sys_create (const char *file, unsigned initial_size)
{
  if (!is_valid_user_string (file))
    sys_exit (-1);

  lock_acquire (&filesys_lock);
  bool success = filesys_create (file, initial_size);
  lock_release (&filesys_lock);
  return success;
}

static bool
sys_remove (const char *file)
{
  if (!is_valid_user_string (file))
    sys_exit (-1);

  lock_acquire (&filesys_lock);
  bool success = filesys_remove (file);
  lock_release (&filesys_lock);
  return success;
}

static int
sys_open (const char *file)
{
  if (!is_valid_user_string (file))
    sys_exit (-1);

  lock_acquire (&filesys_lock);
  struct file *f = filesys_open (file);
  lock_release (&filesys_lock);

  if (f == NULL)
    return -1;

  struct file_descriptor *desc = malloc (sizeof *desc);
  if (desc == NULL)
    {
      lock_acquire (&filesys_lock);
      file_close (f);
      lock_release (&filesys_lock);
      return -1;
    }

  struct thread *cur = thread_current ();
  desc->fd = cur->next_fd++;
  desc->file = f;
  list_push_back (&cur->open_files, &desc->elem);

  return desc->fd;
}

static int
sys_filesize (int fd)
{
  struct file_descriptor *desc = find_fd (fd);
  if (desc == NULL)
    return -1;

  lock_acquire (&filesys_lock);
  int size = file_length (desc->file);
  lock_release (&filesys_lock);
  return size;
}

static int
sys_read (int fd, void *buffer, unsigned size)
{
  if (!is_valid_user_buffer (buffer, size))
    sys_exit (-1);

  if (fd == STDIN_FILENO)
    {
      uint8_t *buf = buffer;
      unsigned i;
      for (i = 0; i < size; i++)
        buf[i] = input_getc ();
      return size;
    }

  struct file_descriptor *desc = find_fd (fd);
  if (desc == NULL)
    return -1;

  lock_acquire (&filesys_lock);
  int bytes = file_read (desc->file, buffer, size);
  lock_release (&filesys_lock);
  return bytes;
}

static void
sys_seek (int fd, unsigned position)
{
  struct file_descriptor *desc = find_fd (fd);
  if (desc == NULL)
    return;

  lock_acquire (&filesys_lock);
  file_seek (desc->file, position);
  lock_release (&filesys_lock);
}

static unsigned
sys_tell (int fd)
{
  struct file_descriptor *desc = find_fd (fd);
  if (desc == NULL)
    return 0;

  lock_acquire (&filesys_lock);
  unsigned pos = file_tell (desc->file);
  lock_release (&filesys_lock);
  return pos;
}

static void
sys_close (int fd)
{
  struct file_descriptor *desc = find_fd (fd);
  if (desc == NULL)
    return;

  lock_acquire (&filesys_lock);
  file_close (desc->file);
  lock_release (&filesys_lock);

  list_remove (&desc->elem);
  free (desc);
}

static int
sys_exec (const char *cmd_line)
{
  if (!is_valid_user_string (cmd_line))
    sys_exit (-1);

  return process_execute (cmd_line);
}

static int
sys_wait (int pid)
{
  return process_wait ((tid_t) pid);
}