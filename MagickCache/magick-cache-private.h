/*
  Copyright 1999 ImageMagick Studio LLC, a non-profit organization
  dedicated to making software imaging solutions freely available.

  You may not use this file except in compliance with the License.  You may
  obtain a copy of the License at

    https://imagemagick.org/script/license.php

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.

  MagickCache private utility methods.
*/
#ifndef MAGICKCORE_MAGICK_CACHE_PRIVATE_H
#define MAGICKCORE_MAGICK_CACHE_PRIVATE_H

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <dirent.h>
#if !defined(MAGICKCORE_WINDOWS_SUPPORT) || defined(__CYGWIN__)
#include <unistd.h>
#endif

#if defined(__cplusplus) || defined(c_plusplus)
extern "C" {
#endif

#define MagickCacheSentinel  ".magickcache.sentinel"
#define MagickCacheResourceSentinel  ".magickcache.resource.sentinel"
/*
  Note: evaluates its arguments more than once; do not pass expressions with
  side effects.
*/
#define MagickCacheMin(x,y)  (((x) < (y)) ? (x) : (y))

#if !defined(O_BINARY)
#define O_BINARY  0x00
#endif

#if defined(MAGICKCORE_WINDOWS_SUPPORT)
#if !defined(readdir)
#  define readdir(directory)  NTReadDirectory(directory)
#endif
#endif

#if defined(MAGICKCORE_WINDOWS_SUPPORT) && !defined(__CYGWIN__)
#define close_utf8 _close
#define MagickCacheFileMode  (_S_IREAD | _S_IWRITE)
#else
#define close_utf8 close
#define MagickCacheFileMode  0666
#endif

static inline unsigned int CRC32(const unsigned char *message,
  const size_t length)
{
  size_t
    i;

  unsigned int
    crc;

  /*
    Generate a 32-bit cyclic redundancy check for the message.  The table-free
    form carries no static state, so it is safe to call from multiple threads.
  */
  crc=0xFFFFFFFFU;
  for (i=0; i < length; i++)
  {
    int
      k;

    crc^=(unsigned int) message[i];
    for (k=0; k < 8; k++)
      crc=(crc >> 1) ^ (0xEDB88320U & (0U-(crc & 0x01U)));
  }
  return(crc ^ 0xFFFFFFFFU);
}

static inline const struct tm *GetMagickUTCTime(const time_t *timep,
  struct tm *result)
{
#if defined(MAGICKCORE_HAVE_GMTIME_R)
  if (gmtime_r(timep,result) == (struct tm *) NULL)
    return((const struct tm *) NULL);
#else
  {
    struct tm
      *my_time;

    my_time=gmtime(timep);
    if (my_time == (struct tm *) NULL)
      return((const struct tm *) NULL);
    (void) memcpy(result,my_time,sizeof(*my_time));
  }
#endif
  return(result);
}

#if defined(MAGICKCORE_WINDOWS_SUPPORT)
static inline wchar_t *CreateWidePath(const char *path)
{
  int
    count;

  wchar_t
    *wide_path;

  /*
    Create a wide path under Windows.
  */
  count=MultiByteToWideChar(CP_UTF8,0,path,-1,NULL,0);
  if (count <= 0)
    return((wchar_t *) NULL);
  if ((count > MAX_PATH) && (strncmp(path,"\\\\?\\",4) != 0) &&
      (NTLongPathsEnabled() == MagickFalse))
    {
      char
        buffer[MagickPathExtent];

      wchar_t
        *long_path,
        short_path[MAX_PATH];

      (void) FormatLocaleString(buffer,MagickPathExtent,"\\\\?\\%s",path);
      count+=4;
      long_path=(wchar_t *) AcquireQuantumMemory(count,sizeof(*long_path));
      if (long_path == (wchar_t *) NULL)
        return((wchar_t *) NULL);
      count=MultiByteToWideChar(CP_UTF8,0,buffer,-1,long_path,count);
      if (count != 0)
        count=GetShortPathNameW(long_path,short_path,MAX_PATH);
      long_path=(wchar_t *) RelinquishMagickMemory(long_path);
      if ((count < 5) || (count >= MAX_PATH))
        return((wchar_t *) NULL);
      wide_path=(wchar_t *) AcquireQuantumMemory(count-3,sizeof(*wide_path));
      if (wide_path == (wchar_t *) NULL)
        return((wchar_t *) NULL);
      wcscpy(wide_path,short_path+4);
      return(wide_path);
    }
  wide_path=(wchar_t *) AcquireQuantumMemory(count,sizeof(*wide_path));
  if (wide_path == (wchar_t *) NULL)
    return((wchar_t *) NULL);
  count=MultiByteToWideChar(CP_UTF8,0,path,-1,wide_path,count);
  if (count == 0)
    {
      wide_path=(wchar_t *) RelinquishMagickMemory(wide_path);
      return((wchar_t *) NULL);
    }
  return(wide_path);
}

static inline struct dirent *NTReadDirectory(DIR *entry)
{
  int
    length,
    status;

  if (entry == (DIR *) NULL)
    return((struct dirent *) NULL);
  if (!entry->firsttime)
    {
      status=FindNextFileW(entry->hSearch,&entry->Win32FindData);
      if (status == 0)
        return((struct dirent *) NULL);
    }
  length=WideCharToMultiByte(CP_UTF8,0,entry->Win32FindData.cFileName,-1,
    entry->file_info.d_name,(int) sizeof(entry->file_info.d_name),NULL,NULL);
  if (length == 0)
    return((struct dirent *) NULL);
  entry->firsttime=FALSE;
  entry->file_info.d_namlen=(int) strlen(entry->file_info.d_name);
  return(&entry->file_info);
}
#endif

static inline MagickBooleanType MagickCreatePath(const char *path)
{
  char
    *directed_walk;

  const char
    *p,
    *start;

  int
    status = 0;

  size_t
    extent,
    offset;

  struct stat
    attributes;

  /*
    Create each missing directory along the path.  The path is walked in place
    (no strtok) so the routine is thread-safe, and a directory created by a
    concurrent thread or process (EEXIST) is not treated as a failure.  An
    existing component that is not a directory is an error (ENOTDIR).
  */
  if ((path == (const char *) NULL) || (*path == '\0'))
    {
      errno=EINVAL;
      return(MagickFalse);
    }
  extent=2*strlen(path)+2;
  directed_walk=(char *) AcquireCriticalMemory(extent*sizeof(*directed_walk));
  *directed_walk='\0';
  offset=0;
  if (*path == '/')
    directed_walk[offset++]='/';
  p=path;
  while (*p != '\0')
  {
    size_t
      length;

    while (*p == '/')
      p++;
    if (*p == '\0')
      break;
    start=p;
    while ((*p != '/') && (*p != '\0'))
      p++;
    length=(size_t) (p-start);
    (void) memcpy(directed_walk+offset,start,length);
    offset+=length;
    directed_walk[offset++]='/';
    directed_walk[offset]='\0';
    if (GetPathAttributes(directed_walk,&attributes) != MagickFalse)
      {
        if (S_ISDIR(attributes.st_mode) == 0)
          {
            errno=ENOTDIR;
            status=(-1);
            break;
          }
      }
    else
      {
        int
          error;

#if defined(MAGICKCORE_WINDOWS_SUPPORT)
        wchar_t
          *wide_path;

        wide_path=CreateWidePath(directed_walk);
        if (wide_path == (wchar_t *) NULL)
          {
            status=(-1);
            break;
          }
        status=_wmkdir(wide_path);
        error=errno;
        wide_path=(wchar_t *) RelinquishMagickMemory(wide_path);
#else
        status=mkdir(directed_walk,S_IRWXU | S_IRWXG | S_IROTH | S_IXOTH);
        error=errno;
#endif
        if ((status < 0) && (error == EEXIST))
          status=0;
        if (status < 0)
          {
            errno=error;
            status=(-1);
            break;
          }
      }
  }
  directed_walk=DestroyString(directed_walk);
  return(status == 0 ? MagickTrue : MagickFalse);
}

static inline int open_utf8(const char *path,int flags,mode_t mode)
{
#if !defined(MAGICKCORE_WINDOWS_SUPPORT) || defined(__CYGWIN__)
  return(open(path,flags,mode));
#else
   int
     status;

   wchar_t
     *path_wide;

   path_wide=CreateWidePath(path);
   if (path_wide == (wchar_t *) NULL)
     return(-1);
   status=_wopen(path_wide,flags,(int) mode);
   path_wide=(wchar_t *) RelinquishMagickMemory(path_wide);
   return(status);
#endif
}

static inline MagickBooleanType GetMagickCacheEntryAttributes(const char *path,
  struct stat *attributes)
{
  /*
    Like GetPathAttributes() but does not follow symbolic links, so a directory
    walk cannot be lured outside the repository or into a cycle.
  */
#if !defined(MAGICKCORE_WINDOWS_SUPPORT) || defined(__CYGWIN__)
  return(lstat(path,attributes) == 0 ? MagickTrue : MagickFalse);
#else
  return(GetPathAttributes(path,(void *) attributes));
#endif
}

static inline int rmdir_utf8(const char *path)
{
#if !defined(MAGICKCORE_WINDOWS_SUPPORT) || defined(__CYGWIN__)
  return(rmdir(path));
#else
   int
     status;

   wchar_t
     *path_wide;

   path_wide=CreateWidePath(path);
   if (path_wide == (wchar_t *) NULL)
     return(-1);
   status=_wrmdir(path_wide);
   path_wide=(wchar_t *) RelinquishMagickMemory(path_wide);
   return(status);
#endif
}

static inline int remove_utf8(const char *path)
{
#if !defined(MAGICKCORE_WINDOWS_SUPPORT) || defined(__CYGWIN__)
  return(remove(path));
#else
   int
     status;

   wchar_t
     *path_wide;

   path_wide=CreateWidePath(path);
   if (path_wide == (wchar_t *) NULL)
     return(-1);
   status=_wremove(path_wide);
   path_wide=(wchar_t *) RelinquishMagickMemory(path_wide);
   return(status);
#endif
}

static inline MagickBooleanType WriteMagickCacheFileExclusive(const char *path,
  const void *data,const size_t length)
{
  const unsigned char
    *p;

  int
    error,
    file;

  MagickBooleanType
    status;

  size_t
    i;

  ssize_t
    count;

  /*
    Create a new file and write its content.  O_EXCL makes "check that it does
    not exist, then create it" atomic, so two concurrent writers cannot both
    succeed; the loser gets errno == EEXIST.  On any failure the partially
    written file (which this call created) is removed and errno is preserved.
  */
  if ((path == (const char *) NULL) || ((data == NULL) && (length != 0)))
    {
      errno=EINVAL;
      return(MagickFalse);
    }
  file=open_utf8(path,O_WRONLY | O_CREAT | O_EXCL | O_BINARY,
    MagickCacheFileMode);
  if (file == -1)
    return(MagickFalse);
  p=(const unsigned char *) data;
  error=0;
  for (i=0; i < length; )
  {
    count=write(file,p+i,(size_t) MagickCacheMin(length-i,(size_t) SSIZE_MAX));
    if (count <= 0)
      {
        if ((count < 0) && (errno == EINTR))
          continue;
        error=(count < 0) ? errno : EIO;
        break;
      }
    i+=(size_t) count;
  }
  status=(i == length) ? MagickTrue : MagickFalse;
  if ((close_utf8(file) == -1) && (status != MagickFalse))
    {
      error=errno;
      status=MagickFalse;
    }
  if (status == MagickFalse)
    {
      (void) remove_utf8(path);
      errno=error;
    }
  return(status);
}

#if defined(__cplusplus) || defined(c_plusplus)
}
#endif

#endif
