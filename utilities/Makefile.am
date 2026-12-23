# version.h is generated in the build tree; the other headers are in the source
# tree.
AM_CPPFLAGS = -I$(top_builddir) -I$(top_srcdir)
AM_CFLAGS = $(MAGICKCORE_CFLAGS)

bin_PROGRAMS = magick-cache
magick_cache_SOURCES = magick-cache.c

magick_cache_LDADD = $(top_builddir)/MagickCache/libMagickCache.la $(AM_LDFLAGS)
magick_cache_LDADD += $(MAGICKCORE_LIBS)

man_MANS = magick-cache.1
