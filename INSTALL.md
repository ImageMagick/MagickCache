# Install MagickCache

## Prerequisites

- [ImageMagick](https://imagemagick.org) 7.1.0 or newer, including its development files (`MagickCore.pc` and headers).
- A C compiler, `make`, and `pkg-config`.
- To build from a git clone: `autoconf`, `automake`, and `libtool`.

## Download

```sh
git clone -b main https://github.com/ImageMagick/MagickCache.git
cd MagickCache
```

## Configure

In a git clone, first generate the build system. The clone does not hold every macro file that `configure` was generated from, so without this step `make` stops with `'aclocal-1.18' is missing on your system` unless that exact release is installed:

```sh
autoreconf -fi
```

Then configure:

```sh
./configure
```

If ImageMagick is installed in an unusual location, tell `configure` where to find `MagickCore.pc`:

```sh
./configure PKG_CONFIG_PATH=/path/to/lib/pkgconfig
```

## Build, Verify, and Install

```sh
make
make check
sudo make install
sudo ldconfig   # Linux, when installing to a default library path
```

## Utilize the Cache

See [README.md](README.md) to put, get, identify, expire, and delete resources, or `man magick-cache` for a summary.
