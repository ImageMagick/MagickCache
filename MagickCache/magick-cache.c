/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%                  M   M   AAA    GGGG  IIIII   CCCC  K   K                   %
%                  MM MM  A   A  G        I    C      K  K                    %
%                  M M M  AAAAA  G GGG    I    C      KKK                     %
%                  M   M  A   A  G   G    I    C      K  K                    %
%                  M   M  A   A   GGGG  IIIII   CCCC  K   K                   %
%                                                                             %
%                      CCCC   AAA    CCCC  H   H  EEEEE                       %
%                     C      A   A  C      H   H  E                           %
%                     C      AAAAA  C      HHHHH  EEE                         %
%                     C      A   A  C      H   H  E                           %
%                      CCCC  A   A   CCCC  H   H  EEEEE                       %
%                                                                             %
%                         MagickCache CRUD Methods                            %
%                                                                             %
%                            Software Design                                  %
%                                Cristy                                       %
%                              March 2021                                     %
%                                                                             %
%                                                                             %
%  Copyright 1999 ImageMagick Studio LLC, a non-profit organization           %
%  dedicated to making software imaging solutions freely available.           %
%                                                                             %
%  You may not use this file except in compliance with the License.  You may  %
%  obtain a copy of the License at                                            %
%                                                                             %
%    https://imagemagick.org/script/license.php                               %
%                                                                             %
%  Unless required by applicable law or agreed to in writing, software        %
%  distributed under the License is distributed on an "AS IS" BASIS,          %
%  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.   %
%  See the License for the specific language governing permissions and        %
%  limitations under the License.                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  The MagickCache offers robust techniques and utilities for caching
%  various types of content, including images, image sequences, videos,
%  audio files, and metadata, within a designated local directory. All
%  content is memory-mapped to optimize retrieval efficiency. Furthermore,
%  you can enhance efficiency by selectively retrieving specific portions
%  of an image. Content can either be retained indefinitely or assigned
%  a time-to-live (TTL) to automatically remove it once the TTL duration
%  elapses. MagickCache is capable of accommodating an extensive library of
%  content, scaling to handle billions of images, making it a well-suited
%  choice for use as a web-based image service.
%
*/

#include <MagickCore/studio.h>
#include <MagickCore/MagickCore.h>
#include "MagickCache/MagickCache.h"
#include "MagickCache/magick-cache-private.h"

/*
  MagickCache defines.
*/
#define MagickCacheAPIVersion  1
#define MagickCacheMax(x,y)  (((x) > (y)) ? (x) : (y))
#define MagickCacheDigestExtent  64
#define MagickCacheNonce  "MagickCache"
#define MagickCacheNonceExtent  8
#define MagickCacheSignature  0xabacadabU
#define MagickCacheSentinelExtent  (sizeof(unsigned int)+ \
  MagickCacheNonceExtent+MagickCacheDigestExtent)
#define MagickCacheResourceSentinelExtent  (sizeof(unsigned int)+ \
  MagickCacheNonceExtent+sizeof(time_t)+2*sizeof(size_t)+ \
  MagickCacheDigestExtent)
#define ThrowMagickCacheException(severity,tag,context) \
{ \
  (void) ThrowMagickException(cache->exception,GetMagickModule(),severity,tag, \
    "`%s'",context); \
  CatchException(cache->exception); \
}

/*
  MagickCache structures.
*/
struct _MagickCache
{
  char
    *path;

  StringInfo
    *nonce,
    *passkey;

  char
    *digest;

  time_t
    timestamp;

  ExceptionInfo
    *exception;

  RandomInfo
    *random_info;

  MagickBooleanType
    debug,
    owner;  /* the passkey is the one the repository was created with */

  size_t
    signature;
};

struct _MagickCacheResource
{
  const MagickCache
    *preloaded;  /* properties just read from this cache; valid for one use */

  MagickCacheResourceType
    resource_type;

  char
    *iri,
    *project,
    *type,
    *id;

  size_t
    columns,
    rows,
    extent,
    version;

  StringInfo
    *nonce;

  time_t
    timestamp,
    ttl;

  void
    *blob;

  size_t
    blob_extent;  /* length passed to mmap(); extent can change underneath */

  MagickBooleanType
    memory_mapped,
    blob_is_image;

  ExceptionInfo
    *exception;

  MagickBooleanType
    debug;

  size_t
    signature;
};

struct ResourceNode
{
  char
    *path;

  struct ResourceNode
    *next;
};

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A c q u i r e M a g i c k C a c h e                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquireMagickCache() creates a MagickCache structure for getting or putting
%  resources, from or to the MagickCache repository.  NULL is returned if the
%  MagickCache repo is not found or if the repo is not compatible with the
%  current API version.
%
%  The format of the AcquireMagickCache method is:
%
%      MagickCache *AcquireMagickCache(const char *path,
%        const StringInfo *passkey)
%
%  A description of each parameter follows:
%
%    o path: the MagickCache path, absolute (e.g. /myrepo) or relative (e.g.
%      ./myrepo).
%
%    o passkey: the MagickCache passkey.
%
*/

static MagickBooleanType GetMagickCacheSentinel(MagickCache *cache,
  unsigned char *sentinel,const size_t length)
{
  unsigned char
    *p;

  unsigned int
    signature;

  /*
    Retrieve the MagickCache sentinel (bounds-checked).
  */
  if ((strlen(cache->digest) != MagickCacheDigestExtent) ||
      (length < MagickCacheSentinelExtent))
    return(MagickFalse);
  p=sentinel;
  p+=sizeof(signature);
  (void) memcpy(GetStringInfoDatum(cache->nonce),p,
    GetStringInfoLength(cache->nonce));
  p+=GetStringInfoLength(cache->nonce);
  (void) memcpy(cache->digest,p,strlen(cache->digest));
  p+=strlen(cache->digest);
  return(MagickTrue);
}

static MagickBooleanType IsMagickCacheOwner(const MagickCache *cache)
{
  char
    *digest;

  MagickBooleanType
    status;

  StringInfo
    *key;

  /*
    Is this the passkey the repository was created with?  The digest covers
    the passkey and the repository nonce.  Repositories created by earlier
    releases also covered the path exactly as typed at creation; accept that
    form too.
  */
  key=CloneStringInfo(cache->passkey);
  ConcatenateStringInfo(key,cache->nonce);
  digest=StringInfoToDigest(key);
  key=DestroyStringInfo(key);
  status=strcmp(cache->digest,digest) == 0 ? MagickTrue : MagickFalse;
  digest=DestroyString(digest);
  if (status != MagickFalse)
    return(status);
  key=StringToStringInfo(cache->path);
  ConcatenateStringInfo(key,cache->passkey);
  ConcatenateStringInfo(key,cache->nonce);
  digest=StringInfoToDigest(key);
  key=DestroyStringInfo(key);
  status=strcmp(cache->digest,digest) == 0 ? MagickTrue : MagickFalse;
  digest=DestroyString(digest);
  return(status);
}

static inline unsigned int GetMagickCacheSignature(const StringInfo *nonce)
{
  StringInfo
    *version;

  unsigned char
    *p;

  unsigned int
    signature;

  /*
    Generate a MagickCache signature based on the MagickCache properties.
  */
  version=AcquireStringInfo(MagickPathExtent);
  p=GetStringInfoDatum(version);
  (void) memcpy(p,MagickCachePackageName,strlen(MagickCachePackageName));
  p+=strlen(MagickCachePackageName);
  signature=MagickCacheAPIVersion;
  (void) memcpy(p,&signature,sizeof(signature));
  p+=sizeof(signature);
  signature=MagickCacheSignature;
  (void) memcpy(p,&signature,sizeof(signature));
  p+=sizeof(signature);
  SetStringInfoLength(version,(size_t) (p-GetStringInfoDatum(version)));
  ConcatenateStringInfo(version,nonce);
  signature=CRC32(GetStringInfoDatum(version),GetStringInfoLength(version));
  version=DestroyStringInfo(version);
  return(signature);
}

