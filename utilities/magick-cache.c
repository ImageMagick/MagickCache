/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%                 M   M   AAA    GGGG  IIIII   CCCC  K   K                    %
%                 MM MM  A   A  G        I    C      K  K                     %
%                 M M M  AAAAA  G GGG    I    C      KKK                      %
%                 M   M  A   A  G   G    I    C      K  K                     %
%                 M   M  A   A   GGGG  IIIII   CCCC  K   K                    %
%                                                                             %
%                      CCCC   AAA    CCCC  H   H  EEEEE                       %
%                     C      A   A  C      H   H  E                           %
%                     C      AAAAA  C      HHHHH  EEE                         %
%                     C      A   A  C      H   H  E                           %
%                      CCCC  A   A   CCCC  H   H  EEEEE                       %
%                                                                             %
%                 CLI Interface to the MagickCache Repository                 %
%                                                                             %
%                             Software Design                                 %
%                                 Cristy                                      %
%                               March 2021                                    %
%                                                                             %
%                                                                             %
%  Copyright 1999 ImageMagick Studio LLC, a non-profit organization dedicated %
%  to making software imaging solutions freely available.                     %
%                                                                             %
%  You may not use this file except in compliance with the License.  You may  %
%  obtain a copy of the License at                                            %
%                                                                             %
%    https://imagemagick.org/license                                          %
%                                                                             %
%  Unless required by applicable law or agreed to in writing, software        %
%  distributed under the License is distributed on an "AS IS" BASIS,          %
%  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.   %
%  See the License for the specific language governing permissions and        %
%  limitations under the License.                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%  The MagickCache provides secure methods and tools to cache images, image
%  sequences, video, audio or metadata in a local folder. Any content is
%  memory-mapped for efficient retrieval.  Additional efficiencies are possible
%  by retrieving a portion of an image.  Content can persist or you can assign
%  a time-to-live (TTL) to automatically expire content when the TTL is
%  exceeded. MagickCache supports virtually unlimited content upwards of
%  billions of images making it suitable as a web image service.
%
*/

#include <MagickCore/studio.h>
#include "MagickCache/MagickCache.h"

/*
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%                                                                             %
%                                                                             %
%                                                                             %
%  M a i n                                                                    %
%                                                                             %
%                                                                             %
%                                                                             %
%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%%
%
%
*/

static MagickBooleanType DeleteResources(MagickCache *cache,
  MagickCacheResource *resource,const void *context)
{
  MagickBooleanType
    status;

  ssize_t
    *count = (ssize_t *) context;

  status=DeleteMagickCacheResource(cache,resource);
  if (status != MagickFalse)
    (*count)++;
  return(status);
}

static MagickBooleanType ExpireResources(MagickCache *cache,
  MagickCacheResource *resource,const void *context)
{
  MagickBooleanType
    status;

  ssize_t
    *count = (ssize_t *) context;

  status=IsMagickCacheResourceExpired(cache,resource);
  if (status != MagickFalse)
    {
      status=DeleteMagickCacheResource(cache,resource);
      if (status != MagickFalse)
        (*count)++;
      return(status);
    }
  return(MagickTrue);
}

static MagickBooleanType IdentifyResources(MagickCache *cache,
  MagickCacheResource *resource,const void *context)
{
  MagickBooleanType
    status;

  ssize_t
    *count = (ssize_t *) context;

  status=IdentifyMagickCacheResource(cache,resource,stdout);
  if (status != MagickFalse)
    (*count)++;
  return(status);
}

static void MagickCacheUsage(char **argv,const int exit_status)
{
  (void) fprintf(stdout,"Version: %s\n",GetMagickCacheVersion((size_t *) NULL));
  (void) fprintf(stdout,"Copyright: %s\n\n",GetMagickCacheCopyright());
  (void) fprintf(stdout,"Usage: %s [-passkey filename] create path\n",*argv);
  (void) fprintf(stdout,"Usage: %s [-passkey filename] "
    "[delete | expire | identify] path iri\n",*argv);
  (void) fprintf(stdout,"Usage: %s [-passkey filename] [-passphrase filename]"
    " [-extract geometry] [-ttl seconds] get path iri filename\n",*argv);
  (void) fprintf(stdout,"Usage: %s [-passkey filename] [-passphrase filename]"
    " [-ttl seconds] put path iri filename\n",*argv);
  exit(exit_status);
}

