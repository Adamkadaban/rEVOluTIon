#ifndef EVO_ERRNO_H
#define EVO_ERRNO_H

#ifdef __cplusplus
extern "C" {
#endif

extern int errno;
#define errno errno

#define ENOENT  2
#define EIO     5
#define EBADF   9
#define ENOMEM 12
#define EBUSY  16
#define EEXIST 17
#define EINVAL 22
#define EMFILE 24
#define ENOSPC 28
#define EDOM   33
#define ERANGE 34
#define ENOSYS 38
#define EILSEQ 84

#ifdef __cplusplus
}
#endif

#endif