MagickExport MagickCache *AcquireMagickCache(const char *path,
  const StringInfo *passkey)
{
  char
    *sentinel_path;

  MagickCache
    *cache;

  size_t
    extent;

  struct stat
    attributes;

  unsigned int
    signature;

  void
    *sentinel;

  /*
    Confirm the path exists.
  */
  if (path == (const char *) NULL)
    return((MagickCache *) NULL);
  if (GetPathAttributes(path,&attributes) <= 0)
    return((MagickCache *) NULL);
  /*
    Basic sanity check passes, allocate & initialize a MagickCache struture.
  */
  cache=(MagickCache *) AcquireCriticalMemory(sizeof(*cache));
  (void) memset(cache,0,sizeof(*cache));
  cache->path=ConstantString(path);
  cache->timestamp=(time_t) attributes.st_ctime;
  cache->random_info=AcquireRandomInfo();
  cache->nonce=AcquireStringInfo(MagickCacheNonceExtent);
  if (passkey == (StringInfo *) NULL)
    cache->passkey=AcquireStringInfo(0);
  else
    cache->passkey=CloneStringInfo(passkey);
  cache->digest=StringInfoToDigest(cache->passkey);
  cache->exception=AcquireExceptionInfo();
  cache->debug=IsEventLogging();
  cache->signature=MagickCacheSignature;
  /*
    Validate the MagickCache sentinel.
  */
  sentinel_path=AcquireString(path);
  (void) ConcatenateString(&sentinel_path,"/");
  (void) ConcatenateString(&sentinel_path,MagickCacheSentinel);
  sentinel=FileToBlob(sentinel_path,MagickPathExtent,&extent,cache->exception);
  sentinel_path=DestroyString(sentinel_path);
  if (sentinel == NULL)
    {
      cache=DestroyMagickCache(cache);
      return((MagickCache *) NULL);
    }
  if (GetMagickCacheSentinel(cache,(unsigned char *) sentinel,extent) ==
      MagickFalse)
    {
      sentinel=RelinquishMagickMemory(sentinel);
      cache=DestroyMagickCache(cache);
      return((MagickCache *) NULL);
    }
  signature=GetMagickCacheSignature(cache->nonce);
  if (memcmp(&signature,sentinel,sizeof(signature)) != 0)
    {
      sentinel=RelinquishMagickMemory(sentinel);
      cache=DestroyMagickCache(cache);
      return((MagickCache *) NULL);
    }
  sentinel=RelinquishMagickMemory(sentinel);
  cache->owner=IsMagickCacheOwner(cache);
  return(cache);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   A c q u i r e M a g i c k C a c h e R e s o u r c e                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  AcquireMagickCacheResource() allocates the MagickCacheResource structure.
%  It is required before you can get or put metadata associated with resource
%  content.
%
%  The format of the AcquireMagickCacheResource method is:
%
%      MagickCacheResource *AcquireMagickCacheResource(MagickCache *cache,
%        const char *iri)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o iri: the IRI.
%
*/
MagickExport MagickCacheResource *AcquireMagickCacheResource(MagickCache *cache,
  const char *iri)
{
  MagickCacheResource
    *resource;

  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  resource=(MagickCacheResource *) AcquireCriticalMemory(sizeof(*resource));
  (void) memset(resource,0,sizeof(*resource));
  resource->nonce=GetRandomKey(cache->random_info,MagickCacheNonceExtent);
  resource->version=MagickCacheAPIVersion;
  resource->exception=AcquireExceptionInfo();
  resource->debug=cache->debug;
  resource->signature=MagickCacheSignature;
  (void) SetMagickCacheResourceIRI(cache,resource,iri);
  return(resource);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   C l e a r M a g i c k C a c h e E x c e p t i o n                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ClearMagickCacheException() clears any exceptions associated with the cache.
%
%  The format of the ClearMagickCacheException method is:
%
%      MagickBooleanType ClearMagickCacheException(MagickCache *cache)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
*/
MagickExport MagickBooleanType ClearMagickCacheException(MagickCache *cache)
{
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  if (cache->debug != MagickFalse)
    (void) LogMagickEvent(CacheEvent,GetMagickModule(),"%s",
      cache->path != (char *) NULL ? cache->path : "");
  ClearMagickException(cache->exception);
  return(MagickTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   C l e a r M a g i c k C a c h e R e s o u r c e E x c e p t i o n         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  ClearMagickCacheResourceException() clears any exceptions associated with
%  the resource.
%
%  The format of the ClearMagickCacheResourceException method is:
%
%      MagickBooleanType ClearMagickCacheResourceException(
%        MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport MagickBooleanType ClearMagickCacheResourceException(
  MagickCacheResource *resource)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if (resource->debug != MagickFalse)
    (void) LogMagickEvent(CacheEvent,GetMagickModule(),"%s",
      resource->iri != (char *) NULL ? resource->iri : "");
  ClearMagickException(resource->exception);
  return(MagickTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e E x t e n t                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceExtent() returns the resource extent associated with
%  the resource.  That is, the number of bytes the resource consumes on disk.
%
%  The format of the GetMagickCacheResourceExtent method is:
%
%      size_t GetMagickCacheResourceExtent(const MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport size_t GetMagickCacheResourceExtent(
  const MagickCacheResource *resource)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  return(resource->extent);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   C r e a t e M a g i c k C a c h e                                         %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  CreateMagickCache() creates a MagickCache repository suitably prepared for
%  storing and retrieving images, image sequences, video, and metadata
%  resources.
%
%  The format of the CreateMagickCache method is:
%
%      MagickBooleanType CreateMagickCache(const char *path,
%        const StringInfo *passkey)
%
%  A description of each parameter follows:
%
%    o path: the MagickCache directory path, absolute (e.g. /myrepo) or
%      relative (e.g. ./myrepo).
%
%    o passkey: the MagickCache passkey.
*/

static StringInfo *SetMagickCacheSentinel(const StringInfo *passkey)
{
  char
    *digest;

  RandomInfo
    *random_info;

  StringInfo
    *key_info,
    *cache_key,
    *sentinel;

  unsigned char
    *p;

  unsigned int
    signature;

  /*
    Create a MagickCache sentinel.
  */
  sentinel=AcquireStringInfo(MagickPathExtent);
  random_info=AcquireRandomInfo();
  key_info=GetRandomKey(random_info,MagickCacheNonceExtent);
  p=GetStringInfoDatum(sentinel);
  signature=GetMagickCacheSignature(key_info);
  (void) memcpy(p,&signature,sizeof(signature));
  p+=sizeof(signature);
  (void) memcpy(p,GetStringInfoDatum(key_info),MagickCacheNonceExtent);
  p+=MagickCacheNonceExtent;
  /*
    Do not hash the path: the owner must still be recognized after the
    repository is moved, or when it is named differently (./dmr, /opt/dmr/).
  */
  if (passkey != (const StringInfo *) NULL)
    cache_key=CloneStringInfo(passkey);
  else
    cache_key=AcquireStringInfo(0);
  ConcatenateStringInfo(cache_key,key_info);
  digest=StringInfoToDigest(cache_key);
  cache_key=DestroyStringInfo(cache_key);
  (void) memcpy(p,digest,strlen(digest));
  p+=strlen(digest);
  SetStringInfoLength(sentinel,(size_t) (p-GetStringInfoDatum(sentinel)));
  digest=DestroyString(digest);
  key_info=DestroyStringInfo(key_info);
  random_info=DestroyRandomInfo(random_info);
  return(sentinel);
}

MagickExport MagickBooleanType CreateMagickCache(const char *path,
  const StringInfo *passkey)
{
  char
    *sentinel_path;

  int
    error;

  MagickBooleanType
    status;

  StringInfo
    *meta;

  /*
    Create the MagickCache path.  An empty path would place the sentinel at
    "/.magickcache.sentinel", the filesystem root.
  */
  if ((path == (const char *) NULL) || (*path == '\0'))
    {
      errno=EINVAL;
      return(MagickFalse);
    }
  if (MagickCreatePath(path) == MagickFalse)
    return(MagickFalse);
  /*
    Create the MagickCache sentinel; fails with EEXIST if one already exists.
  */
  sentinel_path=AcquireString(path);
  (void) ConcatenateString(&sentinel_path,"/");
  (void) ConcatenateString(&sentinel_path,MagickCacheSentinel);
  meta=SetMagickCacheSentinel(passkey);
  status=WriteMagickCacheFileExclusive(sentinel_path,GetStringInfoDatum(meta),
    GetStringInfoLength(meta));
  error=errno;
  meta=DestroyStringInfo(meta);
  sentinel_path=DestroyString(sentinel_path);
  errno=error;
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e l e t e M a g i c k C a c h e R e s o u r c e                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DeleteMagickCacheResource() deletes a resource within the cache repository.
%
%  The format of the DeleteMagickCacheResource method is:
%
%      MagickBooleanType DeleteMagickCacheResource(MagickCache *cache,
%        MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the MagickCache resource.
%
*/

static void PruneMagickCacheDirectories(const MagickCache *cache,
  const char *iri)
{
  char
    *directory,
    *path,
    *q;

  int
    status;

  size_t
    length;

  /*
    Remove the (now empty) directories of an IRI, deepest first.  Stop at the
    first directory that cannot be removed since its parents are not empty.
  */
  directory=ConstantString(iri);
  length=strlen(directory);
  while ((length > 0) && (directory[length-1] == '/'))
    directory[--length]='\0';
  while (*directory != '\0')
  {
    path=AcquireString(cache->path);
    (void) ConcatenateString(&path,"/");
    (void) ConcatenateString(&path,directory);
    status=rmdir_utf8(path);
    path=DestroyString(path);
    if (status != 0)
      break;
    q=strrchr(directory,'/');
    if (q == (char *) NULL)
      break;
    *q='\0';
  }
  directory=DestroyString(directory);
}

MagickExport MagickBooleanType DeleteMagickCacheResource(MagickCache *cache,
  MagickCacheResource *resource)
{
  char
    *path;

  MagickBooleanType
    status;

  /*
    Check that resource id exists in MagickCache.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  status=GetMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(MagickFalse);
  /*
    Delete the resource sentinel first: this unpublishes the resource in one
    step, so a failure part way through never leaves a sentinel that points at
    missing content (which could then be neither read, deleted, nor re-put).
  */
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,MagickCacheResourceSentinel);
  if (remove_utf8(path) != 0)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot delete resource","`%s'",resource->iri);
      path=DestroyString(path);
      return(MagickFalse);
    }
  path=DestroyString(path);
  /*
    Delete the resource content and, for images, the pixel cache file.
  */
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  if (remove_utf8(path) != 0)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot delete resource content","`%s'",resource->iri);
      status=MagickFalse;
    }
  (void) ConcatenateString(&path,".cache");
  (void) remove_utf8(path);
  path=DestroyString(path);
  /*
    Delete resource IRI in MagickCache.
  */
  PruneMagickCacheDirectories(cache,resource->iri);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y M a g i c k C a c h e                                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroyMagickCache() deallocates memory associated with a MagickCache.
%
%  The format of the DestroyMagickCache method is:
%
%      MagickCache *DestroyMagickCache(MagickCache *cache)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
*/
MagickExport MagickCache *DestroyMagickCache(MagickCache *cache)
{
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  if (cache->path != (char *) NULL )
    cache->path=DestroyString(cache->path);
  if (cache->nonce != (StringInfo *) NULL )
    cache->nonce=DestroyStringInfo(cache->nonce);
  if (cache->digest != (char *) NULL )
    cache->digest=DestroyString(cache->digest);
  if (cache->random_info != (RandomInfo *) NULL)
    cache->random_info=DestroyRandomInfo(cache->random_info);
  if (cache->passkey != (StringInfo *) NULL )
    cache->passkey=DestroyStringInfo(cache->passkey);
  if (cache->exception != (ExceptionInfo *) NULL)
    cache->exception=DestroyExceptionInfo(cache->exception);
  cache->signature=(~MagickCacheSignature);
  cache=(MagickCache *) RelinquishMagickMemory(cache);
  return(cache);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   D e s t r o y M a g i c k C a c h e R e s o u r c e                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  DestroyMagickCacheResource() deallocates memory associated with a resource.
%
%  The format of the DestroyMagickCacheResource method is:
%
%      MagickCacheResource *DestroyMagickCacheResource(
%        MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/

static MagickBooleanType UnmapResourceBlob(void *map,const size_t length)
{
#if defined(MAGICKCORE_HAVE_MMAP)
  int
    status;

  status=munmap(map,length);
  return(status == -1 ? MagickFalse : MagickTrue);
#else
  (void) map;
  (void) length;
  return(MagickFalse);
#endif
}

static void DestroyMagickCacheResourceBlob(MagickCacheResource *resource)
{
  /*
    The blob is either an image list (GetMagickCacheResourceImage), a memory
    map, or heap memory.  Track which, and never leave a dangling pointer.
  */
  if (resource->blob_is_image != MagickFalse)
    {
      resource->blob=DestroyImageList((Image *) resource->blob);
      resource->blob_is_image=MagickFalse;
    }
  else
    if (resource->memory_mapped == MagickFalse)
      resource->blob=RelinquishMagickMemory(resource->blob);
    else
      {
        (void) UnmapResourceBlob(resource->blob,resource->blob_extent);
        resource->memory_mapped=MagickFalse;
      }
  resource->blob=NULL;
  resource->blob_extent=0;
}

MagickExport MagickCacheResource *DestroyMagickCacheResource(
  MagickCacheResource *resource)
{
  /*
   Deallocate memory associated with a resource.
  */
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if (resource->blob != NULL)
    DestroyMagickCacheResourceBlob(resource);
  if (resource->iri != (char *) NULL)
    resource->iri=DestroyString(resource->iri);
  if (resource->project != (char *) NULL)
    resource->project=DestroyString(resource->project);
  if (resource->type != (char *) NULL)
    resource->type=DestroyString(resource->type);
  if (resource->id != (char *) NULL)
    resource->id=DestroyString(resource->id);
  if (resource->nonce != (StringInfo *) NULL)
    resource->nonce=DestroyStringInfo(resource->nonce);
  if (resource->exception != (ExceptionInfo *) NULL)
    resource->exception=DestroyExceptionInfo(resource->exception);
  resource->signature=(~MagickCacheSignature);
  resource=(MagickCacheResource *) RelinquishMagickMemory(resource);
  return(resource);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e E x c e p t i o n                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheException() returns the severity, reason, and description of
%  any exception that occurs associated with the cache repository.
%
%  The format of the GetMagickCacheException method is:
%
%      char *GetMagickCacheException(const MagickCache *cache,
%        ExceptionType *severity)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o severity: the severity of the error is returned here.
%
*/
MagickExport char *GetMagickCacheException(const MagickCache *cache,
  ExceptionType *severity)
{
  char
    *description;

  assert(cache != (const MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  if (cache->debug != MagickFalse)
    (void) LogMagickEvent(CacheEvent,GetMagickModule(),"%s",cache->path);
  assert(severity != (ExceptionType *) NULL);
  *severity=cache->exception->severity;
  description=(char *) AcquireQuantumMemory(2UL*MagickPathExtent,
    sizeof(*description));
  if (description == (char *) NULL)
    {
      (void) ThrowMagickException(cache->exception,GetMagickModule(),CacheError,
        "MemoryAllocationFailed","`%s'",cache->path);
      return((char *) NULL);
    }
  *description='\0';
  if (cache->exception->reason != (char *) NULL)
    (void) CopyMagickString(description,GetLocaleExceptionMessage(
      cache->exception->severity,cache->exception->reason),MagickPathExtent);
  if (cache->exception->description != (char *) NULL)
    {
      (void) ConcatenateMagickString(description," (",MagickPathExtent);
      (void) ConcatenateMagickString(description,GetLocaleExceptionMessage(
        cache->exception->severity,cache->exception->description),
        MagickPathExtent);
      (void) ConcatenateMagickString(description,")",MagickPathExtent);
    }
  return(description);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResource() get meta content associated with a resource
%  identified by its IRI.  MagickTrue is returned if the resource exists
%  otherwise MagickFalse.
%
%  The format of the GetMagickCacheResource method is:
%
%      MagickBooleanType GetMagickCacheResource(MagickCache *cache,
%        MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
*/

static MagickBooleanType GetMagickCacheResourceSentinel(
  MagickCacheResource *resource,unsigned char *sentinel,const size_t length)
{
  unsigned char
    *p;

  unsigned int
    signature;

  /*
    Get the MagickCache resource sentinel (bounds-checked).
  */
  if (length < MagickCacheResourceSentinelExtent)
    return(MagickFalse);
  p=sentinel;
  p+=sizeof(signature);
  (void) memcpy(GetStringInfoDatum(resource->nonce),p,
    GetStringInfoLength(resource->nonce));
  p+=GetStringInfoLength(resource->nonce);
  (void) memcpy(&resource->ttl,p,sizeof(resource->ttl));
  p+=sizeof(resource->ttl);
  (void) memcpy(&resource->columns,p,sizeof(resource->columns));
  p+=sizeof(resource->columns);
  (void) memcpy(&resource->rows,p,sizeof(resource->rows));
  p+=sizeof(resource->rows);
  if (resource->id != (char *) NULL)
    resource->id=DestroyString(resource->id);
  resource->id=StringInfoToDigest(resource->nonce);
  if (strlen(resource->id) != MagickCacheDigestExtent)
    return(MagickFalse);
  (void) memcpy(resource->id,p,strlen(resource->id));
  p+=strlen(resource->id);
  {
    const char
      *q;

    /*
      The ID is a hex digest and becomes a path component: reject anything
      else (e.g. a tampered sentinel containing path separators, or an
      embedded NUL that would shorten the ID to the empty string and make the
      resource path name its directory).
    */
    for (q=resource->id; *q != '\0'; q++)
      if (isxdigit((int) ((unsigned char) *q)) == 0)
        return(MagickFalse);
    if ((size_t) (q-resource->id) != MagickCacheDigestExtent)
      return(MagickFalse);
  }
  return(MagickTrue);
}

static void SetMagickCacheResourceID(MagickCache *cache,
  MagickCacheResource *resource)
{
  char
    *digest;

  StringInfo
    *signature;

  /*
    Set a MagickCache resource ID.
  */
  signature=StringToStringInfo(resource->iri);
  ConcatenateStringInfo(signature,resource->nonce);
  ConcatenateStringInfo(signature,cache->passkey);
  ConcatenateStringInfo(signature,cache->nonce);
  digest=StringInfoToDigest(signature);
  signature=DestroyStringInfo(signature);
  if (resource->id != (char *) NULL)
    resource->id=DestroyString(resource->id);
  resource->id=digest;
}

MagickExport MagickBooleanType GetMagickCacheResource(MagickCache *cache,
  MagickCacheResource *resource)
{
  char
    *path;

  size_t
    extent;

  struct stat
    attributes;

  unsigned int
    signature;

  void
    *sentinel;

  /*
    Validate the MagickCache resource sentinel.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if (resource->iri == (char *) NULL)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"invalid resource IRI","`%s'","");
      return(MagickFalse);
    }
  if (resource->preloaded == cache)
    {
      /*
        IterateMagickCacheResources() read this resource immediately before it
        invoked the callback; do not read it again.
      */
      resource->preloaded=(const MagickCache *) NULL;
      return(MagickTrue);
    }
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,MagickCacheResourceSentinel);
  sentinel=FileToBlob(path,MagickPathExtent,&extent,resource->exception);
  if (sentinel == NULL)
    {
      path=DestroyString(path);
      return(MagickFalse);
    }
  if (GetMagickCacheResourceSentinel(resource,(unsigned char *) sentinel,
        extent) == MagickFalse)
    {
      sentinel=RelinquishMagickMemory(sentinel);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"corrupt resource sentinel","`%s'",path);
      path=DestroyString(path);
      return(MagickFalse);
    }
  signature=GetMagickCacheSignature(resource->nonce);
  /*
    Validate the resource sentinel signature.
  */
  if (memcmp(&signature,sentinel,sizeof(signature)) != 0)
    {
      sentinel=RelinquishMagickMemory(sentinel);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"resource sentinel signature mismatch","`%s'",path);
      path=DestroyString(path);
      return(MagickFalse);
    }
  path=DestroyString(path);
  sentinel=RelinquishMagickMemory(sentinel);
  if (cache->owner == MagickFalse)
    SetMagickCacheResourceID(cache,resource);
  /*
    Verify resource exists.
  */
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  if (GetPathAttributes(path,&attributes) <= 0)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot access resource","`%s'",path);
      path=DestroyString(path);
      return(MagickFalse);
    }
  resource->timestamp=(time_t) attributes.st_ctime;
  resource->extent=(size_t) attributes.st_size;
  if (resource->resource_type == ImageResourceType)
    {
      /*
        The pixels of an image live in a companion file.
      */
      (void) ConcatenateString(&path,".cache");
      if (GetPathAttributes(path,&attributes) > 0)
        resource->extent+=(size_t) attributes.st_size;
    }
  path=DestroyString(path);
  return(MagickTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e B l o b                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceBlob() gets a blob associated with a resource
%  identified by its IRI.
%
%  The format of the GetMagickCacheResourceBlob method is:
%
%      void *GetMagickCacheResourceBlob(MagickCache *cache,
%        MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
*/

static void *MapResourceBlob(int file,const MapMode mode,
  const MagickOffsetType offset,const size_t length)
{
#if defined(MAGICKCORE_HAVE_MMAP)
  int
    flags,
    protection;

  void
    *map;

  /*
    Map file.
  */
  flags=0;
  if (file == -1)
#if defined(MAP_ANONYMOUS)
    flags|=MAP_ANONYMOUS;
#else
    return(NULL);
#endif
  switch (mode)
  {
    case ReadMode:
    default:
    {
      protection=PROT_READ;
      flags|=MAP_PRIVATE;
      break;
    }
    case WriteMode:
    {
      protection=PROT_WRITE;
      flags|=MAP_SHARED;
      break;
    }
    case IOMode:
    {
      protection=PROT_READ | PROT_WRITE;
      flags|=MAP_SHARED;
      break;
    }
  }
#if !defined(MAGICKCORE_HAVE_HUGEPAGES) || !defined(MAP_HUGETLB)
  map=mmap((char *) NULL,length,protection,flags,file,offset);
#else
  map=mmap((char *) NULL,length,protection,flags | MAP_HUGETLB,file,offset);
  if (map == MAP_FAILED)
    map=mmap((char *) NULL,length,protection,flags,file,offset);
#endif
  if (map == MAP_FAILED)
    return(NULL);
  return(map);
#else
  (void) file;
  (void) mode;
  (void) offset;
  (void) length;
  return(NULL);
#endif
}

static MagickBooleanType ResourceToBlob(MagickCacheResource *resource,
  const char *path,const MagickBooleanType terminate)
{
  int
    file;

  ssize_t
    count = 0,
    i;

  struct stat
    attributes;

  /*
    Convert the resource identified by its IRI to a blob.  If terminate is
    set, the blob is guaranteed to be NUL-terminated (metadata is consumed as
    a C string): a memory map is only returned when its last byte is NUL.
  */
  file=open_utf8(path,O_RDONLY | O_BINARY,0);
  if (file == -1)
    {
      /*
        Never fall through with an invalid descriptor: MapResourceBlob() treats
        -1 as an anonymous (zero-filled) mapping.
      */
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot get resource","`%s'",resource->iri);
      return(MagickFalse);
    }
  /*
    Size the blob from the open descriptor (not a separate stat of the path),
    and refuse anything that is not a regular file or cannot fit in memory.
  */
  if ((fstat(file,&attributes) != 0) || (S_ISREG(attributes.st_mode) == 0) ||
      (attributes.st_size < 0) || ((MagickSizeType) attributes.st_size >=
       (MagickSizeType) (~((size_t) 0))))
    {
      (void) close_utf8(file);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot get resource","`%s'",resource->iri);
      return(MagickFalse);
    }
  if (resource->blob != NULL)
    DestroyMagickCacheResourceBlob(resource);
  resource->extent=(size_t) attributes.st_size;
  if (resource->extent != 0)
    {
      resource->blob=MapResourceBlob(file,ReadMode,0,resource->extent);
      if ((resource->blob != NULL) && (terminate != MagickFalse) &&
          (((const unsigned char *) resource->blob)[resource->extent-1] != '\0'))
        {
          /*
            Not NUL-terminated: reading it as a string would run off the end
            of the mapping.  Fall back to a heap copy with a terminator.
          */
          (void) UnmapResourceBlob(resource->blob,resource->extent);
          resource->blob=NULL;
        }
      if (resource->blob != NULL)
        {
          resource->memory_mapped=MagickTrue;
          resource->blob_extent=resource->extent;
          if (close_utf8(file) == -1)
            {
              DestroyMagickCacheResourceBlob(resource);
              (void) ThrowMagickException(resource->exception,
                GetMagickModule(),CacheError,"cannot get resource","`%s'",
                resource->iri);
              return(MagickFalse);
            }
          return(MagickTrue);
        }
    }
  /*
    Fall back to reading the file; allocate one extra byte so that the blob is
    always NUL-terminated (metadata is consumed as a C string).
  */
  resource->blob=AcquireMagickMemory(resource->extent+1);
  if (resource->blob == NULL)
    {
      (void) close_utf8(file);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        ResourceLimitError,"memory allocation failed","`%s'",resource->iri);
      return(MagickFalse);
    }
  for (i=0; i < (ssize_t) resource->extent; i+=count)
  {
    errno=0;
    count=read(file,(unsigned char *) resource->blob+i,(size_t)
      MagickCacheMin(resource->extent-(size_t) i,(size_t) SSIZE_MAX));
    if (count <= 0)
      {
        count=0;
        if (errno != EINTR)
          break;
      }
  }
  if (i < (ssize_t) resource->extent)
    {
      (void) close_utf8(file);
      resource->blob=RelinquishMagickMemory(resource->blob);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot get resource","`%s'",resource->iri);
      return(MagickFalse);
    }
  ((unsigned char *) resource->blob)[resource->extent]='\0';
  resource->blob_extent=resource->extent+1;
  if (close_utf8(file) == -1)
    {
      resource->blob=RelinquishMagickMemory(resource->blob);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot get resource","`%s'",resource->iri);
      return(MagickFalse);
    }
  return(MagickTrue);
}

MagickExport void *GetMagickCacheResourceBlob(MagickCache *cache,
  MagickCacheResource *resource)
{
  char
    *path;

  MagickBooleanType
    status;

  /*
    Get the blob associated with a resource identified by its IRI.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  status=GetMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(NULL);
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  status=ResourceToBlob(resource,path,MagickFalse);
  path=DestroyString(path);
  if (status == MagickFalse)
    return((void *) NULL);
  return((void *) resource->blob);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e E x c e p t i o n             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceException() returns the severity, reason, and
%  description of any exception that occurs assoicated with a resource.
%
%  The format of the GetMagickCacheException method is:
%
%      char *GetMagickCacheResourceException(
%        const MagickCacheResource  *resource,ExceptionType *severity)
%
%  A description of each parameter follows:
%
%    o resource: the magick resource.
%
%    o severity: the severity of the error is returned here.
%
*/
MagickExport char *GetMagickCacheResourceException(
  const MagickCacheResource *resource,ExceptionType *severity)
{
  char
    *description;

  /*
    Get a MagickCache resource exception.
  */
  assert(resource != (const MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if (resource->debug != MagickFalse)
    (void) LogMagickEvent(CacheEvent,GetMagickModule(),"%s",
      resource->iri != (char *) NULL ? resource->iri : "");
  assert(severity != (ExceptionType *) NULL);
  *severity=resource->exception->severity;
  description=(char *) AcquireQuantumMemory(2UL*MagickPathExtent,
    sizeof(*description));
  if (description == (char *) NULL)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"MemoryAllocationFailed","`%s'",resource->iri);
      return((char *) NULL);
    }
  *description='\0';
  if (resource->exception->reason != (char *) NULL)
    (void) CopyMagickString(description,GetLocaleExceptionMessage(
      resource->exception->severity,resource->exception->reason),
      MagickPathExtent);
  if (resource->exception->description != (char *) NULL)
    {
      (void) ConcatenateMagickString(description," (",MagickPathExtent);
      (void) ConcatenateMagickString(description,GetLocaleExceptionMessage(
        resource->exception->severity,resource->exception->description),
        MagickPathExtent);
      (void) ConcatenateMagickString(description,")",MagickPathExtent);
    }
  return(description);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e I D                           %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceID() returns a unique resource ID in the ID parameter.
%
%  The format of the GetMagickCacheResourceID method is:
%
%      MagickBooleanType GetMagickCacheResourceID(MagickCache *cache,
%        const size_t length,char *id)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o length: the length of the ID.
%
%    o id: a buffer that is at least `length` bytes long.
%
*/
MagickExport MagickBooleanType GetMagickCacheResourceID(MagickCache *cache,
  const size_t length,char *id)
{
  ssize_t
    i,
    j;

  StringInfo
    *passkey;

  unsigned char
    *code;

  /*
    Get the MagickCache resource ID.
  */
  assert(cache != (const MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  if ((length == 0) || (id == (char *) NULL))
    return(MagickFalse);
  /*
    Fill exactly `length` characters (no terminating NUL is written) drawn
    from [A-Za-z0-9], so the ID is always a safe path component.
  */
  j=0;
  while (j < (ssize_t) length)
  {
    passkey=GetRandomKey(cache->random_info,length);
    if (passkey == (StringInfo *) NULL)
      return(MagickFalse);
    code=GetStringInfoDatum(passkey);
    for (i=0; (i < (ssize_t) length) && (j < (ssize_t) length); i++)
    {
      if ((code[i] > 0x7f) || (isalnum((int) code[i]) == 0))
        continue;
      id[j++]=(char) code[i];
    }
    passkey=DestroyStringInfo(passkey);
  }
  return(MagickTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e I m a g e                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceImage() gets an image associated with a resource
%  identified by its IRI from the cache repository. To retrieve the entire
%  image, set the extract parameter to NULL.  Otherwise specify the size and
%  offset of a portion of the image, e.g. 100x100+0+1.  If you do not specify
%  the offset, the image is instead resized, e.g. 100x100 returns the image
%  resized while still retaining the original aspect ratio.
%
%  The format of the GetMagickCacheResourceImage method is:
%
%      Image *GetMagickCacheResourceImage(MagickCache *cache,
%        MagickCacheResource *resource,const char *extract)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
%    o extract: the extract geometry.
%
*/
MagickExport Image *GetMagickCacheResourceImage(MagickCache *cache,
  MagickCacheResource *resource,const char *extract)
{
  char
    *path;

  ImageInfo
    *image_info;

  MagickBooleanType
    status;

  /*
    Return the resource identified by its IRI as an image.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  status=GetMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return((Image *) NULL);
  if ((resource->resource_type == BlobResourceType) ||
      (resource->resource_type == MetaResourceType))
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"resource is not an image","`%s'",resource->iri);
      return((Image *) NULL);
    }
  if ((extract != (const char *) NULL) &&
      ((strpbrk(extract,"[]") != (char *) NULL) ||
       ((IsGeometry(extract) == MagickFalse) &&
        (IsSceneGeometry(extract,MagickFalse) == MagickFalse))))
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        OptionError,"invalid extract geometry","`%s'",extract);
      return((Image *) NULL);
    }
  /*
    The explicit "mpc:" prefix pins the coder, so a repository path that
    happens to begin with "name:" is never taken as a format specifier.
  */
  path=AcquireString("mpc:");
  (void) ConcatenateString(&path,cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  if (extract != (const char *) NULL)
    {
      (void) ConcatenateString(&path,"[");
      (void) ConcatenateString(&path,extract);
      (void) ConcatenateString(&path,"]");
    }
  if (strlen(path) > (MagickPathExtent-2))
    {
      path=DestroyString(path);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"resource path too long","`%s'",resource->iri);
      errno=ENAMETOOLONG;
      return((Image *) NULL);
    }
  image_info=AcquireImageInfo();
  (void) CopyMagickString(image_info->filename,path,MagickPathExtent);
  (void) CopyMagickString(image_info->magick,"MPC",MagickPathExtent);
  if (resource->blob != NULL)
    DestroyMagickCacheResourceBlob(resource);
  resource->blob=(void *) ReadImage(image_info,resource->exception);
  if (resource->blob == (void *) NULL)
    (void) ThrowMagickException(resource->exception,GetMagickModule(),
      CacheError,"cannot get resource","`%s'",resource->iri);
  else
    {
      const Image *image = (const Image *) resource->blob;
      resource->blob_is_image=MagickTrue;
      resource->columns=image->columns;
      resource->rows=image->rows;
    }
  path=DestroyString(path);
  image_info=DestroyImageInfo(image_info);
  return((Image *) resource->blob);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e I R I                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceIRI() gets a resource identified by its IRI in the
%  cache repository.
%
%  The format of the GetMagickCacheResourceIRI method is:
%
%      char *GetMagickCacheResourceIRI(MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport char *GetMagickCacheResourceIRI(
  const MagickCacheResource *resource)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  return(resource->iri);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e M e t a                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceMeta() gets any metadata associated with the resource
%  in the cache repository..
%
%  The format of the GetMagickCacheResourceMeta method is:
%
%      char *GetMagickCacheResourceMeta(MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
*/
MagickExport char *GetMagickCacheResourceMeta(MagickCache *cache,
  MagickCacheResource *resource)
{
  char
    *path;

  MagickBooleanType
    status;

  /*
    Return the resource identified by its IRI as metadata.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  status=GetMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return((char *) NULL);
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  status=ResourceToBlob(resource,path,MagickTrue);
  path=DestroyString(path);
  if (status == MagickFalse)
    return((char *) NULL);
  return((char *) resource->blob);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e S i z e                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceSize() returns the size of the image associated with
%  the resource in the cache repository.
%
%  The format of the GetMagickCacheResourceSize method is:
%
%      void GetMagickCacheResourceSize(
%        const MagickCacheResource *resource,size_t *columns,size_t *rows)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport void GetMagickCacheResourceSize(
  const MagickCacheResource *resource,size_t *columns,size_t *rows)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  *columns=resource->columns;
  *rows=resource->rows;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e T i m e s t a m p             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceTimestamp() returns the timestamp associated with a
%  resource in the cache repository.
%
%  The format of the GetMagickCacheResourceTimestamp method is:
%
%      time_t GetMagickCacheResourceTimestamp(
%        const MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport time_t GetMagickCacheResourceTimestamp(
  const MagickCacheResource *resource)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  return(resource->timestamp);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e T T L                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceTTL() returns the time-to-live associated with a
%  resource in the cache repository.
%
%  The format of the GetMagickCacheResourceTTL method is:
%
%      time_t GetMagickCacheResourceTTL(const MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport time_t GetMagickCacheResourceTTL(
  const MagickCacheResource *resource)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  return(resource->ttl);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e T y p e                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceType() returns the type associated with a resource in
%  the cache respository.
%
%  The format of the GetMagickCacheResourceType method is:
%
%      MagickCacheResourceType GetMagickCacheResourceType(
%        const MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport MagickCacheResourceType GetMagickCacheResourceType(
  const MagickCacheResource *resource)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  return(resource->resource_type);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e R e s o u r c e V e r s i o n                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheResourceVersion() returns the version associated with a
%  resource in the cache repository.
%
%  The format of the GetMagickCacheResourceVersion method is:
%
%      size_t GetMagickCacheResourceVersion(
%        const MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
*/
MagickExport size_t GetMagickCacheResourceVersion(
  const MagickCacheResource *resource)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  return(resource->version);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   G e t M a g i c k C a c h e T i m e s t a m p                             %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  GetMagickCacheTimestamp() returns the timestamp associated with the cache
%  repository.
%
%  The format of the GetMagickCacheTimestamp method is:
%
%      time_t GetMagickCacheTimestamp(const MagickCache *cache)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
*/
MagickExport time_t GetMagickCacheTimestamp(const MagickCache *cache)
{
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  return(cache->timestamp);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   I d e n t i f y M a g i c k C a c h e R e s o u r c e                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  IdentifyMagickCacheResource() identifies a resource within the cache
%  repository.
%
%  The format of the IdentifyMagickCacheResource method is:
%
%      MagickBooleanType IdentifyMagickCacheResource(MagickCache *cache,
%        MagickCacheResource *resource,FILE *file)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o iri: the IRI.
%
%    o file: the file.
%
*/
static MagickBooleanType IsResourceExpired(const MagickCacheResource *resource)
{
  /*
    timestamp+ttl < now, computed without signed time_t overflow.
  */
  if (resource->ttl == 0)
    return(MagickFalse);
  return(difftime(time((time_t *) NULL),resource->timestamp) >
    (double) resource->ttl ? MagickTrue : MagickFalse);
}

MagickExport MagickBooleanType IdentifyMagickCacheResource(MagickCache *cache,
  MagickCacheResource *resource,FILE *file)
{
  char
    extent[MagickPathExtent],
    iso8601[sizeof("9999-99-99T99:99:99Z")],
    size[MagickPathExtent];

  int
    expired;

  MagickBooleanType
    status;

  MagickOffsetType
    ttl;

  struct tm
    timestamp;

  /*
    If the resource ID exists, identify it.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if (file == (FILE *) NULL)
    return(MagickFalse);
  status=GetMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(MagickFalse);
  *size='\0';
  if (resource->resource_type == ImageResourceType)
    (void) snprintf(size,MagickPathExtent,"[%gx%g]",(double) resource->columns,
      (double) resource->rows);
  (void) FormatMagickSize(GetMagickCacheResourceExtent(resource),MagickTrue,
    "B",MagickPathExtent,extent);
  /*
    strftime() leaves the buffer indeterminate when it fails (e.g. a year past
    9999), so never print it unchecked.
  */
  (void) CopyMagickString(iso8601,"unknown",sizeof(iso8601));
  if (GetMagickUTCTime(&resource->timestamp,&timestamp) != (struct tm *) NULL)
    if (strftime(iso8601,sizeof(iso8601),"%Y-%m-%dT%H:%M:%SZ",&timestamp) == 0)
      (void) CopyMagickString(iso8601,"unknown",sizeof(iso8601));
  expired=IsResourceExpired(resource) != MagickFalse ? '*' : ' ';
  ttl=(MagickOffsetType) resource->ttl;
  (void) fprintf(file,"%s%s %s %.20g:%02d:%02d:%02d%c %s\n",
    GetMagickCacheResourceIRI(resource),size,extent,(double) (ttl/86400),
    (int) ((ttl % 86400)/3600),(int) ((ttl % 3600)/60),(int) (ttl % 60),
    expired,iso8601);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   I s M a g i c k C a c h e R e s o u r c e E x p i r e d                   %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  IsMagickCacheResourceExpired() returns MagickTrue if the resource creation
%  date plus the time to live is earlier than the current time (the resource
%  has expired).  MagickFalse is returned if the resource has not expired or
%  does not exist.  Note, a resource with a time to live of zero never
%  expires.
%
%  The format of the IsMagickCacheResourceExpired method is:
%
%      MagickBooleanType IsMagickCacheResourceExpired(MagickCache *cache,
%        MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o iri: the IRI.
%
*/
MagickExport MagickBooleanType IsMagickCacheResourceExpired(MagickCache *cache,
  MagickCacheResource *resource)
{
  MagickBooleanType
    status;

  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  status=GetMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(status);
  if (IsResourceExpired(resource) != MagickFalse)
    {
#if defined(ESTALE)
      errno=ESTALE;
#endif
      return(MagickTrue);
    }
  return(MagickFalse);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   I t e r a t e M a g i c k C a c h e R e s o u r c e s                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  IterateMagickCacheResources() iterates over all the resources in the
%  MagickCache and calls the callback() method once for each resource
%  discovered with three arguments: the MagickCache, the current resource, and
%  a user context.  Use the resource `get` methods to retrieve any associated
%  metadata such as the IRI or time-to-live.  To terminate the iteration, have
%  callback() return MagickFalse.
%
%  The format of the IterateMagickCacheResources method is:
%
%      MagickBooleanType IterateMagickCacheResources(MagickCache *cache,
%        const char *iri,const void *context,
%        MagickBooleanType (*callback)(MagickCache *cache,
%        MagickCacheResource *resource,const void *context))
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o iri: visit the resources at or below this IRI.  NULL, "" or "/" visits
%      the entire repository.  MagickFalse is returned, with errno set to
%      ENOENT, if there is no such path.
%
%    o context: passed to the callback unchanged.
%
%    o callback: called once per resource, in no particular order.  It may
%      delete the resource it is given.
%
*/

static MagickBooleanType IsValidMagickCacheIRI(const char *iri,
  const size_t minimum)
{
  const char
    *p,
    *start;

  size_t
    components,
    length;

  /*
    Reject IRIs that could escape the repository (absolute paths, "." or ".."
    components, backslashes, control characters) or that contain empty
    components.
  */
  if ((iri == (const char *) NULL) || (*iri == '/'))
    return(MagickFalse);
  components=0;
  p=iri;
  while (*p != '\0')
  {
    start=p;
    while ((*p != '/') && (*p != '\0'))
    {
      if (((unsigned char) *p < 0x20) || (*p == 0x7f) || (*p == '\\'))
        return(MagickFalse);
#if defined(MAGICKCORE_WINDOWS_SUPPORT)
      if (*p == ':')
        return(MagickFalse);
#endif
      p++;
    }
    length=(size_t) (p-start);
    if (length == 0)
      return(MagickFalse);
    if (((length == 1) && (start[0] == '.')) ||
        ((length == 2) && (start[0] == '.') && (start[1] == '.')))
      return(MagickFalse);
    /*
      The sentinel names are reserved: as an IRI component they would collide
      with the bookkeeping files of the repository or of another resource.
    */
    if (((length == strlen(MagickCacheSentinel)) &&
         (LocaleNCompare(start,MagickCacheSentinel,length) == 0)) ||
        ((length == strlen(MagickCacheResourceSentinel)) &&
         (LocaleNCompare(start,MagickCacheResourceSentinel,length) == 0)))
      return(MagickFalse);
    components++;
    if (*p == '/')
      p++;
  }
  return(components >= minimum ? MagickTrue : MagickFalse);
}

static struct ResourceNode *AcquireResourceNode(const char *path,
  struct ResourceNode *next)
{
  size_t
    length;

  struct ResourceNode
    *node;

  node=(struct ResourceNode *) AcquireCriticalMemory(sizeof(*node));
  length=strlen(path)+1;
  node->path=(char *) AcquireCriticalMemory(length*sizeof(*node->path));
  (void) memcpy(node->path,path,length);
  node->next=next;
  return(node);
}

static struct ResourceNode *DestroyResourceNode(struct ResourceNode *node)
{
  node->path=(char *) RelinquishMagickMemory(node->path);
  return((struct ResourceNode *) RelinquishMagickMemory(node));
}

MagickExport MagickBooleanType IterateMagickCacheResources(MagickCache *cache,
  const char *iri,const void *context,MagickBooleanType (*callback)(
  MagickCache *cache,MagickCacheResource *resource,const void *context))
{
  char
    *path,
    *tail;

  const char
    *resource_iri;

  DIR
    *directory;

  int
    error = 0;

  MagickBooleanType
    is_directory,
    is_root = MagickTrue,
    status,
    terminated;

  size_t
    length;

  struct dirent
    *entry;

  struct ResourceNode
    *head,
    *node;

  struct stat
    attributes;

  /*
    Walk the repository depth-first, invoking the callback once per resource.
    Only directories still to be visited are held in memory, each in a string
    of its exact length (AcquireString() would reserve MagickPathExtent bytes
    more per directory).
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  if (callback == (MagickBooleanType (*)(MagickCache *,MagickCacheResource *,const void *)) NULL)
    return(MagickFalse);
  tail=ConstantString((iri != (const char *) NULL) ? iri : "");
  length=strlen(tail);
  while ((length > 0) && (tail[length-1] == '/'))
    tail[--length]='\0';
  if ((*tail != '\0') && (IsValidMagickCacheIRI(tail,1) == MagickFalse))
    {
      tail=DestroyString(tail);
      errno=EINVAL;
      return(MagickFalse);
    }
  status=MagickTrue;
  terminated=MagickFalse;
  path=AcquireString(cache->path);
  if (*tail != '\0')
    {
      (void) ConcatenateString(&path,"/");
      (void) ConcatenateString(&path,tail);
    }
  tail=DestroyString(tail);
  head=AcquireResourceNode(path,(struct ResourceNode *) NULL);
  path=DestroyString(path);
  while (head != (struct ResourceNode *) NULL)
  {
    node=head;
    head=head->next;
    if (terminated != MagickFalse)
      {
        node=DestroyResourceNode(node);
        continue;
      }
    directory=opendir(node->path);
    if (directory == (DIR *) NULL)
      {
        if (is_root != MagickFalse)
          {
            error=errno;
            status=MagickFalse;
          }
        is_root=MagickFalse;
        node=DestroyResourceNode(node);
        continue;
      }
    is_root=MagickFalse;
    path=AcquireString(node->path);
    (void) ConcatenateString(&path,"/");
    length=strlen(path);
    while ((entry=readdir(directory)) != (struct dirent *) NULL)
    {
      MagickBooleanType
        is_sentinel;

      if ((strcmp(entry->d_name,".") == 0) || (strcmp(entry->d_name,"..") == 0))
        continue;
      is_sentinel=strcmp(entry->d_name,MagickCacheResourceSentinel) == 0 ?
        MagickTrue : MagickFalse;
#if defined(DT_DIR) && defined(DT_REG) && defined(DT_UNKNOWN)
      /*
        Most file systems report the entry type, which spares an lstat().
      */
      if ((entry->d_type != DT_UNKNOWN) && (entry->d_type != DT_DIR) &&
          ((entry->d_type != DT_REG) || (is_sentinel == MagickFalse)))
        continue;
      is_directory=entry->d_type == DT_DIR ? MagickTrue : MagickFalse;
      if (entry->d_type == DT_UNKNOWN)
#endif
        {
          path[length]='\0';
          (void) ConcatenateString(&path,entry->d_name);
          if (GetMagickCacheEntryAttributes(path,&attributes) == MagickFalse)
            continue;
          is_directory=S_ISDIR(attributes.st_mode) != 0 ? MagickTrue :
            MagickFalse;
          if ((is_directory == MagickFalse) &&
              ((S_ISREG(attributes.st_mode) == 0) ||
               (is_sentinel == MagickFalse)))
            continue;
        }
      if (is_directory != MagickFalse)
        {
          path[length]='\0';
          (void) ConcatenateString(&path,entry->d_name);
          head=AcquireResourceNode(path,head);
          continue;
        }
      {
        MagickCacheResource
          *resource;

        /*
          The directory holding the sentinel is the resource; its IRI is the
          directory path relative to the repository.
        */
        resource_iri=node->path+strlen(cache->path);
        while (*resource_iri == '/')
          resource_iri++;
        if (*resource_iri == '\0')
          continue;
        resource=AcquireMagickCacheResource(cache,resource_iri);
        if (GetMagickCacheResource(cache,resource) != MagickFalse)
          {
            resource->preloaded=cache;
            if (callback(cache,resource,context) == MagickFalse)
              {
                error=errno;
                terminated=MagickTrue;
                status=MagickFalse;
              }
          }
        resource=DestroyMagickCacheResource(resource);
        if (terminated != MagickFalse)
          break;
      }
    }
    path=DestroyString(path);
    (void) closedir(directory);
    node=DestroyResourceNode(node);
  }
  if (status == MagickFalse)
    errno=error;
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   P u t M a g i c k C a c h e R e s o u r c e                               %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  PutMagickCacheResource() puts an image, image sequence, video, or metadata
%  resource in the MagickCache identified by its IRI.  If the IRI already
%  exists, an exception is returned.
%
%  The format of the PutMagickCacheResource method is:
%
%      MagickBooleanType PutMagickCacheResource(MagickCache *cache,
%        const MagickCacheResource *resource)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
%    o blob: the blob.
%
*/

static StringInfo *SetMagickCacheResourceSentinel(
  const MagickCacheResource *resource)
{
  StringInfo
    *meta;

  unsigned char
    *p;

  unsigned int
    signature;

  /*
    Set the MagickCache resource sentinel.
  */
  meta=AcquireStringInfo(MagickPathExtent);
  p=GetStringInfoDatum(meta);
  signature=GetMagickCacheSignature(resource->nonce);
  (void) memcpy(p,&signature,sizeof(signature));
  p+=sizeof(signature);
  (void) memcpy(p,GetStringInfoDatum(resource->nonce),
    GetStringInfoLength(resource->nonce));
  p+=GetStringInfoLength(resource->nonce);
  (void) memcpy(p,&resource->ttl,sizeof(resource->ttl));
  p+=sizeof(resource->ttl);
  (void) memcpy(p,&resource->columns,sizeof(resource->columns));
  p+=sizeof(resource->columns);
  (void) memcpy(p,&resource->rows,sizeof(resource->rows));
  p+=sizeof(resource->rows);
  (void) memcpy(p,resource->id,MagickCacheDigestExtent);
  p+=MagickCacheDigestExtent;
  SetStringInfoLength(meta,(size_t) (p-GetStringInfoDatum(meta)));
  return(meta);
}

static MagickBooleanType PrepareMagickCacheResource(MagickCache *cache,
  MagickCacheResource *resource)
{
  char
    *path;

  struct stat
    attributes;

  /*
    Create the resource path as defined by the IRI and assign a resource ID.
  */
  resource->preloaded=(const MagickCache *) NULL;
  if (resource->iri == (char *) NULL)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"invalid resource IRI","`%s'","");
      return(MagickFalse);
    }
  if (resource->resource_type == WildResourceType)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot put a wildcard resource","`%s'",resource->iri);
      return(MagickFalse);
    }
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,MagickCacheResourceSentinel);
  if (GetMagickCacheEntryAttributes(path,&attributes) != MagickFalse)
    {
      /*
        Fail early, before any content is written.  This is an optimization:
        PublishMagickCacheResource() is what guarantees exclusivity.
      */
      path=DestroyString(path);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot overwrite resource","`%s'",resource->iri);
      errno=EEXIST;
      return(MagickFalse);
    }
  path=DestroyString(path);
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  if (MagickCreatePath(path) == MagickFalse)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"cannot put resource","`%s'",path);
      path=DestroyString(path);
      return(MagickFalse);
    }
  path=DestroyString(path);
  SetMagickCacheResourceID(cache,resource);
  if (strlen(resource->id) != MagickCacheDigestExtent)
    {
      PruneMagickCacheDirectories(cache,resource->iri);
      return(MagickFalse);
    }
  return(MagickTrue);
}

static MagickBooleanType PublishMagickCacheResource(MagickCache *cache,
  MagickCacheResource *resource)
{
  char
    *path;

  int
    error;

  MagickBooleanType
    status;

  StringInfo
    *meta;

  /*
    Export the MagickCache resource metadata.  The sentinel is created with
    O_EXCL so that of two concurrent puts to the same IRI exactly one wins;
    a check-then-write would let the second silently replace the first
    sentinel and orphan the first writer's content.
  */
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,MagickCacheResourceSentinel);
  meta=SetMagickCacheResourceSentinel(resource);
  status=WriteMagickCacheFileExclusive(path,GetStringInfoDatum(meta),
    GetStringInfoLength(meta));
  error=errno;
  meta=DestroyStringInfo(meta);
  path=DestroyString(path);
  if (status == MagickFalse)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,error == EEXIST ? "cannot overwrite resource" :
        "cannot put resource","`%s'",resource->iri);
      errno=error;
    }
  return(status);
}

MagickExport MagickBooleanType PutMagickCacheResource(MagickCache *cache,
  MagickCacheResource *resource)
{
  MagickBooleanType
    status;

  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  status=PrepareMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(MagickFalse);
  status=PublishMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    PruneMagickCacheDirectories(cache,resource->iri);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   P u t M a g i c k C a c h e R e s o u r c e B l o b                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  PutMagickCacheResourceBlob() puts a blob resource in the MagickCache
%  identified by its IRI.  If the IRI already exists, an exception is returned.
%
%  The format of the PutMagickCacheResourceBlob method is:
%
%      MagickBooleanType PutMagickCacheResourceBlob(MagickCache *cache,
%        MagickCacheResource *resource,const size_t extent,const void *blob)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
%    o extent: the length of the blob in bytes.
%
%    o blob: the blob.
%
*/

static void RollbackMagickCacheResource(const MagickCache *cache,
  const MagickCacheResource *resource)
{
  char
    *path;

  /*
    Undo a put that was not published: remove this put's content, whose name
    is unique to it, and any now empty directories.  The sentinel is never
    touched: if one exists, it belongs to a concurrent put that won.
  */
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  (void) remove_utf8(path);
  (void) ConcatenateString(&path,".cache");
  (void) remove_utf8(path);
  path=DestroyString(path);
  PruneMagickCacheDirectories(cache,resource->iri);
}

MagickExport MagickBooleanType PutMagickCacheResourceBlob(MagickCache *cache,
  MagickCacheResource *resource,const size_t extent,const void *blob)
{
  char
    *path;

  MagickBooleanType
    status;

  /*
    Puts a blob resource in the MagickCache identified by its IRI.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if ((blob == (const void *) NULL) && (extent != 0))
    return(MagickFalse);
  status=PrepareMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(MagickFalse);
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  status=BlobToFile(path,blob,extent,resource->exception);
  path=DestroyString(path);
  /*
    Publish only once the content is complete: a reader never sees a partial
    resource, and an interrupted put does not block the IRI.
  */
  if (status != MagickFalse)
    status=PublishMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    RollbackMagickCacheResource(cache,resource);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   P u t M a g i c k C a c h e R e s o u r c e I m a g e                     %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  PutMagickCacheResourceImage() puts an image resource in the MagickCache
%  identified by its IRI.  If the IRI already exists, an exception is returned.
%
%  The format of the PutMagickCacheResourceImage method is:
%
%      MagickBooleanType PutMagickCacheResourceImage(MagickCache *cache,
%        const MagickCacheResource *resource,const Image *image)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
%    o image: the image.
%
*/
MagickExport MagickBooleanType PutMagickCacheResourceImage(MagickCache *cache,
  MagickCacheResource *resource,const Image *image)
{
  char
    *path;

  Image
    *images;

  ImageInfo
    *image_info;

  MagickBooleanType
    status;

  /*
    Puts an image resource in the MagickCache identified by its IRI.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if (image == (const Image *) NULL)
    return(MagickFalse);
  if ((resource->resource_type == BlobResourceType) ||
      (resource->resource_type == MetaResourceType))
    {
      /*
        Such a resource could never be read back as an image.
      */
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"resource is not an image","`%s'",resource->iri);
      return(MagickFalse);
    }
  resource->columns=image->columns;
  resource->rows=image->rows;
  status=PrepareMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(status);
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  if (strlen(path) > (MagickPathExtent-11))  /* "mpc:" + path + ".cache" */
    {
      path=DestroyString(path);
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"resource path too long","`%s'",resource->iri);
      RollbackMagickCacheResource(cache,resource);
      errno=ENAMETOOLONG;
      return(MagickFalse);
    }
  image_info=AcquireImageInfo();
  images=CloneImageList(image,resource->exception);
  if (images == (Image *) NULL)
    {
      path=DestroyString(path);
      image_info=DestroyImageInfo(image_info);
      RollbackMagickCacheResource(cache,resource);
      return(MagickFalse);
    }
  (void) FormatLocaleString(images->filename,MagickPathExtent,"mpc:%s",path);
  path=DestroyString(path);
  status=WriteImages(image_info,images,images->filename,resource->exception);
  images=DestroyImageList(images);
  image_info=DestroyImageInfo(image_info);
  /*
    Publish only once the content is complete: a reader never sees a partial
    resource, and an interrupted put does not block the IRI.
  */
  if (status != MagickFalse)
    status=PublishMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    RollbackMagickCacheResource(cache,resource);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   P u t M a g i c k C a c h e R e s o u r c e M e t a                       %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  PutMagickCacheResourceMeta() puts metadata in the MagickCache identified by
%  its IRI.  If the IRI already exists, an exception is returned.
%
%  The format of the PutMagickCacheResourceMeta method is:
%
%      MagickBooleanType PutMagickCacheResourceMeta(MagickCache *cache,
%        const MagickCacheResource *resource,const char *properties)
%
%  A description of each parameter follows:
%
%    o cache: the cache repository.
%
%    o resource: the resource.
%
%    o properties: the properties.
%
*/
MagickExport MagickBooleanType PutMagickCacheResourceMeta(MagickCache *cache,
  MagickCacheResource *resource,const char *properties)
{
  char
    *path;

  MagickBooleanType
    status;

  /*
    Puts resource meta in the MagickCache identified by its IRI.
  */
  assert(cache != (MagickCache *) NULL);
  assert(cache->signature == MagickCacheSignature);
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  if (properties == (const char *) NULL)
    return(MagickFalse);
  status=PrepareMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    return(MagickFalse);
  path=AcquireString(cache->path);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->iri);
  (void) ConcatenateString(&path,"/");
  (void) ConcatenateString(&path,resource->id);
  status=BlobToFile(path,properties,strlen(properties)+1,resource->exception);
  path=DestroyString(path);
  /*
    Publish only once the content is complete: a reader never sees a partial
    resource, and an interrupted put does not block the IRI.
  */
  if (status != MagickFalse)
    status=PublishMagickCacheResource(cache,resource);
  if (status == MagickFalse)
    RollbackMagickCacheResource(cache,resource);
  return(status);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t M a g i c k C a c h e R e s o u r c e I R I                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetMagickCacheResourceIRI() associates an IRI with a resource.
%
%  The format of the SetMagickCacheResourceIRI method is:
%
%      MagickBooleanType SetMagickCacheResourceIRI(MagickCache *cache,
%        MagickCacheResource *resource,const char *iri)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
%    o iri: the IRI.
%
*/
MagickExport MagickBooleanType SetMagickCacheResourceIRI(MagickCache *cache,
  MagickCacheResource *resource,const char *iri)
{
  char
    *canonical_iri,
    *project,
    *type;

  const char
    *p,
    *q;

  MagickCacheResourceType
    resource_type;

  /*
    Parse the IRI into its components: project / type / resource-path.  The
    IRI becomes part of a filesystem path, so it is validated first and the
    resource is left unchanged if validation fails.
  */
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  (void) cache;
  if (IsValidMagickCacheIRI(iri,2) == MagickFalse)
    {
      (void) ThrowMagickException(resource->exception,GetMagickModule(),
        CacheError,"invalid resource IRI","`%s'",iri != (const char *) NULL ?
        iri : "");
      return(MagickFalse);
    }
  /*
    The IRI is hashed into the resource ID, so "a/blob/b/" and "a/blob/b" must
    be the same resource: drop the trailing slash.
  */
  canonical_iri=ConstantString(iri);
  if (canonical_iri[strlen(canonical_iri)-1] == '/')
    canonical_iri[strlen(canonical_iri)-1]='\0';
  p=canonical_iri;
  q=strchr(p,'/');
  /*
    Size the project buffer from the IRI itself: AcquireString("") holds only
    MagickPathExtent bytes, so copying a longer first component overflowed it.
  */
  project=ConstantString(p);
  project[q-p]='\0';
  p=q+1;
  q=strchr(p,'/');
  type=ConstantString(p);
  if (q != (const char *) NULL)
    type[q-p]='\0';
  if (LocaleCompare(type,"*") == 0)
    resource_type=WildResourceType;
  else
    if (LocaleCompare(type,"blob") == 0)
      resource_type=BlobResourceType;
    else
      if (LocaleCompare(type,"image") == 0)
        resource_type=ImageResourceType;
      else
        if (LocaleCompare(type,"meta") == 0)
          resource_type=MetaResourceType;
        else
          {
            (void) ThrowMagickException(resource->exception,GetMagickModule(),
              CacheError,"unknown resource type","`%s'",type);
            project=DestroyString(project);
            type=DestroyString(type);
            canonical_iri=DestroyString(canonical_iri);
            return(MagickFalse);
          }
  resource->preloaded=(const MagickCache *) NULL;
  if (resource->iri != (char *) NULL)
    resource->iri=DestroyString(resource->iri);
  resource->iri=canonical_iri;
  if (resource->project != (char *) NULL)
    resource->project=DestroyString(resource->project);
  resource->project=project;
  if (resource->type != (char *) NULL)
    resource->type=DestroyString(resource->type);
  resource->type=type;
  if (resource->id != (char *) NULL)
    resource->id=DestroyString(resource->id);
  resource->id=ConstantString("");
  resource->resource_type=resource_type;
  return(MagickTrue);
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t M a g i c k C a c h e R e s o u r c e T T L                         %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetMagickCacheResourceTTL() associates the time to live with a resource in
%  the cache respository.
%
%  The format of the SetMagickCacheResourceTTL method is:
%
%      void SetMagickCacheResourceTTL(MagickCacheResource *resource,
%        const time_t ttl)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
%    o ttl: the time to live.
%
*/
MagickExport void SetMagickCacheResourceTTL(MagickCacheResource *resource,
  const time_t ttl)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  resource->preloaded=(const MagickCache *) NULL;
  resource->ttl=ttl;
}

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%   S e t M a g i c k C a c h e R e s o u r c e V e r s i o n                 %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  SetMagickCacheResourceVersion() associates the API version with a resource.
%
%  The format of the SetMagickCacheResourceVersion method is:
%
%      MagickBooleanType SetMagickCacheResourceVersion(
%        MagickCacheResource *resource,const size_t version)
%
%  A description of each parameter follows:
%
%    o resource: the resource.
%
%    o version: the version.
%
*/
MagickExport MagickBooleanType SetMagickCacheResourceVersion(
  MagickCacheResource *resource,const size_t version)
{
  assert(resource != (MagickCacheResource *) NULL);
  assert(resource->signature == MagickCacheSignature);
  resource->version=version;
  return(MagickTrue);
}