static MagickBooleanType MagickCacheCLI(int argc,char **argv,
  ExceptionInfo *exception)
{
#define MagickCacheExit(exception) \
do \
{ \
  CatchException(exception); \
  if (passphrase != (StringInfo *) NULL) \
    passphrase=DestroyStringInfo(passphrase); \
  if (passkey != (StringInfo *) NULL) \
    passkey=DestroyStringInfo(passkey); \
  if (resource != (MagickCacheResource *) NULL) \
    resource=DestroyMagickCacheResource(resource); \
  if (cache != (MagickCache *) NULL) \
    cache=DestroyMagickCache(cache); \
  if (message != (char *) NULL) \
    message=DestroyString(message); \
  return(MagickFalse); \
} while (0)
#define ReportMagickCacheException(cache) \
do \
{ \
  description=GetMagickCacheException(cache,&severity); \
  if (description != (char *) NULL) \
    { \
      (void) FormatLocaleFile(stderr,"%s %s %lu %s\n",GetMagickModule(), \
        description); \
      description=(char *) DestroyString(description); \
    } \
} while (0)
#define ThrowMagickCacheException(cache) \
do \
{ \
  ReportMagickCacheException(cache); \
  MagickCacheExit(exception); \
} while (0)
#define ThrowMagickCacheResourceException(cache,resource) \
do \
{ \
  ReportMagickCacheException(cache); \
  if ((resource) != (MagickCacheResource *) NULL) \
    { \
      description=GetMagickCacheResourceException(resource,&severity); \
      if (description != (char *) NULL) \
        { \
          (void) FormatLocaleFile(stderr,"%s %s %lu %s\n",GetMagickModule(), \
            description); \
          description=(char *) DestroyString(description); \
        } \
    } \
  MagickCacheExit(exception); \
} while (0)

  char
    *description = (char *) NULL,
    *extract = (char *) NULL,
    *filename = (char *) "not defined",
    *function,
    *iri,
    *message = (char *) NULL,
    *path;

  const char
    *meta;

  const Image
    *image;

  ExceptionType
    severity = UndefinedException;

  ImageInfo
    *image_info;

  int
    i = 1;

  MagickBooleanType
    status;

  MagickCache
    *cache = (MagickCache *) NULL;

  MagickCacheResource
    *resource = (MagickCacheResource *) NULL;

  MagickCacheResourceType
    type;

  size_t
    extent;

  StringInfo
    *passkey = (StringInfo *) NULL,
    *passphrase = (StringInfo *) NULL;

  time_t
    ttl = 0;

  if (argc < 2)
    MagickCacheUsage(argv,0);
  if ((argc == 2) && ((LocaleCompare(argv[1],"-help") == 0) ||
      (LocaleCompare(argv[1],"--help") == 0)))
    MagickCacheUsage(argv,0);
  for ( ; i < (argc-1); i++)
  {
    if (*argv[i] != '-')
      break;
    /*
      Every option takes a value, and the function and path must still follow.
    */
    if ((i+4) > argc)
      MagickCacheUsage(argv,1);
    if (LocaleCompare(argv[i],"-passkey") == 0)
      {
        /*
          Protect your cache repository and its resources with a passkey.
        */
        if (passkey != (StringInfo *) NULL)
          passkey=DestroyStringInfo(passkey);
        passkey=FileToStringInfo(argv[++i],~0UL,exception);
        if (passkey == (StringInfo *) NULL)
          {
            message=GetExceptionMessage(errno);
            (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
              "unable to read passkey","`%s': %s",argv[i],message);
            MagickCacheExit(exception);
          }
      }
    else
      if (LocaleCompare(argv[i],"-passphrase") == 0)
        {
          /*
            Protect your image by scrambling its content.
          */
          if (passphrase != (StringInfo *) NULL)
            passphrase=DestroyStringInfo(passphrase);
          passphrase=FileToStringInfo(argv[++i],~0UL,exception);
          if (passphrase == (StringInfo *) NULL)
            {
              message=GetExceptionMessage(errno);
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unable to read passphrase","`%s': %s",argv[i],
                message);
              MagickCacheExit(exception);
            }
        }
      else
        if (LocaleCompare(argv[i],"-ttl") == 0)
          {
            char
              *q;

            MagickBooleanType
              valid;

            /*
              Time to live, absolute or relative, e.g. 1440, 2 hours, 3 days.
            */
            ttl=(time_t) InterpretLocaleValue(argv[++i],&q);
            valid=((q != argv[i]) && (ttl >= 0)) ? MagickTrue : MagickFalse;
            if (valid != MagickFalse)
              {
                while (isspace((int) ((unsigned char) *q)) != 0)
                  q++;
                if (*q == '\0')
                  ttl*=1;
                else
                  if (LocaleNCompare(q,"second",6) == 0)
                    ttl*=1;
                  else
                    if (LocaleNCompare(q,"minute",6) == 0)
                      ttl*=60;
                    else
                      if (LocaleNCompare(q,"hour",4) == 0)
                        ttl*=3600;
                      else
                        if (LocaleNCompare(q,"day",3) == 0)
                          ttl*=86400;
                        else
                          if (LocaleNCompare(q,"week",4) == 0)
                            ttl*=604800;
                          else
                            if (LocaleNCompare(q,"month",5) == 0)
                              ttl*=2628000;
                            else
                              if (LocaleNCompare(q,"year",4) == 0)
                                ttl*=31536000;
                              else
                                valid=MagickFalse;
              }
            if (valid == MagickFalse)
              {
                (void) ThrowMagickException(exception,GetMagickModule(),
                  OptionError,"invalid time-to-live","`%s'",argv[i]);
                MagickCacheExit(exception);
              }
          }
        else
          if (LocaleCompare(argv[i],"-extract") == 0)
            extract=argv[++i];
          else
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unrecognized option","`%s'",argv[i]);
              MagickCacheExit(exception);
            }
  }
  if (i >= (argc-1))
    MagickCacheUsage(argv,1);
  function=argv[i];
  path=argv[++i];
  if ((LocaleCompare(function,"create") != 0) &&
      (LocaleCompare(function,"delete") != 0) &&
      (LocaleCompare(function,"expire") != 0) &&
      (LocaleCompare(function,"identify") != 0) &&
      (LocaleCompare(function,"get") != 0) &&
      (LocaleCompare(function,"put") != 0))
    {
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
        "unrecognized magick cache function","`%s'",function);
      MagickCacheExit(exception);
    }
  if (LocaleCompare(function,"create") == 0)
    {
      /*
        Create a new cache repository.
      */
      status=CreateMagickCache(path,passkey);
      if (status == MagickFalse)
        {
          message=GetExceptionMessage(errno);
          (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
            "unable to create magick cache","`%s': %s",path,message);
          MagickCacheExit(exception);
        }
      if (passphrase != (StringInfo *) NULL)
        passphrase=DestroyStringInfo(passphrase);
      if (passkey != (StringInfo *) NULL)
        passkey=DestroyStringInfo(passkey);
      return(MagickTrue);
    }
  cache=AcquireMagickCache(path,passkey);
  if (cache == (MagickCache *) NULL)
    {
      message=GetExceptionMessage(errno);
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
        "unable to open magick cache","`%s': %s",path,message);
      MagickCacheExit(exception);
    }
  if (i == (argc-1))
    MagickCacheUsage(argv,1);
  iri=argv[++i];
  resource=AcquireMagickCacheResource(cache,iri);
  if (resource == (MagickCacheResource *) NULL)
    {
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
        "unable to acquire resource","`%s'",iri);
      ThrowMagickCacheException(cache);
    }
  SetMagickCacheResourceTTL(resource,ttl);
  type=GetMagickCacheResourceType(resource);
  if ((LocaleCompare(function,"delete") != 0) &&
      (LocaleCompare(function,"expire") != 0) &&
      (LocaleCompare(function,"identify") != 0))
    {
      if (type == UndefinedResourceType)
        {
          (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
            "unrecognized resource type","`%s'",iri);
          ThrowMagickCacheResourceException(cache,resource);
        }
      if (i == (argc-1))
        MagickCacheUsage(argv,1);
      filename=argv[++i];
    }
  if (i != (argc-1))
    MagickCacheUsage(argv,1);
  status=MagickTrue;
  switch (*function)
  {
    case 'd':
    {
      if (LocaleCompare(function,"delete") == 0)
        {
          /*
            Delete one or more resources in the cache repository.
          */
          ssize_t count = 0;
          status=IterateMagickCacheResources(cache,iri,&count,DeleteResources);
          (void) fprintf(stderr,"deleted %g resources\n",(double) count);
          if (status == MagickFalse)
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unable to delete resources","`%s'",iri);
              ThrowMagickCacheResourceException(cache,resource);
            }
          break;
        }
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
        "unrecognized magick cache function","`%s'",function);
      ThrowMagickCacheResourceException(cache,resource);
    }
    case 'e':
    {
      if (LocaleCompare(function,"expire") == 0)
        {
          /*
            Expire one or more resources in the cache repository.
          */
          ssize_t count = 0;
          status=IterateMagickCacheResources(cache,iri,&count,ExpireResources);
          (void) fprintf(stderr,"expired %g resources\n",(double) count);
          if (status == MagickFalse)
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unable to expire resources","`%s'",iri);
              ThrowMagickCacheResourceException(cache,resource);
            }
          break;
        }
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
        "unrecognized magick cache function","`%s'",function);
      ThrowMagickCacheResourceException(cache,resource);
    }
    case 'g':
    {
      if (LocaleCompare(function,"get") == 0)
        {
          /*
            Get a resource from the cache repository.
          */
          switch (type)
          {
            case BlobResourceType:
            {
              void *blob = GetMagickCacheResourceBlob(cache,resource);
              if (blob == (void *) NULL)
                {
                  status=MagickFalse;
                  break;
                }
              status=BlobToFile(filename,blob,GetMagickCacheResourceExtent(
                resource),exception);
              break;
            }
            case ImageResourceType:
            {
              Image
                *write_image;

              image=GetMagickCacheResourceImage(cache,resource,extract);
              if (image == (Image *) NULL)
                {
                  status=MagickFalse;
                  break;
                }
              write_image=CloneImageList(image,exception);
              if (write_image == (Image *) NULL)
                {
                  status=MagickFalse;
                  break;
                }
              if (passphrase != (StringInfo *) NULL)
                status=PasskeyDecipherImage(write_image,passphrase,exception);
              if (status != MagickFalse)
                {
                  image_info=AcquireImageInfo();
                  status=WriteImages(image_info,write_image,filename,
                    exception);
                  image_info=DestroyImageInfo(image_info);
                }
              write_image=DestroyImageList(write_image);
              break;
            }
            case MetaResourceType:
            {
              meta=GetMagickCacheResourceMeta(cache,resource);
              if (meta == (const char *) NULL)
                {
                  status=MagickFalse;
                  break;
                }
              status=BlobToFile(filename,meta,strlen(meta),exception);
              break;
            }
            default:
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unrecognized IRI type","`%s'",iri);
              status=MagickFalse;
              break;
            }
          }
          if (status == MagickFalse)
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unable to get resource","`%s'",filename);
              ThrowMagickCacheResourceException(cache,resource);
            }
          break;
        }
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
        "unrecognized magick cache function","`%s'",function);
      MagickCacheExit(exception);
    }
    case 'i':
    {
      if (LocaleCompare(function,"identify") == 0)
        {
          /*
            Identify one or more resources in the cache repository.
          */
          const char
            *kinds[3] = { "/image/", "/blob/", "/meta/" };

          int
            k;

          ssize_t
            count = 0;

          if (type != WildResourceType)
            status=IterateMagickCacheResources(cache,iri,&count,
              IdentifyResources);
          else
            for (k=0; k < 3; k++)
            {
              MagickCacheResource
                *kind_resource;

              char
                *clone_iri;

              clone_iri=AcquireString(iri);
              (void) SubstituteString(&clone_iri,"/*/",kinds[k]);
              kind_resource=AcquireMagickCacheResource(cache,clone_iri);
              if (kind_resource != (MagickCacheResource *) NULL)
                {
                  if (IterateMagickCacheResources(cache,clone_iri,&count,
                        IdentifyResources) == MagickFalse)
                    status=MagickFalse;
                  kind_resource=DestroyMagickCacheResource(kind_resource);
                }
              clone_iri=DestroyString(clone_iri);
            }
          (void) fprintf(stderr,"identified %g resources\n",(double) count);
          if (status == MagickFalse)
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unable to identify resources","`%s'",iri);
              ThrowMagickCacheResourceException(cache,resource);
            }
          break;
        }
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
        "unrecognized magick cache function","`%s'",function);
      MagickCacheExit(exception);
    }
    case 'p':
    {
      if (LocaleCompare(function,"put") == 0)
        {
          /*
            Put a resource in the cache repository.
          */
          switch (type)
          {
            case BlobResourceType:
            {
              void *blob = FileToBlob(filename,~0UL,&extent,exception);
              if (blob == (void *) NULL)
                {
                  status=MagickFalse;
                  break;
                }
              status=PutMagickCacheResourceBlob(cache,resource,extent,blob);
              blob=RelinquishMagickMemory(blob);
              break;
            }
            case ImageResourceType:
            {
              Image
                *resource_image;

              image_info=AcquireImageInfo();
              (void) CopyMagickString(image_info->filename,filename,
                MagickPathExtent);
              resource_image=ReadImage(image_info,exception);
              image_info=DestroyImageInfo(image_info);
              if (resource_image == (Image *) NULL)
                {
                  status=MagickFalse;
                  break;
                }
              if (passphrase != (StringInfo *) NULL)
                status=PasskeyEncipherImage(resource_image,passphrase,
                  exception);
              if (status != MagickFalse)
                status=PutMagickCacheResourceImage(cache,resource,
                  resource_image);
              resource_image=DestroyImageList(resource_image);
              break;
            }
            case MetaResourceType:
            {
              char
                *meta_blob;

              meta_blob=(char *) FileToBlob(filename,~0UL,&extent,exception);
              if (meta_blob == (char *) NULL)
                {
                  status=MagickFalse;
                  break;
                }
              status=PutMagickCacheResourceMeta(cache,resource,meta_blob);
              meta_blob=(char *) RelinquishMagickMemory(meta_blob);
              break;
            }
            default:
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unrecognized IRI type","`%s'",iri);
              status=MagickFalse;
              break;
            }
          }
          if (status == MagickFalse)
            {
              (void) ThrowMagickException(exception,GetMagickModule(),
                OptionError,"unable to put resource","`%s'",filename);
              ThrowMagickCacheResourceException(cache,resource);
            }
          break;
        }
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
         "unrecognized magick cache function","`%s'",function);
      MagickCacheExit(exception);
    }
    default:
    {
      (void) ThrowMagickException(exception,GetMagickModule(),OptionError,
         "unrecognized magick cache function","`%s'",function);
      MagickCacheExit(exception);
    }
  }
  CatchException(exception);
  if (passphrase != (StringInfo *) NULL)
    passphrase=DestroyStringInfo(passphrase);
  if (passkey != (StringInfo *) NULL)
    passkey=DestroyStringInfo(passkey);
  resource=DestroyMagickCacheResource(resource);
  cache=DestroyMagickCache(cache);
  return(status);
}

static int MagickCacheMain(int argc,char **argv)
{
  ExceptionInfo
    *exception;

  MagickBooleanType
    status;

  MagickCoreGenesis(*argv,MagickTrue);
  exception=AcquireExceptionInfo();
  status=MagickCacheCLI(argc,argv,exception);
  exception=DestroyExceptionInfo(exception);
  MagickCoreTerminus();
  return(status != MagickFalse ? 0 : 1);
}

#if !defined(MAGICKCORE_WINDOWS_SUPPORT) || defined(__CYGWIN__) || defined(__MINGW32__)
int main(int argc,char **argv)
{
  return(MagickCacheMain(argc,argv));
}
#else
int wmain(int argc,wchar_t *argv[])
{
  char
    **utf8;

  int
    status;

  int
    i;

  utf8=NTArgvToUTF8(argc,argv);
  if (utf8 == (char **) NULL)
    return(1);
  status=MagickCacheMain(argc,utf8);
  for (i=0; i < argc; i++)
    utf8[i]=DestroyString(utf8[i]);
  utf8=(char **) RelinquishMagickMemory(utf8);
  return(status);
}
#endif
