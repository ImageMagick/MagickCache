#  Copyright (C) 1999 ImageMagick Studio LLC, a non-profit organization
#  dedicated to making software imaging solutions freely available.
#
#  You may not use this file except in compliance with the License.  You may
#  obtain a copy of the License at
#
#    https://imagemagick.org/script/license.php
#
#  Unless required by applicable law or agreed to in writing, software
#  distributed under the License is distributed on an "AS IS" BASIS,
#  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
#  See the License for the specific language governing permissions and
#  limitations under the License.
#
AC_PREREQ([2.69])

# ==============================================================================
# Initialize Automake
# ==============================================================================
m4_include([m4/version.m4])
m4_define([magickcache_base_version],
          [magickcache_major_version.magickcache_minor_version.magickcache_micro_version])
m4_define([magickcache_version],
          [magickcache_base_version-magickcache_patchlevel_version])
m4_define([magickcache_lib_version_number],
          [magickcache_major_version,magickcache_minor_version,magickcache_micro_version,magickcache_patchlevel_version])
# These run when autoconf runs (not when configure runs).  Outside a git
# checkout (e.g. an unpacked tarball) fall back to the date of version.m4, and
# to today's date where "date -r FILE" is unsupported (BSD/macOS).  Errors are
# silenced so autoreconf does not print git noise.
m4_define([magickcache_git_revision],
          m4_esyscmd_s([
            h= d=
            if test -e .git; then
              h=$(git rev-parse --short HEAD 2>/dev/null)
              d=$(git log -1 --format=%cd --date=format:%Y%m%d 2>/dev/null)
            fi
            test -n "$d" || d=$(date -u -r ./m4/version.m4 +%Y%m%d 2>/dev/null || date -u +%Y%m%d)
            printf %s "${h:+$h:}$d"
          ]))
m4_define([magickcache_release_date],
          m4_esyscmd_s([
            d=
            if test -e .git; then
              d=$(git log -1 --format=%cd --date=format:%Y-%m-%d 2>/dev/null)
            fi
            test -n "$d" || d=$(date -u -r ./m4/version.m4 +%Y-%m-%d 2>/dev/null || date -u +%Y-%m-%d)
            printf %s "$d"
          ]))

AC_INIT([magickcache_name],[magickcache_version],[magickcache_bugreport],[magickcache_tarname],[magickcache_url])

AC_CONFIG_SRCDIR([utilities/magick-cache.c])
AC_CONFIG_HEADERS([config.h])
AC_CONFIG_MACRO_DIR([m4])
AM_INIT_AUTOMAKE([foreign no-define color-tests parallel-tests -Wall -Wno-portability subdir-objects dist-bzip2 dist-lzip dist-xz dist-zip tar-ustar])

# Fail at autoreconf time, with a clear message, if pkg.m4 is not installed
# (otherwise PKG_CHECK_MODULES is left unexpanded and configure breaks later).
m4_pattern_forbid([^PKG_])
PKG_PROG_PKG_CONFIG

# Substitute versioning
AC_SUBST([MAGICKCACHE_MAJOR_VERSION],[magickcache_major_version])
AC_SUBST([MAGICKCACHE_MINOR_VERSION],[magickcache_minor_version])
AC_SUBST([MAGICKCACHE_MICRO_VERSION],[magickcache_micro_version])
AC_SUBST([MAGICKCACHE_PATCHLEVEL_VERSION],[magickcache_patchlevel_version])
AC_SUBST([MAGICKCACHE_VERSION],[magickcache_version])
AC_SUBST([MAGICKCACHE_GIT_REVISION],[magickcache_git_revision])

# Substitute library versioning
AC_SUBST([MAGICKCACHE_LIBRARY_CURRENT],[magickcache_library_current])dnl
AC_SUBST([MAGICKCACHE_LIBRARY_REVISION],[magickcache_library_revision])dnl
AC_SUBST([MAGICKCACHE_LIBRARY_AGE],[magickcache_library_age])dnl
AC_SUBST([MAGICKCACHE_LIBRARY_CURRENT_MIN],
         [`expr $MAGICKCACHE_LIBRARY_CURRENT - $MAGICKCACHE_LIBRARY_AGE`])
AC_SUBST([MAGICKCACHE_LIBRARY_VERSION_INFO],
         [$MAGICKCACHE_LIBRARY_CURRENT:$MAGICKCACHE_LIBRARY_REVISION:$MAGICKCACHE_LIBRARY_AGE])

AC_SUBST([PACKAGE_BASE_VERSION],[magickcache_base_version])
AC_SUBST([PACKAGE_PATCHLEVEL_VERSION],[magickcache_patchlevel_version])
AC_SUBST([PACKAGE_VERSION_ADDENDUM],[-magickcache_patchlevel_version])
AC_SUBST([PACKAGE_LIB_VERSION],[magickcache_lib_version])
AC_SUBST([PACKAGE_LIB_VERSION_NUMBER],[magickcache_lib_version_number])
AC_SUBST([PACKAGE_RELEASE_DATE],[magickcache_release_date])

# Versioning of library: 0xCCAARR built from the libtool current, age and
# revision numbers (each zero-padded to two decimal digits).
MAGICKCACHE_LIB_VERSION="0x"
if test ${MAGICKCACHE_LIBRARY_CURRENT} -lt 10 ; then
  MAGICKCACHE_LIB_VERSION=${MAGICKCACHE_LIB_VERSION}0
