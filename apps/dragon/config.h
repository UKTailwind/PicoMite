/* config.h: XRoar's, as its configure would write it for a loadable program on the PicoMite (apps/dragon/make.py): the Dragon machines and
   cartridges with the parts they need, newlib's C library, no host audio, video, joystick or file requester of its own (dragon_pico.c is
   its user interface), no threads, zlib, libpng, libsndfile (its own WAV reader is used), GDB target or Becker port. */
#ifndef XROAR_PICOMITE_CONFIG_H
#define XROAR_PICOMITE_CONFIG_H

#define PACKAGE "xroar"
#define PACKAGE_NAME "XRoar"
#define PACKAGE_TARNAME "xroar"
#define PACKAGE_VERSION "1.13.1"
#define PACKAGE_STRING "XRoar 1.13.1"
#define PACKAGE_TEXT "XRoar 1.13.1"
#define PACKAGE_YEAR "2026"
#define PACKAGE_URL "https://www.6809.org.uk/xroar/"
#define PACKAGE_BUGREPORT "xroar@6809.org.uk"
#define VERSION "1.13.1"
#define RC_REV_MAJOR 1
#define RC_REV_MINOR 13

#define STDC_HEADERS 1
#define HAVE_INTTYPES_H 1
#define HAVE_STDINT_H 1
#define HAVE_STDIO_H 1
#define HAVE_STDLIB_H 1
#define HAVE_STRING_H 1
#define HAVE_STRINGS_H 1
#define HAVE_SYS_STAT_H 1
#define HAVE_SYS_TYPES_H 1
#define HAVE_UNISTD_H 1
#define HAVE_STRNLEN 1
#define HAVE_STRSEP 1
#define HAVE_REGEX_H 1
#define SIZEOF_DOUBLE 8
#define SIZEOF_FLOAT 4

#define HAVE_FUNC_ATTRIBUTE_CONST 1
#define HAVE_FUNC_ATTRIBUTE_FORMAT 1
#define HAVE_FUNC_ATTRIBUTE_MALLOC 1
#define HAVE_FUNC_ATTRIBUTE_NONNULL 1
#define HAVE_FUNC_ATTRIBUTE_NORETURN 1
#define HAVE_FUNC_ATTRIBUTE_PURE 1
#define HAVE_FUNC_ATTRIBUTE_RETURNS_NONNULL 1
#define HAVE_VAR_ATTRIBUTE_NONSTRING 1
#define HAVE_VAR_ATTRIBUTE_PACKED 1
#define HAVE___BUILTIN_EXPECT 1
#define HAVE___BUILTIN_PARITY 1

#define LOGGING 1

#define WANT_MACHINE_ARCH_DRAGON 1
#define WANT_CART_ARCH_DRAGON 1
#define WANT_PART_MC6809 1
#define WANT_PART_MC6821 1
#define WANT_PART_MC6847 1
#define WANT_PART_MC6883 1

#endif
