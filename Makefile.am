# --install copies the third-party macros configure.ac uses (pkg.m4,
# libtool.m4) into m4/, so autoreconf works on hosts that lack them and the
# distributed tarball is self-contained.
ACLOCAL_AMFLAGS = -I m4 --install

SUBDIRS = \
	MagickCache \
	utilities \
	tests

TOP_EXTRA_DIST = \
	INSTALL.md \
	LICENSE \
	README.md \
	SECURITY.md

# Binary scripts
bin_SCRIPTS = \
	MagickCache/MagickCache-config

# Additional files to distribute
EXTRA_DIST = \
	$(TOP_EXTRA_DIST) \
	MagickCache/MagickCache-config.in