fi
MAGICKCACHE_LIB_VERSION=${MAGICKCACHE_LIB_VERSION}${MAGICKCACHE_LIBRARY_CURRENT}
if test ${MAGICKCACHE_LIBRARY_AGE} -lt 10 ; then
  MAGICKCACHE_LIB_VERSION=${MAGICKCACHE_LIB_VERSION}0
fi
MAGICKCACHE_LIB_VERSION=${MAGICKCACHE_LIB_VERSION}${MAGICKCACHE_LIBRARY_AGE}
if test ${MAGICKCACHE_LIBRARY_REVISION} -lt 10 ; then
  MAGICKCACHE_LIB_VERSION=${MAGICKCACHE_LIB_VERSION}0
fi
MAGICKCACHE_LIB_VERSION=${MAGICKCACHE_LIB_VERSION}${MAGICKCACHE_LIBRARY_REVISION}
AC_SUBST([MAGICKCACHE_LIB_VERSION])

# Definition used to define MagickCacheLibVersionText in version.h
MAGICKCACHE_LIB_VERSION_TEXT="${PACKAGE_BASE_VERSION}"
AC_SUBST([MAGICKCACHE_LIB_VERSION_TEXT])

# Definition used to define MagickCacheLibVersionNumber in version.h (the
# libtool interface numbers, following the ImageMagick convention)
MAGICKCACHE_LIB_VERSION_NUMBER="${MAGICKCACHE_LIBRARY_CURRENT},${MAGICKCACHE_LIBRARY_AGE},${MAGICKCACHE_LIBRARY_REVISION}"
AC_SUBST([MAGICKCACHE_LIB_VERSION_NUMBER])

# Extra preprocessor flags for MagickCache.pc (none by default)
MAGICKCACHE_PCFLAGS=""

# Checks for programs. These may set default variables, such as CFLAGS
AC_PROG_CC
AC_PROG_CPP
AM_PROG_CC_C_O
AC_PROG_INSTALL

# Use the C language and compiler for the following checks
AC_LANG([C])

# Checks for libraries.  MagickCache cannot be built without MagickCore.
PKG_CHECK_MODULES([MAGICKCORE], [MagickCore >= 7.1.0],
  [have_libMagickCore=yes],
  [AC_MSG_ERROR([MagickCore >= 7.1.0 is required: $MAGICKCORE_PKG_ERRORS
Install the ImageMagick 7 development package, or set PKG_CONFIG_PATH to the
directory that holds MagickCore.pc.])])
AM_CONDITIONAL([LIB_MAGICKCORE],  [test "$have_libMagickCore" = "yes"])

# Checks for header files the sources include unconditionally.
AC_CHECK_HEADERS([dirent.h fcntl.h sys/stat.h],[],
  [AC_MSG_ERROR([required header not found: $ac_header])])
AC_CHECK_HEADERS([unistd.h sys/mman.h])

# Checks for typedefs, structures, and compiler characteristics.
AC_TYPE_SIZE_T

# Add debug support
AC_ARG_ENABLE([debug],
  [AS_HELP_STRING([--enable-debug],[enable debugging, default: no])],
  [case "${enableval}" in
    yes) debug=true ;;
    no)  debug=false ;;
    *)   AC_MSG_ERROR([bad value ${enableval} for --enable-debug]) ;;
  esac],
  [debug=false])
AM_CONDITIONAL([DEBUG], [test x"$debug" = x"true"])
AS_IF([test x"$debug" = x"true"],[debug_value=1],[debug_value=0])
AC_DEFINE_UNQUOTED([DEBUG],[$debug_value],
  [Define to 1 for a debug build, 0 for a release build.])

dnl ===========================================================================

# Check for functions
#
AC_CHECK_FUNCS([sysconf])

dnl ===========================================================================

AC_SUBST([MAGICKCACHE_PCFLAGS])

# MagickCache is written in C only, so no C++ toolchain is required.
LT_INIT([win32-dll dlopen])
AC_SUBST([LIBTOOL_DEPS])

AC_CONFIG_FILES([Makefile
                 config/configure.xml
                 MagickCache/Makefile
                 MagickCache/version.h
                 MagickCache/MagickCache.pc
                 utilities/Makefile
                 utilities/magick-cache.1
                 tests/Makefile])
AC_CONFIG_FILES([MagickCache/MagickCache-config],
                [chmod +x MagickCache/MagickCache-config])
AC_OUTPUT

AC_MSG_NOTICE([Dumping MagickCache configuration:
  Compilation-related variables:
    CC = $CC
    CFLAGS = $CFLAGS
    CPPFLAGS = $CPPFLAGS
    LIBS = $LIBS
    LDFLAGS = $LDFLAGS

  MagickCore:
    MAGICKCORE_CFLAGS = $MAGICKCORE_CFLAGS
    MAGICKCORE_LIBS = $MAGICKCORE_LIBS

  Features:
    debug build = $debug
    shared libraries = $enable_shared
    static libraries = $enable_static

  System and architecture variables:
    host = $host
    host_cpu = $host_cpu
    host_vendor = $host_vendor
    host_os = $host_os

  Installation directories:
    prefix = $prefix
    exec_prefix = $exec_prefix
    bindir = $bindir
    libdir = $libdir

  Package information:
    PACKAGE = $PACKAGE
    VERSION = $VERSION])
