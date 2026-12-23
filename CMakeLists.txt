# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 13_3_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
cmake_minimum_required(VERSION 3.13)

# Valid builds are PICO, PICOUSB, PICOMIN, VGA, M2P1VGA, M1P1VGA, M1P1HDMI, Z0P1HDMI, VGAUSB, WEB,
# PICORP2350, PICOUSBRP2350, VGARP2350, VGAUSBRP2350, WEBRP2350, PICOCALC, HDMI, M2P2HDMI,
# M2P2VGA, M1P2VGA, HDMIUSB, M2P2HDMIUSB,
# PICOBTRP2350, PICOBTHRP2350, HDMIBTH, HDMIWEB, PC3, WEBUSBRP2350, HDMIUSBWIFI.
set(VALID_COMPILE_VARIANTS
	PICO
	PICOUSB
	PICOMIN
	VGA
	M2P1VGA
	M2P2VGA
	M1P1VGA
	M1P1HDMI
	Z0P1HDMI
	M1P2VGA
	M1P2HDMI
	Z0P2HDMI
	VGAUSB
	WEB
	PICORP2350
	PICOUSBRP2350
	VGARP2350
	VGAUSBRP2350
	WEBRP2350
	HDMI
	M2P2HDMI
	M2P2HDMIUSB
	HDMIUSB
	PICOBTRP2350
	PICOBTHRP2350
	HDMIBTH
	HDMIWEB
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
)

# VS Code uses this default when COMPILE is not supplied explicitly.
# Guard restored: without it, this set() shadows the -DCOMPILE=X passed
# by buildpicomite.bat and every variant silently builds as the default.
if(NOT DEFINED COMPILE)
	set(COMPILE Z0P1HDMI)
endif()

# The 4-bit tiled VGA driver and the 6-bit framebuffer VGA222 driver
# belong to different PicoMite firmware families. Select one at build time.
set(M2P2_VGA_BITS "6" CACHE STRING "M2P2VGA colour output: 4 (RGB121) or 6 (RGB222)")
set_property(CACHE M2P2_VGA_BITS PROPERTY STRINGS 4 6)
if(COMPILE STREQUAL "M2P2VGA" AND
   NOT (M2P2_VGA_BITS STREQUAL "4" OR M2P2_VGA_BITS STREQUAL "6"))
	message(FATAL_ERROR "M2P2_VGA_BITS must be 4 or 6")
endif()

list(FIND VALID_COMPILE_VARIANTS "${COMPILE}" COMPILE_INDEX)
if(COMPILE_INDEX EQUAL -1)
	string(JOIN ", " VALID_COMPILE_VARIANTS_TEXT ${VALID_COMPILE_VARIANTS})
	message(FATAL_ERROR "Unsupported COMPILE value '${COMPILE}'. Valid values: ${VALID_COMPILE_VARIANTS_TEXT}")
endif()

macro(compile_is_in outvar)
	set(_compile_variants ${ARGN})
	list(FIND _compile_variants "${COMPILE}" _compile_index)
	if(_compile_index EQUAL -1)
		set(${outvar} FALSE)
	else()
		set(${outvar} TRUE)
	endif()
endmacro()

set(COMMON_SOURCES
	PicoMite.c
	core/pm_api.c
	core/pm_api_extra.c
	core/pm_runtime.c
	core/pm_runtime_stdio.c
	core/pm_basic_runtime.c
	core/pm_peripheral_runtime.c
	core/pm_pio_shared.c
	core/pm_pio_runtime.c
	core/pm_runtime_commands.c
	core/pm_api_extra.c
	core/MMBasic.c
	core/Symbols.c
	core/Stream.c
	core/Operators.c
	misc/Custom.c
	core/Functions.c
	core/Commands.c
	misc/FileIO.c
	third_party_mod/ff.c
	third_party_mod/ffsystem.c
	third_party_mod/ffunicode.c
	misc/SDCard.c
	misc/SDIO.c
	graphics/Draw.c
	graphics/Draw3D.c
	graphics/DrawFill.c
	graphics/TileMap.c
	graphics/Pointer.c
	graphics/Sprite.c
	graphics/Blit.c
	graphics/FrameBuffer.c
	graphics/Warp.c
	misc/Editor.c
	misc/XModem.c
	misc/ZModem.c
	core/MM_Misc.c
	core/Zone.c
	core/Clock.c
	misc/External.c
	core/MATHS.c
	io/Onewire.c
	io/I2C.c
	io/SPI.c
	io/Serial.c
	graphics/SPI-LCD.c
	graphics/BmpDecoder.c
	io/GPS.c
	io/Audio.c
	io/AudioBBC.c
	core/CFunction.c
	core/elf/elf_loader.c
	core/elf/elf_picomite.c
	third_party_mod/picojpeg.c
	third_party_mod/lfs.c
	third_party_mod/lfs_util.c
	third_party_mod/hxcmod.c
	io/VS1053.c
	third_party_mod/aes.c
	core/Memory.c
	graphics/RGB121.c
	third_party_mod/re.c
)
set(DISPLAY_SOURCES
	graphics/SSD1963.c
	graphics/Touch.c
)

set(WEB_SOURCES
	third_party_mod/cJSON.c
	third_party_mod/mqtt.c
	net/WiFi.c
	net/MMMqtt.c
	net/MMTCPclient.c
	net/MMtelnet.c
	net/MMntp.c
	net/MMping.c
	net/MMtcpserver.c
	third_party_mod/tftp.c
	net/MMtftp.c
	net/MMtftpclient.c
	net/MMudp.c
)

set(OPTIMIZED_SOURCES
	third_party_mod/ff.c
	graphics/GUI.c
	graphics/BmpDecoder.c
	graphics/PngEncoder.c
	graphics/Draw.c
	graphics/Draw3D.c
	graphics/DrawFill.c
	graphics/TileMap.c
	graphics/Pointer.c
	graphics/Sprite.c
	graphics/Blit.c
	graphics/FrameBuffer.c
	graphics/Warp.c
	graphics/Raycaster.c
	io/GPS.c
	io/I2C.c
	third_party_mod/lfs.c
	third_party_mod/picojpeg.c
	graphics/Turtle.c
	third_party_mod/re.c
	third_party_mod/hxcmod.c
	core/MATHS.c
	misc/Editor.c
	third_party_mod/aes.c
	misc/XModem.c
	misc/ZModem.c
	io/AudioBBC.c
	misc/FileIO.c
	core/Stream.c
	misc/Loader.c
	misc/User.c
	misc/LoaderNet.c
	misc/SQL.c
	net/MMntp.c
	net/MMping.c
	net/MMudp.c
	net/MMtftp.c
	net/MMtftpclient.c
)
# net/MMntp.c, MMping.c, MMudp.c and MMtftp.c (2026-11-24) make room on WebMiteRP2350 for FORMAT$'s exact conversion
# (MM_Misc.c format_digits): none is speed-critical, and none reads a char array as words (ntp_stamps is decoded byte
# by byte; ping's headers are in lwIP's aligned pbufs).
# misc/FileIO.c is here for ~3.7 KB of flash, which is what lets VGA's
# FLASH_TARGET_OFFSET sit at 800 KB rather than 816 KB.
# It boot-looped every RP2040 image until 2026-09-16: -Os turns off GCC's arm
# DATA_ALIGNMENT, so FileIO.c's plain char arrays dropped to byte alignment and
# littlefs's lookahead buffer - which its allocator indexes as uint32_t - landed
# on an odd address. Harmless on the M33, a HardFault on the M0+. The buffers now
# carry an explicit aligned(4); anything else added here needs the same care.

set(FULL_RP2040_VARIANTS
	PICO
	PICOUSB
	VGA
	M2P1VGA
	M1P1VGA
	M1P1HDMI
	Z0P1HDMI
	VGAUSB
	WEB
	PICOMIN
)

set(RP2350_VARIANTS
	HDMI
	M2P2HDMI
	M2P2HDMIUSB
	M2P2VGA
	M1P2VGA
	M1P2HDMI
	Z0P2HDMI
	WEBRP2350
	HDMIUSB
	VGARP2350
	VGAUSBRP2350
	PICORP2350
	PICOUSBRP2350
	PICOBTRP2350
	PICOBTHRP2350
	HDMIBTH
	HDMIWEB
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
)

set(BT_VARIANTS
	PICOBTRP2350
)

# BT-host variants: pull in cyw43 BT firmware, link btstack, and provide
# bt_keyboard_init / bt_keyboard_poll (BTKeyboard.c). HDMIBTH reuses the
# same BT-host stack. The cyw43 runs on a polled async_context
# (pico_cyw43_arch_poll, see the IS_BTH link block): bt_keyboard_poll(),
# called as ProcessBT() from the ProcessWeb sites, drives both the chip
# and the heartbeat.
set(BTH_VARIANTS
	PICOBTHRP2350
	HDMIBTH
	PC3
)

# PC3 = the Pico Computer 3 all-in build (experiment, branch pc3-all): HDMIWEB's
# WiFi/lwIP/TLS + HDMIBTH's Bluetooth host, full (not cut-down) HDMI, USB host.
# It is in every list HDMIWEB and HDMIBTH are in, plus BTH_VARIANTS.
set(WEB_VARIANTS
	WEB
	WEBRP2350
	HDMIWEB
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
	PICOUSBRP2350 # (Peter, 18 December 2026: the WiFi on a USB adapter, "for users who want an LCD rather than hdmi")
)

set(GUI_VARIANTS
	PICO
	PICOUSB
	PICORP2350
	PICOUSBRP2350
	WEBRP2350
	PICOBTRP2350
	PICOBTHRP2350
	PICOCALC
	WEBUSBRP2350
)

set(USB_HOST_VARIANTS
	Z0P1HDMI
	PICOUSB
	PICOUSBRP2350
	VGAUSB
	VGAUSBRP2350
	Z0P2HDMI
	HDMIUSB
	HDMIBTH
	HDMIWEB
	M2P2HDMIUSB
	PC3
	WEBUSBRP2350
	HDMIUSBWIFI
)

set(UPNG_VARIANTS
	VGARP2350
	WEBRP2350
	PICORP2350
	HDMI
	M2P2HDMI
	M2P2HDMIUSB
	M2P2VGA
	M1P2VGA
	HDMIUSB
	VGAUSBRP2350
	PICOUSBRP2350
	PICOBTRP2350
	PICOBTHRP2350
	HDMIBTH
	HDMIWEB
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
)

set(RAYCASTER_VARIANTS
	M2P2HDMIUSB
	VGARP2350
	PICORP2350
	HDMI
	M2P2HDMI
	M2P2VGA
	M1P2VGA
	HDMIUSB
	VGAUSBRP2350
	PICOUSBRP2350
	PICOBTRP2350
	PICOBTHRP2350
	HDMIBTH
	HDMIWEB
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
)

# Loadable programs, RUN "name.app" (docs/Loader_Plan.md): the PC3 first, the
# others once their flash margin has been measured (the plan's Phase 11).
set(LOADER_VARIANTS
	PC3
	HDMIUSB
	M2P2HDMIUSB
	M2P2HDMI
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI # (Peter, 18 December 2026: "The build should support loadable programs when run on a machine with psram")
)

# BASIC threads, THREAD START and the rest (docs/Threads_PicoMite_Review.md): every
# build if it fits, the RP2350 ones if not. A build left out of this list compiles
# none of the threads' code (USE_THREADS) and is as it was without them.
set(THREADS_VARIANTS
	PICO
	PICOMIN
	PICOUSB
	VGA
	VGAUSB
	WEB
	PICORP2350
	PICOUSBRP2350
	VGARP2350
	VGAUSBRP2350
	WEBRP2350
	PICOBTRP2350
	PICOBTHRP2350
	HDMI
	HDMIUSB
	M2P2HDMI
	M2P2HDMIUSB
	HDMIWEB
	HDMIBTH
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
)

set(VGA_PIO_VARIANTS
	VGA
	M2P1VGA
	M1P1VGA
	VGAUSB
	VGARP2350
	VGAUSBRP2350
)

set(VGA_VARIANTS
	VGA
	M2P1VGA
	M1P1VGA
	VGAUSB
	VGARP2350
	VGAUSBRP2350
)

set(HDMI_VARIANTS
	HDMI
	M2P2HDMI
	M2P2HDMIUSB
	HDMIUSB
	HDMIBTH
	HDMIWEB
	PC3
	HDMIUSBWIFI
)

set(PICOMITE_VARIANTS
	PICO
	PICOUSB
	PICORP2350
	PICOUSBRP2350
	PICOBTRP2350
	PICOBTHRP2350
	PICOCALC
	WEBUSBRP2350
)

set(PICO_MULTICORE_VARIANTS
	VGA
	M2P1VGA
	M1P1VGA
	PICO
	PICOMIN
	HDMI
	M2P2HDMI
	M2P2HDMIUSB
	M2P2VGA
	M1P2VGA
	VGARP2350
	PICORP2350
	PICOBTRP2350
	PICOBTHRP2350
	PICOCALC
	WEBUSBRP2350
)

set(PICO_RAND_VARIANTS
	VGARP2350
	WEBRP2350
	PICORP2350
	HDMI
	M2P2HDMI
	M2P2HDMIUSB
	M2P2VGA
	M1P2VGA
	HDMIUSB
	VGAUSBRP2350
	PICOUSBRP2350
	PICOBTRP2350
	PICOBTHRP2350
	HDMIBTH
	HDMIWEB
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
)
set(USES_SUBPROFILE_VARIANTS
	M2P2HDMIUSB
	HDMIUSB
	PICO
	PICORP2350
	PICOUSBRP2350
	VGARP2350
	VGAUSBRP2350
	HDMI
	M2P2HDMI
	M2P2VGA
	M1P2VGA
	PICOBTRP2350
	PICOBTHRP2350
	HDMIBTH
	HDMIWEB
	PC3
	PICOCALC
	WEBUSBRP2350
	HDMIUSBWIFI
)

# Both M2 boards use the PicoMiteVGA framebuffer and MODE pipeline.
# The 6-bit scanout converts each 4-bit pixel when a scanline is prepared.
if(COMPILE STREQUAL "M2P2VGA" OR COMPILE STREQUAL "M1P2VGA")
	list(APPEND VGA_VARIANTS ${COMPILE})
	list(APPEND VGA_PIO_VARIANTS ${COMPILE})
endif()

if(COMPILE STREQUAL "M1P1HDMI" OR COMPILE STREQUAL "Z0P1HDMI")
	list(APPEND VGA_VARIANTS ${COMPILE})
	list(APPEND PICO_MULTICORE_VARIANTS ${COMPILE})
endif()

if(COMPILE STREQUAL "M1P2HDMI" OR COMPILE STREQUAL "Z0P2HDMI")
	list(APPEND VGA_VARIANTS ${COMPILE})
	list(APPEND PICO_MULTICORE_VARIANTS ${COMPILE})
	list(APPEND UPNG_VARIANTS ${COMPILE})
	list(APPEND RAYCASTER_VARIANTS ${COMPILE})
	list(APPEND PICO_RAND_VARIANTS ${COMPILE})
	list(APPEND USES_SUBPROFILE_VARIANTS ${COMPILE})
endif()

compile_is_in(IS_RP2350 ${RP2350_VARIANTS})
compile_is_in(IS_WEB ${WEB_VARIANTS})
compile_is_in(IS_WEBRP2350 WEBRP2350)
# PICOCALC = the PicoMitePicoCalc build (3 December 2026, docs/PicoCalc_Build_Review.md): WEBRP2350's WiFi,
# lwIP and TLS with the PicoMite RP2350's display stack (the dedicated LCD SPI, the buffered panels and core 1's
# UpdateCore), for the PicoCalc with an RP2350B board of 16 MB and PSRAM (the Pimoroni Pico Plus 2 W or the
# Waveshare RP2350B-Plus-W). It is in every list WEBRP2350 is in, and PICOMITE_VARIANTS and the others the
# PicoMite RP2350 is in for the display; its own block below gives PICOMITE and PICOMITEPICOCALC.
compile_is_in(IS_PICOCALC PICOCALC)
# WEBUSBRP2350 = the WebMite USB RP2350 (7 December 2026, docs/Loader_More_Builds_Review.md): the PC3's WiFi, lwIP,
# TLS, USB host and loadable programs with the PicoMite RP2350's display stack (the SPI and parallel panels, the
# buffered ones and core 1's UpdateCore) in place of HDMI: PICOUSBRP2350 with WiFi, as the PicoCalc build is the
# PicoMite RP2350 with WiFi. On an RP2350B board with a CYW43 (and PSRAM, for loadable programs), such as the
# Waveshare RP2350B-Plus-W (OPTION CYW43 PINS GP36, GP37, GP38, GP39). Its own block below gives PICOMITE and
# PICOMITEWEBUSB; the IS_WEB block gives PICOMITEWEB, and the USB host list USBKEYBOARD.
# PICOUSBRP2350 has the WiFi too, on a USB Wi-Fi adapter (Peter, 18 December 2026: "I would like the wifi functionality
# added to the PICOUSBRP2350 build. That will then cover users who want an LCD rather than hdmi"): WEBUSBRP2350's shape
# (PICOMITE, PICOMITEWEB and USBKEYBOARD together, PICOMITEWEBUSB where they meet) with USBWIFI's network and none of
# the CYW43's, and its own name, budget and options (configuration.h). Not its loadable programs (LOADER_VARIANTS), and
# nothing that needs PSRAM: it runs on a plain Pico 2.
compile_is_in(IS_WEBUSB WEBUSBRP2350 PICOUSBRP2350)
# HDMIUSBWIFI = HDMIWEB with no radio on the board: the network on a USB Wi-Fi adapter (usbwifi/: a Pico W as a USB
# network card) instead of a CYW43, for the Pico Computers, with a Pico 2 (RP2350A) or an RP2350B, with or without PSRAM.
# It is HDMIWEB everywhere but the board (pga2350's, as HDMIUSB: no CYW43), the CYW43's code and its pins (USBWIFI).
compile_is_in(IS_USBWIFI HDMIUSBWIFI PICOUSBRP2350)
compile_is_in(IS_HDMIWEB HDMIWEB HDMIUSBWIFI)
compile_is_in(IS_PC3 PC3)
compile_is_in(HAS_GUI ${GUI_VARIANTS})
compile_is_in(IS_PICOMIN PICOMIN)
compile_is_in(IS_FULL_RP2040 ${FULL_RP2040_VARIANTS})
compile_is_in(USES_USB_HOST ${USB_HOST_VARIANTS})
compile_is_in(USES_UPNG ${UPNG_VARIANTS})
compile_is_in(USES_RAYCASTER ${RAYCASTER_VARIANTS})
compile_is_in(USES_LOADER ${LOADER_VARIANTS})
compile_is_in(USES_THREADS ${THREADS_VARIANTS})
compile_is_in(USES_VGA_PIO ${VGA_PIO_VARIANTS})
compile_is_in(IS_VGA ${VGA_VARIANTS})
compile_is_in(IS_HDMI ${HDMI_VARIANTS})
compile_is_in(IS_PICOMITE ${PICOMITE_VARIANTS})
compile_is_in(USES_PICO_MULTICORE ${PICO_MULTICORE_VARIANTS})
compile_is_in(USES_PICO_RAND ${PICO_RAND_VARIANTS})
compile_is_in(USES_SUBPROFILE ${USES_SUBPROFILE_VARIANTS})
compile_is_in(IS_BT ${BT_VARIANTS})
compile_is_in(IS_BTH ${BTH_VARIANTS})

option(MMBASIC_ENABLE_FM "Enable FM command and file manager runtime" ON)

# NOVS1053 builds leave out the VS1053 audio codec: OPTION AUDIO VS1053,
# PLAY NOTE/STREAM/MIDI/MIDIFILE/HALT/CONTINUE and VS1053 playback of
# WAV/FLAC/MP3/MOD. PICOMITEMIN drops it for flash; the BT host builds drop it
# to make room for Bluetooth audio. The define itself is set further down.
set(USES_VS1053 TRUE)
if(IS_PICOMIN OR IS_BTH)
	set(USES_VS1053 FALSE)
	list(REMOVE_ITEM COMMON_SOURCES io/VS1053.c)
endif()

# NOPWMAUDIO builds have no PWM or SPI DAC audio output - only I2S and, on
# the BT host builds, Bluetooth (OPTION AUDIO BLUETOOTH). It keeps the PWM
# wrap interrupt down to the I2S path. The define is set further down.
# The PC3 keeps PWM audio: the same firmware runs the Olimex RP2350pc, whose
# stereo output is PWM on GP26/GP27.
set(USES_PWM_AUDIO TRUE)
if(IS_BTH AND NOT IS_PC3)
	set(USES_PWM_AUDIO FALSE)
endif()

if(IS_PICOMIN)
	list(REMOVE_ITEM COMMON_SOURCES third_party_mod/re.c)
	list(REMOVE_ITEM DISPLAY_SOURCES graphics/SSD1963.c)
	list(APPEND COMMON_SOURCES graphics/SSD1963min.c)
endif()

set(USES_FM ${MMBASIC_ENABLE_FM})
if(IS_PICOMIN)
	set(USES_FM FALSE)
endif()

# Turtle graphics is off for the SPI-LCD WebMite (no framebuffer/RAM) and
# PICOMITEMIN, but HDMIWEB is an HDMI graphics build (like HDMIBTH) and its
# Raycaster needs Turtle's fill_patterns[], so keep it on for HDMIWEB.
set(USES_TURTLE TRUE)
if((IS_WEB OR IS_PICOMIN) AND NOT (IS_HDMIWEB OR IS_PC3 OR IS_PICOCALC OR IS_WEBUSB))
	set(USES_TURTLE FALSE)
endif()

set(USES_STRUCTS TRUE)
if(IS_PICOMIN)
	set(USES_STRUCTS FALSE)
endif()

# Derive the board purely from COMPILE into a local var, then force it into
# the cache below. The RP2350 wireless variants use the RP2350B + CYW43 board
# (pimoroni_pico_plus2_w_rp2350) rather than pico2_w. pico2_w is the RP2350A
# package (PICO_RP2350A=1 -> NUM_BANK0_GPIOS=30), which compiles the SDK's
# gpio_put/gpio_get inline helpers with the 32-bit-mask path: any GPIO >=32
# wraps (a bit-banged SD card on GP32/GP33 silently drives GP0/GP1). The
# Plus 2 W board is RP2350B (NUM_BANK0_GPIOS=48) with identical CYW43 wiring
# (GP23/24/25/29), so WiFi/BT is unaffected while GP30-47 become usable. Safe
# on genuine RP2350A silicon too: CheckPin() caps pin numbers at 29 via the
# runtime-detected package. HDMIBTH lands in the BT/BTH branch (it is in
# BTH_VARIANTS, so IS_BTH is true). HDMIWEB lands here via IS_HDMIWEB — it
# uses the CYW43 chip for WiFi just like WEBRP2350, so it needs the same
# RP2350B + CYW43 board.
if(IS_RP2350)
	set(PICO_PLATFORM rp2350)
	if((IS_WEBRP2350 OR IS_HDMIWEB OR IS_BT OR IS_BTH OR IS_PICOCALC OR IS_WEBUSB) AND NOT IS_USBWIFI)
		set(_PM_BOARD pimoroni_pico_plus2_w_rp2350)
	else()
		set(_PM_BOARD pimoroni_pga2350)
	endif()
else()
	set(PICO_PLATFORM rp2040)
	if(COMPILE STREQUAL "WEB")
		set(_PM_BOARD pico_w)
	else()
		set(_PM_BOARD pico)
	endif()
endif()

# Force PICO_BOARD on every configure so a build directory reused across
# variants (your VSCode workflow) never inherits a stale board from
# CMakeCache.txt. FORCE overwrites any previously cached value, including the
# Pico SDK's own default and whatever the last-built variant left behind.
# This is what makes a plain reconfigure (no dir deletion) correct.
set(PICO_BOARD ${_PM_BOARD} CACHE STRING "PICO target board (derived from COMPILE)" FORCE)
message(STATUS "PicoMite: COMPILE=${COMPILE} -> PICO_PLATFORM=${PICO_PLATFORM} PICO_BOARD=${PICO_BOARD}")

# TinyUSB for every variant (host and device): ../tinyusb-master is TinyUSB
# master at efab607b8 (2026-10-11), which has the enumeration retry and
# control-transfer timeout (#3862) that answer our issue #3876, the EPX
# abort/buffer release (#4166) that answers #3874, the interrupt-endpoint
# abort (#4177) that answers #4173 and the hub port-status rework (#3776),
# plus our RP2 host driver fixes
# (endpoint-0 RX-timeout grace, single-buffered host control on RP2350,
# faults recorded instead of panic()).
# tinyusb-patches/setup-tinyusb
# creates it; tinyusb-patches/README.md lists the patches and the test behind
# dropping tinyusb-0.21's usbh.c workarounds. Since 0.21 the rp2040 hcd
# schedules host bulk on EPX (double-buffered), lifting USB MSC from ~64 KB/s
# to the full-speed wire ceiling (~1.1 MB/s).
# CACHE FORCE for the same reason as PICO_BOARD above: the build dir is
# reused across variants. Rollback = ../tinyusb-0.21 (TinyUSB 0.21.0 with all
# the workarounds).
# PICOMITE_TINYUSB_DIR: another copy, for trying a change to it without touching the shared one (-D on the cmake line)
if(NOT PICOMITE_TINYUSB_DIR)
	set(PICOMITE_TINYUSB_DIR ${CMAKE_CURRENT_LIST_DIR}/../tinyusb-master)
endif()
set(PICO_TINYUSB_PATH ${PICOMITE_TINYUSB_DIR} CACHE PATH "TinyUSB master efab607b8 (PicoMite-patched)" FORCE)

include(pico_sdk_import.cmake)
project(PicoMite C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
# set(PICO_NO_COPRO_DIS 1)
pico_sdk_init()

add_executable(PicoMite ${COMMON_SOURCES})

# The firmware must end before FLASH_TARGET_OFFSET (configuration.h): the link
# fails instead of the code silently overlapping the options and A:.
target_link_options(PicoMite PRIVATE ${CMAKE_CURRENT_LIST_DIR}/cmake/flash_layout_check.ld)

# TinyCC is built and linked only for RP2350.  tcc.c includes libtcc.c
# (ONE_SOURCE), so compiling both would define the compiler twice.
# The compiler is a library of its own, compiled without the PicoMite
# headers; core/tcc/tcc_picomite.c, compiled with the firmware, is its
# PicoMite side (memory, files, console, run-time symbols - tcc_picomite.h),
# and the system headers it gives compiled programs (core/tcc/include) are
# built into the firmware.
if(IS_RP2350)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    add_library(PicoMiteTinyCC STATIC
        core/tcc/tcc.c
        core/tcc/tcc_time.c
    )
    target_compile_definitions(PicoMiteTinyCC PRIVATE
        NO_SEMAPHORE_H=1 TCC_IS_NATIVE=1)
    target_compile_options(PicoMiteTinyCC PRIVATE -O2)

    # core/tcc/include (with picomite/), and PicoCFunctions.h: the CSUB API
    file(GLOB_RECURSE TCC_ROM_HEADERS CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/core/tcc/include/*.h)
    list(APPEND TCC_ROM_HEADERS ${CMAKE_CURRENT_LIST_DIR}/PicoCFunctions.h)
    set(TCC_ROM_C ${CMAKE_CURRENT_BINARY_DIR}/tcc_rom_headers.c)
    add_custom_command(OUTPUT ${TCC_ROM_C}
        COMMAND ${CMAKE_COMMAND}
            -DSRC_DIR=${CMAKE_CURRENT_LIST_DIR}/core/tcc/include
            -DOUT=${TCC_ROM_C}
            -DHDR=${CMAKE_CURRENT_LIST_DIR}/core/tcc/tcc_picomite.h
            -DEXTRA=${CMAKE_CURRENT_LIST_DIR}/PicoCFunctions.h
            -DPYTHON=${Python3_EXECUTABLE}
            -P ${CMAKE_CURRENT_LIST_DIR}/cmake/tcc_rom_headers.cmake
        DEPENDS ${TCC_ROM_HEADERS} ${CMAKE_CURRENT_LIST_DIR}/cmake/tcc_rom_headers.cmake
                ${CMAKE_CURRENT_LIST_DIR}/cmake/tcc_strip_header_comments.py
        COMMENT "Embedding the TinyCC system headers"
        VERBATIM)
    target_sources(PicoMite PRIVATE core/tcc/tcc_picomite.c ${TCC_ROM_C})
    target_link_libraries(PicoMite PicoMiteTinyCC)
endif()

# Diagnostic: timing-neutral USB host event ring in the PC3-patched TinyUSB
# files (four stores per event, no prints - a UART print in the IRQ path is
# known to CHANGE enumeration outcomes on this hardware). Read back over the
# console with PEEK using the pc3_evlog / pc3_evlog_n addresses from the map.
# Enable with -DPC3_USB_EVLOG=ON at configure; OFF costs nothing.
option(PC3_USB_EVLOG "USB host event-ring instrumentation" OFF)
if(PC3_USB_EVLOG)
    set_source_files_properties(
        ${PICO_TINYUSB_PATH}/src/portable/raspberrypi/rp2040/rp2040_usb.c
        ${PICO_TINYUSB_PATH}/src/portable/raspberrypi/rp2040/hcd_rp2040.c
        PROPERTIES COMPILE_DEFINITIONS "PC3_USB_EVLOG;PC3_EVLOG_N=112")
endif()

# Measurement knobs for the PC3 design (docs/PC3_All_In_Build_Design_Review.md),
# to time a PSRAM build against itself on the bench programs:
#   -DPSRAMHEAP_TEST=ON  every GetMemory block goes to PSRAM (the variables'
#                        records and the temporaries stay in SRAM) - the design's
#                        allocation policy, as an upper bound on its cost. Driver
#                        buffers go there too in this build, so no COM ports or
#                        audio while it runs.
#   -DHEAPKB=n           the SRAM heap as n KB with today's policy (108 = the
#                        PC3's at 640x480); the variant's MAX_PROG_SIZE stays, so
#                        the flash layout and the A: drive do too.
# Both are cached in the build directory: pass them again to turn them off.
# Neither is for a release.
option(PSRAMHEAP_TEST "Every GetMemory block in PSRAM (timing test)" OFF)
if(PSRAMHEAP_TEST)
    target_compile_definitions(PicoMite PRIVATE PSRAMHEAP_TEST)
    message(STATUS "PicoMite: PSRAMHEAP_TEST=ON - every GetMemory block goes to PSRAM")
endif()
set(HEAPKB "" CACHE STRING "SRAM heap in KB for a timing test (empty = the variant's own)")
if(HEAPKB)
    target_compile_definitions(PicoMite PRIVATE HEAPKB=${HEAPKB})
    message(STATUS "PicoMite: HEAPKB=${HEAPKB} - SRAM heap override")
endif()

# Diagnostic: force an RP2350 build to take the RP2040 EPX-switch path in the
# TinyUSB host driver (SOF round-robin + STOP_TRANS) instead of the RP2350
# hardware stop-on-NAK path. The RP2040-only path cannot otherwise be exercised
# on RP2350 hardware. Enable with -DFORCE_EPX_SOF=ON at configure; OFF costs
# nothing. NEVER ship a release with this on.
option(FORCE_EPX_SOF "Force the RP2040 EPX SOF round-robin path on RP2350" OFF)
if(FORCE_EPX_SOF)
    # APPEND: PC3_USB_EVLOG above may already have set definitions on this file
    set_property(SOURCE
        ${PICO_TINYUSB_PATH}/src/portable/raspberrypi/rp2040/hcd_rp2040.c
        APPEND PROPERTY COMPILE_DEFINITIONS "PM_FORCE_EPX_SOF")
    message(STATUS "PicoMite: FORCE_EPX_SOF=ON - RP2350 uses the RP2040 EPX SOF path")
endif()

# Diagnostic A/B partner for FORCE_EPX_SOF: restore stock 0.21.0 behaviour and
# let the SOF round-robin preempt a transfer that has already moved data - the
# data-toggle desync that made the RP2040 panic. Use it to demonstrate the
# failure; leave it OFF for any real build.
option(EPX_PREEMPT_UNGUARDED "Diagnostic: let the SOF round-robin preempt mid-transfer" OFF)
if(EPX_PREEMPT_UNGUARDED)
    set_property(SOURCE
        ${PICO_TINYUSB_PATH}/src/portable/raspberrypi/rp2040/hcd_rp2040.c
        APPEND PROPERTY COMPILE_DEFINITIONS "PM_EPX_PREEMPT_UNGUARDED")
    message(WARNING "PicoMite: EPX_PREEMPT_UNGUARDED=ON - diagnostic build, do not ship")
endif()

# Project root on the include path so source files can be relocated into
# subdirectories without rewriting their bare-filename includes
# (#include "Custom.h" etc.). Harmless for the current flat layout — every
# local header already sits next to the .c that includes it — but it becomes
# load-bearing once files move into per-subsystem folders. The earlier
# WEB/USB-host-scoped target_include_directories calls remain for clarity.
target_include_directories(PicoMite PRIVATE
	${CMAKE_CURRENT_LIST_DIR}
	${CMAKE_CURRENT_LIST_DIR}/fonts
	${CMAKE_CURRENT_LIST_DIR}/third_party_mod
	${CMAKE_CURRENT_LIST_DIR}/input
	${CMAKE_CURRENT_LIST_DIR}/io
	${CMAKE_CURRENT_LIST_DIR}/graphics
	${CMAKE_CURRENT_LIST_DIR}/core
	${CMAKE_CURRENT_LIST_DIR}/net
	${CMAKE_CURRENT_LIST_DIR}/misc
)

# The SDK's default memmap excludes libm from FLASH and pulls it into RAM via
# the .data catch-all. Keep libm in FLASH to reduce RAM usage (~4 KB, mostly
# complex math funcs).
if(COMMAND pico_add_linker_script_override_path)
	# SDK >= 2.3.0 assembles the linker script from script_include/*.incl
	# fragments, so patching memmap_default.ld no longer works (it is just an
	# INCLUDE stub). Shadow the two EXCLUDE_FILE fragments with copies that do
	# not exclude libm from FLASH. The fragments live in rp2_common, so one
	# override covers both RP2040 and RP2350.
	pico_add_linker_script_override_path(PicoMite ${CMAKE_CURRENT_LIST_DIR}/linker_overrides GLOB_FILES)
else()
	# SDK <= 2.2.0: monolithic memmap_default.ld; delete " *libm.a:" from its
	# EXCLUDE_FILE lists so libm stays in FLASH.
	file(READ ${PICO_LINKER_SCRIPT_PATH}/memmap_default.ld PICO_LINKER_SCRIPT_CONTENT)
	string(REPLACE " *libm.a:" "" PICO_LINKER_SCRIPT_CONTENT "${PICO_LINKER_SCRIPT_CONTENT}")
	file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/memmap_default_keep_libm_flash.ld "${PICO_LINKER_SCRIPT_CONTENT}")
	pico_set_linker_script(PicoMite ${CMAKE_CURRENT_BINARY_DIR}/memmap_default_keep_libm_flash.ld)
endif()

if(IS_RP2350)
	target_sources(PicoMite PRIVATE
		io/psram.c
		io/stepper.c
	)
endif()

# DISPLAY_SOURCES = the SPI-LCD driver (SSD1963.c) + Touch.c. HDMIWEB is a
# WEB variant (IS_WEB) but its display is HDMI, not a SPI panel — exclude it
# so it mirrors HDMIBTH (GUI.c supplies the touch stubs). This also keeps
# SSD1963.h's `nop` macro out of every HDMIWEB TU.
if((IS_WEB OR HAS_GUI OR IS_PICOMIN) AND NOT (IS_HDMIWEB OR IS_PC3))
	target_sources(PicoMite PRIVATE ${DISPLAY_SOURCES})
endif()

if(IS_WEB)
	target_sources(PicoMite PRIVATE ${WEB_SOURCES})
	set_source_files_properties(third_party_mod/cJSON.c PROPERTIES COMPILE_FLAGS "-Os -DCJSON_NESTING_LIMIT=128") # JSON$: the C stack, not cJSON's 1000, bounds the depth
	target_include_directories(PicoMite PRIVATE
		${CMAKE_CURRENT_LIST_DIR}
		${CMAKE_CURRENT_LIST_DIR}/..
	)
endif()

if(HAS_GUI OR IS_HDMI OR (IS_VGA AND IS_RP2350))
	target_sources(PicoMite PRIVATE graphics/GUI.c)
endif()

if(COMPILE STREQUAL "PICOUSBRP2350" OR COMPILE STREQUAL "PICORP2350" OR COMPILE STREQUAL "PICOBTRP2350" OR COMPILE STREQUAL "PICOBTHRP2350" OR IS_PICOCALC OR IS_WEBUSB)
	target_sources(PicoMite PRIVATE graphics/VGA222.c)
endif()

if(IS_BT)
	target_sources(PicoMite PRIVATE bluetooth/BTConsole.c)
	# pico_btstack_make_gatt_header compiles nus_gatt.gatt to a C header
	# (nus_gatt.h in the build dir) listing the GATT attribute database.
	pico_btstack_make_gatt_header(PicoMite PRIVATE
		${CMAKE_CURRENT_LIST_DIR}/bluetooth/nus_gatt.gatt)
endif()

if(IS_BTH)
	# PICOMITEBTH adds a BLE HID host so a Bluetooth keyboard can drive
	# the standard MMBasic console input. USB CDC console stays enabled
	# (BT is an input source, not a console replacement). BTKeyboard.c
	# pumps btstack and feeds incoming HID reports into the same
	# process_kbd_report path the USB HID host uses.
	target_sources(PicoMite PRIVATE bluetooth/BTKeyboard.c)

	# Bluetooth Classic A2DP source - speaker output (bluetooth/BTAudio.c).
	# Only the Classic sources A2DP needs are compiled: pico_btstack_classic
	# would build every Classic profile. ENABLE_CLASSIC is set below with the
	# other BTH defines.
	if(NOT PICO_BTSTACK_PATH)
		set(PICO_BTSTACK_PATH ${PICO_SDK_PATH}/lib/btstack)
	endif()
	target_sources(PicoMite PRIVATE
		bluetooth/BTAudio.c
		${PICO_BTSTACK_PATH}/src/classic/a2dp.c
		${PICO_BTSTACK_PATH}/src/classic/a2dp_source.c
		${PICO_BTSTACK_PATH}/src/classic/avdtp.c
		${PICO_BTSTACK_PATH}/src/classic/avdtp_acceptor.c
		${PICO_BTSTACK_PATH}/src/classic/avdtp_initiator.c
		${PICO_BTSTACK_PATH}/src/classic/avdtp_source.c
		${PICO_BTSTACK_PATH}/src/classic/avdtp_util.c
		${PICO_BTSTACK_PATH}/src/classic/sdp_server.c
		${PICO_BTSTACK_PATH}/src/classic/sdp_util.c
		${PICO_BTSTACK_PATH}/src/classic/sdp_client.c
		${PICO_BTSTACK_PATH}/src/classic/btstack_link_key_db_tlv.c
		# Bluetooth Classic HID keyboards (bluetooth/BTClassicKeyboard.c)
		bluetooth/BTClassicKeyboard.c
		${PICO_BTSTACK_PATH}/src/classic/hid_host.c
		# A Bluetooth Classic serial device as COM7 (bluetooth/BTSerial.c)
		bluetooth/BTSerial.c
		${PICO_BTSTACK_PATH}/src/classic/rfcomm.c
		${PICO_BTSTACK_PATH}/src/classic/sdp_client_rfcomm.c
	)
endif()

# KeyboardMap.c contains the shared HID keyboard keymap + report decoder
# (extracted from USBKeyboard.c). Compiled for either transport: USB
# HID host or BLE HID host (HOG). Skipped for headless / PS/2-only
# variants — they use Keyboard.c instead.
if(USES_USB_HOST OR IS_BTH)
	target_sources(PicoMite PRIVATE input/KeyboardMap.c)
endif()

if(USES_USB_HOST)
	target_sources(PicoMite PRIVATE input/USBKeyboard.c)
	target_sources(PicoMite PRIVATE input/USBXInput.c) # Xbox controllers: a TinyUSB class driver, not HID
	if(IS_BTH)
		# USBBLUETOOTH: the Bluetooth host on a USB dongle if there is one, else on the CYW43 (bluetooth/BTController.c,
		# which sets BTstack up for either in the SDK's btstack_cyw43_init()'s place)
		target_sources(PicoMite PRIVATE input/USBBluetooth.c bluetooth/BTController.c)
		target_compile_definitions(PicoMite PRIVATE USBBLUETOOTH)
		target_link_options(PicoMite PRIVATE
			"LINKER:--wrap=btstack_cyw43_init"
			"LINKER:--wrap=btstack_cyw43_deinit"
			"LINKER:--wrap=cyw43_bluetooth_hci_process"
		)
	endif()
else()
	target_sources(PicoMite PRIVATE
		input/Keyboard.c
		input/mouse.c
	)
endif()

if(USES_UPNG)
	# PngEncoder.c (SAVE PNG) shares upng.c's deflate tables
	target_sources(PicoMite PRIVATE third_party_mod/upng.c graphics/PngEncoder.c)
endif()

if(USES_TURTLE)
	target_sources(PicoMite PRIVATE graphics/Turtle.c)
endif()

if(USES_RAYCASTER)
	target_sources(PicoMite PRIVATE graphics/Raycaster.c)
endif()

if(USES_LOADER)
	target_sources(PicoMite PRIVATE misc/Loader.c misc/User.c misc/LoaderNet.c misc/SQL.c)
	target_compile_definitions(PicoMite PRIVATE LOADER)
endif()

if(USES_THREADS)
	target_sources(PicoMite PRIVATE core/Thread.c)
	# the CMM2's file, as copied: its text is char *, the PicoMite's unsigned char *
	set_source_files_properties(core/Thread.c PROPERTIES COMPILE_OPTIONS -Wno-pointer-sign)
	target_compile_definitions(PicoMite PRIVATE USE_THREADS)
endif()

if(USES_SUBPROFILE)
	# frame tracking for OPTION PROFILING's per-SUB times
	target_compile_definitions(PicoMite PRIVATE SUBPROFILE)
endif()

if(NOT USES_VS1053)
	# see USES_VS1053 above
	target_compile_definitions(PicoMite PRIVATE NOVS1053)
endif()

if(NOT USES_PWM_AUDIO)
	# see USES_PWM_AUDIO above
	target_compile_definitions(PicoMite PRIVATE NOPWMAUDIO)
endif()

foreach(source IN LISTS OPTIMIZED_SOURCES)
	set_source_files_properties(${source} PROPERTIES COMPILE_FLAGS -Os)
endforeach()
# MATHS.c - the only user of complex numbers (MATH FFT, the MATH C functions) -
# multiplies and divides them inline by Fortran's rules: no NaN or infinity
# recovery (division is still scaled against overflow). libgcc's __muldc3,
# __divdc3 and __divsc3 are no longer linked (__mulsc3 stays, for newlib's
# casinf): about 4.3 KB of flash on an RP2350 build, and MATH FFT runs about 20%
# faster. MATH(C_DIV) divides in double, as __divsc3 did, so finite results are
# bit for bit as before. Set after the loop above, whose -Os it must keep.
set_source_files_properties(core/MATHS.c PROPERTIES COMPILE_FLAGS "-Os -fcx-fortran-rules")
# The SD-mode card driver (OPTION SDCARD SDIO) for size: its time goes in the PIO, the DMA and the CRC, and the CRC
# routine sets its own optimisation level.
set_source_files_properties(misc/SDIO.c PROPERTIES COMPILE_FLAGS -Os)
# The clock in UTC (OPTION TIMEZONE, its daylight saving rule, a GPS setting the clock) for size (Peter, 10 December
# 2026): date arithmetic and an option's parser, none of it in a loop that matters. Neither file reads a char array
# as words (see the note on -Os and alignment above): Option.DST is taken a byte at a time.
set_source_files_properties(core/Zone.c core/Clock.c PROPERTIES COMPILE_FLAGS -Os)

if(NOT USES_USB_HOST)
	# The USB console's TinyUSB files at -Os, on every build whose console is
	# USB (PICOBTRP2350 has no USB, so this does nothing there). TinyUSB master
	# (e42fa9357) grew the device stack by 816 bytes and took PICO 724 bytes
	# over 912 KB, from 92 spare on 0.21; -Os saves 1344 bytes there, leaving
	# 620, without moving FLASH_TARGET_OFFSET - which would wipe every
	# PicoMiteRP2040's A: drive and options on upgrade. Tested on a PICO: 300
	# lines out in 0.11 s, Ctrl-C, a 207-character line in, and 20 KB and
	# 100 KB XMODEM round trips. TinyUSB aligns its buffers explicitly, so -Os
	# dropping DATA_ALIGNMENT (see FileIO.c above) does not reach them. The USB
	# host builds keep tusb.c and tusb_fifo.c at -O3, as tested.
	foreach(source IN ITEMS src/device/usbd.c src/portable/raspberrypi/rp2040/dcd_rp2040.c
	                        src/class/cdc/cdc_device.c src/tusb.c src/common/tusb_fifo.c)
		set_source_files_properties(${PICO_TINYUSB_PATH}/${source} PROPERTIES COMPILE_FLAGS -Os)
	endforeach()
endif()

# PIO headers go to a directory of their platform: pioasm writes the PIO
# version into them (RP2350: 1, RP2040: 0), but the header only depends on
# its .pio file, so a header left in the build directory by an RP2350 build
# was reused by the next RP2040 one. pio_add_program() then refused the
# program (PICO_ERROR_VERSION_MISMATCH, -20) and M2P1VGA set up its state
# machine with offset -20: wrap 12..31 and side-set on - no picture.
set(PM_PIO_HEADER_DIR ${CMAKE_CURRENT_BINARY_DIR}/pio_${PICO_PLATFORM})
pico_generate_pio_header(PicoMite ${CMAKE_CURRENT_LIST_DIR}/io/PicoMiteI2S.pio OUTPUT_DIR ${PM_PIO_HEADER_DIR})

if(IS_FULL_RP2040)
	set_source_files_properties(input/mouse.c PROPERTIES COMPILE_FLAGS -Os)
	set_source_files_properties(input/Keyboard.c PROPERTIES COMPILE_FLAGS -Os)
	set_source_files_properties(io/Audio.c PROPERTIES COMPILE_FLAGS -Os)
	set_source_files_properties(io/Serial.c PROPERTIES COMPILE_FLAGS -Os)
	set_source_files_properties(graphics/SSD1963.c PROPERTIES COMPILE_FLAGS -Os)
	set_source_files_properties(misc/Custom.c PROPERTIES COMPILE_FLAGS -Os)

	pico_define_boot_stage2(slower_boot2 ${PICO_DEFAULT_BOOT_STAGE2_FILE})
	target_compile_definitions(slower_boot2 PRIVATE PICO_FLASH_SPI_CLKDIV=4)
	pico_set_boot_stage2(PicoMite slower_boot2)
endif()

if(USES_VGA_PIO)
	if(COMPILE STREQUAL "M2P1VGA" OR COMPILE STREQUAL "M1P1VGA" OR COMPILE STREQUAL "M1P2VGA" OR
	   (COMPILE STREQUAL "M2P2VGA" AND M2P2_VGA_BITS STREQUAL "6"))
		pico_generate_pio_header(PicoMite ${CMAKE_CURRENT_LIST_DIR}/graphics/vga_nextgen.pio OUTPUT_DIR ${PM_PIO_HEADER_DIR})
	else()
		pico_generate_pio_header(PicoMite ${CMAKE_CURRENT_LIST_DIR}/graphics/PicoMiteVGA.pio OUTPUT_DIR ${PM_PIO_HEADER_DIR})
	endif()
endif()

if(USES_USB_HOST)
	Pico_enable_stdio_usb(PicoMite 0)
	target_include_directories(PicoMite PRIVATE
		${CMAKE_CURRENT_SOURCE_DIR}
		${CMAKE_CURRENT_SOURCE_DIR}/usb_host_files
	)
elseif(IS_BT)
	# PICOMITEBT replaces the USB CDC console with an RFCOMM/SPP link over
	# the CYW43439's Bluetooth radio. Disable stdio_usb so TinyUSB device is
	# not linked.
	Pico_enable_stdio_usb(PicoMite 0)
else()
	Pico_enable_stdio_usb(PicoMite 1)
	# The USB console calls tud_cdc_* from the main thread while stdio_usb runs
	# tud_task() from a background IRQ; both take TinyUSB's endpoint mutexes.
	# Route every caller of the three that claim an endpoint through wrappers
	# that run them with interrupts off (PicoMite.c, PICOMITE_CDC_WRAP).
	target_link_options(PicoMite PRIVATE
		"LINKER:--wrap=tud_cdc_n_read"
		"LINKER:--wrap=tud_cdc_n_write"
		"LINKER:--wrap=tud_cdc_n_write_flush"
	)
	target_compile_definitions(PicoMite PRIVATE PICOMITE_CDC_WRAP)
endif()

pico_enable_stdio_uart(PicoMite 0)
pico_add_extra_outputs(PicoMite)
pico_set_printf_implementation(PicoMite pico)

# Relocate the SDK's GPIO IRQ dispatcher (gpio_default_irq_handler) into RAM so
# GPIO interrupts don't pay XIP/flash latency on the way to PicoMite's callback
# (critical for IR / COUNT / FREQ / PS2 timing). Done by renaming that one
# function's section to .time_critical.* in the compiled SDK object, which the
# SDK linker script already copies to RAM - no fork of the SDK's gpio.c. A
# post-build assertion fails the build if it ever ends up back in flash.
add_custom_command(TARGET PicoMite PRE_LINK
	COMMAND ${CMAKE_COMMAND}
		-DOBJ_ROOT=${CMAKE_BINARY_DIR}/CMakeFiles/PicoMite.dir
		-DOBJCOPY=${CMAKE_OBJCOPY}
		-P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/relocate_gpio_irq_to_ram.cmake
	VERBATIM
	COMMENT "Relocating gpio_default_irq_handler into RAM (.time_critical)")
add_custom_command(TARGET PicoMite POST_BUILD
	COMMAND ${CMAKE_COMMAND}
		-DMAP_FILE=$<TARGET_FILE_DIR:PicoMite>/PicoMite.elf.map
		-P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/assert_gpio_irq_in_ram.cmake
	VERBATIM
	COMMENT "Verifying gpio_default_irq_handler is in RAM")

if(IS_RP2350)
	# double: 'pico' is the platform impl, which on RP2350 is DCP-backed
	#   (double_aeabi_dcp.S / double_sci_m33.S). There is NO 'pico_dcp' double
	#   variant - pico_set_double_implementation(... pico_dcp) links a
	#   non-existent -lpico_double_pico_dcp and the link fails. DCP is the only
	#   accelerated double path, so 'pico' IS the DCP one.
	# float: 'pico_vfp' -> single precision on the M33 FPU (pico_float_pico_vfp).
	pico_set_double_implementation(PicoMite pico)
	pico_set_float_implementation(PicoMite pico_vfp)
endif()

target_compile_definitions(PicoMite PRIVATE
	NDEBUG
	PICO_STDIO_USB_ENABLE_RESET_VIA_VENDOR_INTERFACE=0
	PICO_ADC_CLKDIV_ROUND_NEAREST
	# Raised from 64: gives the crystal more settle time before the SDK's
	# pre-main xosc_init() declares it stable. On the PicoCalc the Pico shares
	# VSYS with the rest of the device, so on battery the rail rises slowly
	# under the power-on inrush and a short startup count could lock the PLL on
	# an immature crystal. STARTUP.DELAY = ((XOSC_HZ/1000+128)/256)*MULT must be
	# < 8192 (xosc.c). For a 12 MHz xosc the base is 47, so the hard ceiling is
	# MULT < 174; here MULT ~= ms of startup delay, so 160 ~= 160 ms with margin.
	PICO_XOSC_STARTUP_DELAY_MULTIPLIER=160
	PICO_CLOCK_AJDUST_PERI_CLOCK_WITH_SYS_CLOCK
	PICO_FLASH_SIZE_BYTES=16777216
	PICO_CORE1_STACK_SIZE=0x00
	GCODE
)

# PICO_MALLOC_PANIC controls what the pico-sdk malloc wrappers do on failure.
# Non-network builds keep the SDK behaviour (panic) — it catches allocation
# bugs early. WiFi/TLS (WEB) builds set it to 0: lwIP uses libc malloc
# (MEM_LIBC_MALLOC=1) and is DESIGNED for malloc to return NULL on exhaustion,
# which it handles as back-pressure. Panicking instead turns a recoverable
# C-heap spike (the pbufs for encrypted TLS records during a large send on the
# small RP2040 heap) into an "Out of memory" crash. With 0, the failure returns
# NULL -> altcp_write returns ERR_MEM -> WEB TCP CLIENT WRITE drains and retries.
if(IS_WEB)
	target_compile_definitions(PicoMite PRIVATE PICO_MALLOC_PANIC=0)
else()
	target_compile_definitions(PicoMite PRIVATE PICO_MALLOC_PANIC=1)
endif()

target_compile_options(PicoMite PRIVATE
	-O2
	-Wall
)

if(USES_STRUCTS)
	target_compile_definitions(PicoMite PRIVATE STRUCTENABLED)
endif()

if(USES_FM)
	target_compile_definitions(PicoMite PRIVATE MMBASIC_FM)
endif()

if(USES_RAYCASTER)
	target_compile_definitions(PicoMite PRIVATE RAYCASTER)
endif()

if(IS_RP2350)
	target_compile_definitions(PicoMite PRIVATE
		rp2350
		PICO_USE_GPIO_COPROCESSOR=1
		PICO_FLASH_SPI_CLKDIV=4
		PICO_PIO_USE_GPIO_BASE
	)
endif()

if(IS_PICOMITE AND NOT IS_BT AND NOT IS_BTH AND NOT IS_PICOCALC AND NOT IS_WEBUSB)
	target_compile_definitions(PicoMite PRIVATE
		PICOMITE
		PICO_HEAP_SIZE=0x800
		GUICONTROLS
		PICO_CORE0_STACK_SIZE=0x2000
	)
endif()

if((IS_BT OR IS_BTH) AND NOT COMPILE STREQUAL "HDMIBTH" AND NOT IS_PC3)
	# IS_BT / IS_BTH each supply their own PICO_HEAP_SIZE / PICO_CORE0_STACK_SIZE
	# / GUICONTROLS below; PICOMITE is still defined here so the existing
	# PicoMite RP2350 code paths fire. Excluded for HDMIBTH because that
	# variant is a PICOMITEVGA build (HDMI scanout, framebuffer modes,
	# GUI controls) — defining PICOMITE alongside PICOMITEVGA double-
	# declares globals (USBenabled, ScrollStart, …) and breaks the build.
	target_compile_definitions(PicoMite PRIVATE PICOMITE)
endif()

if(IS_PICOMIN)
	target_compile_definitions(PicoMite PRIVATE
		PICOMITE
		PICO_HEAP_SIZE=0x800
		PICO_CORE0_STACK_SIZE=0x2000
		PICOMITEMIN
	)
endif()

if(IS_VGA)
	# PIO HDMI uses the VGA framebuffer ABI, not the HSTX graphics pipeline.
	if(COMPILE STREQUAL "M1P1HDMI" OR COMPILE STREQUAL "Z0P1HDMI")
		target_sources(PicoMite PRIVATE graphics/hdmi_pio_picomite.c
			graphics/hdmi_pio_mode1_transport.c graphics/hdmi_pio_mode1.c
			graphics/hdmi_pio_mode1_m0.S graphics/hdmi_pio_mode2_planar.c
			graphics/hdmi_pio_mode2_m0.S)
		pico_generate_pio_header(PicoMite ${CMAKE_CURRENT_LIST_DIR}/graphics/hdmi_pio_mode1.pio OUTPUT_DIR ${PM_PIO_HEADER_DIR})
		# Fast red/blue TMDS for all MODE 1 patterns; preserves RGB121,
		# but alternates the insignificant bit of expanded 8-bit samples.
		option(PM_HDMI_MODE1_FAST_RB "RP2040 MODE 1: balanced red/blue pairs" ON)
		target_compile_definitions(PicoMite PRIVATE PM_PIO_HDMI VGA_NEXTGEN
			MURMULATOR_M2_VGA222
			PM_HDMI_MODE1_FAST_RB=$<BOOL:${PM_HDMI_MODE1_FAST_RB}>)
		if(COMPILE STREQUAL "Z0P1HDMI")
			target_compile_definitions(PicoMite PRIVATE PM_PIO_HDMI_Z0 PM_PIO_HDMI_Z0P1)
		else()
			target_compile_definitions(PicoMite PRIVATE MURMULATOR_M1P1)
		endif()
	elseif(COMPILE STREQUAL "M1P2HDMI" OR COMPILE STREQUAL "Z0P2HDMI")
		target_sources(PicoMite PRIVATE graphics/hdmi_pio_picomite.c
			graphics/hdmi_pio_mode1_transport.c graphics/hdmi_pio_sio.c
			graphics/hdmi_pio_sio_m33.S)
		pico_generate_pio_header(PicoMite ${CMAKE_CURRENT_LIST_DIR}/graphics/hdmi_pio_mode1.pio OUTPUT_DIR ${PM_PIO_HEADER_DIR})
		target_compile_definitions(PicoMite PRIVATE PM_PIO_HDMI VGA_NEXTGEN
			MURMULATOR_M2_VGA222 MURMULATOR_RP2350_VGA222)
		if(COMPILE STREQUAL "Z0P2HDMI")
			target_compile_definitions(PicoMite PRIVATE PM_PIO_HDMI_Z0)
		else()
			target_compile_definitions(PicoMite PRIVATE MURMULATOR_M1P2)
		endif()
	elseif(COMPILE STREQUAL "M2P1VGA" OR COMPILE STREQUAL "M1P1VGA" OR COMPILE STREQUAL "M1P2VGA" OR
	   (COMPILE STREQUAL "M2P2VGA" AND M2P2_VGA_BITS STREQUAL "6"))
		target_sources(PicoMite PRIVATE graphics/vga_nextgen.c)
		target_compile_definitions(PicoMite PRIVATE VGA_NEXTGEN)
	else()
		target_sources(PicoMite PRIVATE graphics/VGA.c)
	endif()
	target_compile_definitions(PicoMite PRIVATE
		PICOMITEVGA
		PICO_HEAP_SIZE=0x800
		PICO_CORE0_STACK_SIZE=0x2000
	)
	# Mouse-driven GUI controls only on the RP2350 VGA builds —
	# RP2040 VGA is too tight on memory for the Ctrl[] heap reservation.
	if(IS_RP2350)
		target_compile_definitions(PicoMite PRIVATE GUICONTROLS)
	endif()
endif()

if(IS_HDMI)
	# HDMI/DVI core1 scanout split out of PicoMite.c (graphics/HDMI.c).
	target_sources(PicoMite PRIVATE graphics/HDMI.c)
	# HDMI is RP2350-only.
	# PICO_HEAP_SIZE / PICO_CORE0_STACK_SIZE are set per-variant below
	# — HDMIBTH and HDMIWEB need 0x4000 each like PICOMITEBT/BTH (cyw43
	# driver + async_context + libc/mbedtls allocations push past the
	# 0x800 / 0x2000 the bare HDMI builds use). HDMIWEB additionally runs
	# the USB host stack on core1, so it is excluded here and sets its own
	# budget in the IS_WEB block.
	target_compile_definitions(PicoMite PRIVATE
		PICOMITEVGA
		HDMI
		GUICONTROLS
	)
	if(NOT COMPILE STREQUAL "HDMIBTH" AND NOT IS_HDMIWEB AND NOT IS_PC3)
		target_compile_definitions(PicoMite PRIVATE
			PICO_HEAP_SIZE=0x800
			PICO_CORE0_STACK_SIZE=0x2000
		)
	endif()
	# HDMICUTDOWN = the reduced HDMI scanout pipeline shared by HDMIBTH and
	# HDMIWEB (96 KB framebuffer pool, limited resolution set, RGB332
	# R640x480x8 special mode). Defined as a global -D — NOT in
	# configuration.h — because AllCommands.h gates on it / on HDMI and is
	# included before configuration.h. The live no-reboot RESOLUTION switch
	# is no longer cut-down-only: the full HDMI/HDMIUSB builds get it too
	# (combined with a runtime clk_sys change between the per-resolution CPU
	# speeds). This is purely the display concern; the BLE-HID-host concern
	# stays gated on PICOMITEHDMIBTH so HDMIWEB does not pull in btstack.
	# HDMIUSBWIFI has the full one, as HDMIUSB: its TCP/IP and TLS are on the USB Wi-Fi adapter, and the RAM they took
	# here is the framebuffer's (Peter, 18 December 2026: "use the freed ram to revert to the full hdmi buffer").
	if(COMPILE STREQUAL "HDMIBTH" OR (IS_HDMIWEB AND NOT IS_USBWIFI))
		target_compile_definitions(PicoMite PRIVATE HDMICUTDOWN)
	endif()
endif()

# M2P1 VGA keeps the existing RP2040 PicoMiteVGA graphics pipeline;
# only the final scanline pixels are expanded to RGB222.
if(COMPILE STREQUAL "M2P1VGA")
	target_compile_definitions(PicoMite PRIVATE MURMULATOR_M2P1 MURMULATOR_M2_VGA222)
endif()

# M2P2 HDMI uses the standard HDMI firmware with factory pin defaults.
if(COMPILE STREQUAL "M2P2HDMI" OR COMPILE STREQUAL "M2P2HDMIUSB")
	target_compile_definitions(PicoMite PRIVATE MURMULATOR_M2P2)
endif()

if(COMPILE STREQUAL "M2P2VGA")
	target_compile_definitions(PicoMite PRIVATE MURMULATOR_M2P2 MURMULATOR_M2P2_VGA)
	if(M2P2_VGA_BITS STREQUAL "6")
		target_compile_definitions(PicoMite PRIVATE MURMULATOR_M2P2_VGA222 MURMULATOR_M2_VGA222 MURMULATOR_RP2350_VGA222)
	else()
		target_compile_definitions(PicoMite PRIVATE MURMULATOR_M2P2_VGA121)
	endif()
	message(STATUS "M2P2VGA: RGB121 framebuffer, ${M2P2_VGA_BITS}-bit output, HSYNC=GP18, VSYNC=GP19")
endif()

# Murmulator 1.x: the same RGB222 vga_nextgen scanout as M2P1VGA / M2P2VGA
# (MURMULATOR_M2_VGA222 = that scanout, whatever the board), on GP6..11
# (RGB222), GP12 (HSYNC) and GP13 (VSYNC). MURMULATOR_RP2350_VGA222 = the
# RP2350 build of it (378 MHz, core1 lockout around Flash writes).
if(COMPILE STREQUAL "M1P1VGA")
	target_compile_definitions(PicoMite PRIVATE MURMULATOR_M1P1 MURMULATOR_M2_VGA222)
endif()

if(COMPILE STREQUAL "M1P2VGA")
	target_compile_definitions(PicoMite PRIVATE MURMULATOR_M1P2 MURMULATOR_M2_VGA222 MURMULATOR_RP2350_VGA222)
	message(STATUS "M1P2VGA: RGB121 framebuffer, 6-bit output GP6..11, HSYNC=GP12, VSYNC=GP13")
endif()

if(COMPILE STREQUAL "HDMIBTH")
	# HDMIBTH = HDMIUSB + BLE HID host (Bluetooth keyboard + heartbeat
	# LED on the CYW43 chip). HDMIBTH is in BTH_VARIANTS so IS_BTH
	# fires — that block pulls in BTKeyboard.c, links pico_btstack_ble /
	# pico_btstack_cyw43 / pico_cyw43_arch_poll, and sets the shared
	# defines (CYW43_ENABLE_BLUETOOTH, CYW43_PIO_CLOCK_DIV_DYNAMIC,
	# heap=0x4000, stack=0x4000, GUICONTROLS). This block only adds
	# the HDMIBTH-specific identity.
	target_compile_definitions(PicoMite PRIVATE
		PICOMITEHDMIBTH
		CYW43_HOST_NAME="PicoMiteHDMIBTH"
	)
endif()

if(IS_PC3)
	# PC3 (experiment): both hybrids' identity markers, so every HDMIWEB gate
	# (WiFi on an HDMI build) and every HDMIBTH gate (Bluetooth host on an HDMI
	# build) applies, plus its own marker for the few places the two collide
	# (the configuration.h budget, MES_SIGNON, MM.DEVICE$, the cyw43 init).
	# IS_BTH supplies the heap/stack budget (0x4000/0x4000) and the BT defines;
	# IS_WEB supplies PICOMITEWEB and the lwIP poll backend.
	target_compile_definitions(PicoMite PRIVATE
		PICOMITEHDMIBTH
		PICOMITEHDMIWEB
		PICOMITEPC3
		CYW43_HOST_NAME="PicoMitePC3"
	)
	# The USB Wi-Fi adapter (usbwifi/: a Pico W or Pico 2 W running usbwifi/dongle) as the WiFi of a board without the
	# radio chip: a Pico Computer 2 or the Olimex RP2350pc, which the platform names (PC3_HAS_CHIP), so that each is
	# "effectively a real PC3" (Peter, 18 December 2026). The adapter's driver (net/USBWiFi.c, USBWIFI_DUAL) is beside
	# lwIP, mbedTLS and the chip's driver: its stand-ins are named uw_... (net/usbwifi_names.h), and each call reaches
	# them or the real one by the linker's --wrap (net/uw_dispatch.c) as radioready says (2: the adapter). Its state is
	# laid over lwIP's PBUF_POOL, the chip's, which nothing else uses on those boards: no RAM of its own (and the look
	# 5 s after the start is made from the USB task, not from the poll in RAM). FLASH_TARGET_OFFSET went up 16 KB for it
	# (configuration.h). Bluetooth on those boards is a USB dongle's (input/USBBluetooth.c), as it already was.
	target_compile_definitions(PicoMite PRIVATE USBWIFI_DUAL USBWIFI_HOST)
	target_sources(PicoMite PRIVATE net/USBWiFi.c net/uw_dispatch.c)
	foreach(fn IN ITEMS tcp_new_ip_type tcp_new tcp_arg tcp_recv tcp_sent tcp_err tcp_poll tcp_accept tcp_setprio
	        tcp_bind tcp_listen_with_backlog_and_err tcp_listen_with_backlog tcp_connect tcp_write tcp_output tcp_recved
	        tcp_close tcp_shutdown tcp_abort tcp_tcp_get_tcp_addrinfo udp_new_ip_type udp_new udp_bind udp_connect
	        udp_disconnect udp_recv udp_sendto udp_send udp_remove raw_new raw_bind raw_recv raw_sendto raw_remove
	        dns_gethostbyname dns_getserver dns_setserver netif_set_addr dhcp_start dhcp_stop altcp_tls_free_config
	        altcp_tls_create_config_client altcp_tls_wrap altcp_tls_context mbedtls_ssl_set_hostname
	        mbedtls_ssl_conf_authmode cyw43_arch_init cyw43_arch_init_with_country cyw43_arch_deinit
	        cyw43_arch_enable_sta_mode cyw43_arch_disable_sta_mode cyw43_arch_wifi_connect_timeout_ms
	        cyw43_arch_gpio_put cyw43_arch_gpio_get cyw43_wifi_pm cyw43_wifi_link_status cyw43_tcpip_link_status
	        cyw43_wifi_leave cyw43_wifi_get_rssi cyw43_ioctl cyw43_wifi_scan cyw43_thread_enter cyw43_thread_exit)
		target_link_options(PicoMite PRIVATE "LINKER:--wrap=${fn}")
	endforeach()
endif()

if(IS_WEB)
	# Common WiFi/lwIP defines for every WEB variant (WEB, WEBRP2350, HDMIWEB).
	# PICO_CYW43_ARCH_POLL = the lwIP poll backend (pumped from core0 in
	# ProcessWeb); CYW43_PIO_CLOCK_DIV_DYNAMIC lets the SPI link scale with
	# clk_sys. Per-variant heap/stack/host-name follow.
	target_compile_definitions(PicoMite PRIVATE
		PICOMITEWEB
		PICO_CYW43_ARCH_POLL
		CYW43_PIO_CLOCK_DIV_DYNAMIC=1
	)
	if(NOT IS_PC3)
		# (PC3 takes the Bluetooth host builds' 0x4000/0x4000 from the IS_BTH block)
		target_compile_definitions(PicoMite PRIVATE
			PICO_HEAP_SIZE=0x2800
			PICO_CORE0_STACK_SIZE=0x2000
		)
	endif()
	if((IS_WEBRP2350 OR IS_HDMIWEB OR IS_PICOCALC OR IS_WEBUSB) AND NOT IS_USBWIFI)
		# OPTION CYW43 PINS: the radio's pins are set at run time
		# (cyw43_set_pins_wl, InitCYW43PIO). The RP2040 WebMite keeps them fixed.
		target_compile_definitions(PicoMite PRIVATE CYW43_PIN_WL_DYNAMIC=1)
	endif()
	if(IS_HDMIWEB)
		# HDMIWEB = HDMIUSB display + USB host stack + WebMite WiFi/lwIP/TLS,
		# no Bluetooth. PICOMITEHDMIWEB is the identity marker that disambiguates
		# the spots where PICOMITEVGA and PICOMITEWEB both apply (MES_SIGNON, the
		# configuration.h memory/CPU budget).
		#
		# Heap/stack = 0x4000/0x4000 (16 KB each). NOTE: in this linker script
		# these values mainly drive the GetHighestHexAddress fit check; the real
		# core0 stack grows from __StackTop down through SCRATCH into main RAM and
		# the C heap grows up from BSS, so the two meet in the gap above bss_end.
		# Keeping the budget at 0x4000/0x4000 (and HEAP_MEMORY_SIZE at 136 KB in
		# configuration.h) preserves that gap so a deep mbedtls TLS handshake
		# stack does not collide with the C heap. A trial at 0x2C00/0x3400 +
		# 144 KB MMBasic heap shrank the gap by 8 KB and hung mid-handshake.
		target_compile_definitions(PicoMite PRIVATE PICOMITEHDMIWEB)
		if(IS_USBWIFI)
			# HDMIUSBWIFI (PICOMITEUSBWIFI: the Pico Computers' build, its board set up at the first boot)
			target_compile_definitions(PicoMite PRIVATE PICOMITEUSBWIFI CYW43_HOST_NAME="PicoMiteHDMIUSBWEB")
			# TinyUSB's interrupt path in the SRAM: the adapter's bulk IN must not wait on the XIP cache, which a loadable
			# program running from the PSRAM shares with the firmware (Peter: "anything time critical should be" in RAM)
			target_compile_definitions(PicoMite PRIVATE PICO_RP2040_USB_FAST_IRQ=1)
		else()
			target_compile_definitions(PicoMite PRIVATE CYW43_HOST_NAME="PicoMiteHDMIWEB")
		endif()
	elseif(NOT IS_PC3 AND NOT IS_PICOCALC AND NOT IS_WEBUSB)
		target_compile_definitions(PicoMite PRIVATE
			CYW43_HOST_NAME="WebMite"
		)
	endif()
endif()

if(IS_USBWIFI)
	# USBWIFI: the network on a USB Wi-Fi adapter, no CYW43 on the board (HDMIUSBWIFI, PICOUSBRP2350):
	# usbwifi/host/pico/cyw43_arch.h stands in for pico-sdk's, ahead of it
	target_compile_definitions(PicoMite PRIVATE USBWIFI USBWIFI_HOST)
	target_include_directories(PicoMite BEFORE PRIVATE ${CMAKE_CURRENT_LIST_DIR}/usbwifi/host)
	target_sources(PicoMite PRIVATE net/USBWiFi.c)
endif()

if(USES_USB_HOST)
	target_compile_definitions(PicoMite PRIVATE USBKEYBOARD)
elseif(IS_BT)
	# Bluetooth console build — no USB CDC, no TinyUSB CDC config.
else()
	target_compile_definitions(PicoMite PRIVATE
		PICO_STDIO_USB_TASK_INTERVAL_US=1000
		CFG_TUD_CDC_RX_BUFSIZE=256
		CFG_TUD_CDC_TX_BUFSIZE=256
		CFG_TUD_CDC_EP_BUFSIZE=256
	)
endif()

if(IS_WEBRP2350)
	target_compile_definitions(PicoMite PRIVATE GUICONTROLS)
endif()

if(IS_PICOCALC)
	# PicoMitePicoCalc: PICOMITE for the PicoMite RP2350's display code paths (as the Bluetooth builds define it),
	# PICOMITEPICOCALC for the places where it and PICOMITEWEB meet (the configuration.h budget, MES_SIGNON,
	# MM.DEVICE$). The IS_WEB block gives PICOMITEWEB and the heap and stack (0x2800/0x2000).
	target_compile_definitions(PicoMite PRIVATE
		PICOMITE
		PICOMITEPICOCALC
		GUICONTROLS
		CYW43_HOST_NAME="PicoMitePicoCalc"
	)
endif()

if(IS_WEBUSB)
	# WebMite USB RP2350: PICOMITE for the PicoMite RP2350's display code paths (as the PicoCalc build), PICOMITEWEBUSB
	# for the places where PICOMITE, PICOMITEWEB and USBKEYBOARD meet (the configuration.h budget, MES_SIGNON,
	# MM.DEVICE$, the option struct). The IS_WEB block gives PICOMITEWEB and the heap and stack (0x2800/0x2000, as
	# HDMIWEB, which has the USB host as well), and the USB host list USBKEYBOARD.
	target_compile_definitions(PicoMite PRIVATE
		PICOMITE
		PICOMITEWEBUSB
		GUICONTROLS
	)
	if(IS_USBWIFI) # (PICOUSBRP2350: the WiFi on a USB adapter)
		target_compile_definitions(PicoMite PRIVATE CYW43_HOST_NAME="PicoMiteUSB")
	else()
		target_compile_definitions(PicoMite PRIVATE CYW43_HOST_NAME="WebMiteUSB")
	endif()
endif()

if(IS_BT)
	# PICOMITEBT defines:
	# - PICOMITE: reuse the existing PicoMite RP2350 code paths
	# - PICOMITEBT: gate the BT-specific code blocks
	# - CYW43_ENABLE_BLUETOOTH=1: tells the cyw43 driver to load BT firmware
	# - CYW43_PIO_CLOCK_DIV_DYNAMIC=1: lets us call
	#       cyw43_set_pio_clkdiv_int_frac8() to scale the SPI link with
	#       clk_sys (same as WEB does).
	target_compile_definitions(PicoMite PRIVATE
		PICOMITEBT
		CYW43_ENABLE_BLUETOOTH=1
		CYW43_PIO_CLOCK_DIV_DYNAMIC=1
		CYW43_PIN_WL_DYNAMIC=1 # OPTION CYW43 PINS
		CYW43_HOST_NAME="PicoMiteBT"
		# 16 KB each for heap and stack — matches WEB build. Adequate
		# given the MIN_CPU=200 MHz floor set in configuration.h
		# (below ~150 MHz the BLE stack call depth + IRQ stacking
		# can overflow these budgets under sustained bidirectional
		# AutoSave traffic).
		PICO_HEAP_SIZE=0x4000
		PICO_CORE0_STACK_SIZE=0x4000
		GUICONTROLS
	)
	# btstack_config.h lives in bluetooth/ (the btstack library includes it
	# by bare name, so that dir must be on the include path for BT builds).
	target_include_directories(PicoMite PRIVATE ${CMAKE_CURRENT_LIST_DIR}/bluetooth)
endif()

if(IS_BTH)
	# BTH = PicoMite-style build + BLE HID host. Shared defines below
	# apply to all BTH variants (currently PICOBTHRP2350 and HDMIBTH).
	target_compile_definitions(PicoMite PRIVATE
		CYW43_ENABLE_BLUETOOTH=1
		CYW43_PIO_CLOCK_DIV_DYNAMIC=1
		CYW43_PIN_WL_DYNAMIC=1 # OPTION CYW43 PINS
		PICO_HEAP_SIZE=0x4000
		PICO_CORE0_STACK_SIZE=0x4000
		GUICONTROLS
		# dual-mode btstack: Classic for the A2DP speaker link
		ENABLE_CLASSIC=1
	)
	# btstack_config.h lives in bluetooth/ (the btstack library includes it
	# by bare name, so that dir must be on the include path for BT builds).
	target_include_directories(PicoMite PRIVATE ${CMAKE_CURRENT_LIST_DIR}/bluetooth)

	# PICOMITEBTH-specific build identity: keep this gated so HDMIBTH
	# does NOT get the PICOMITEBTH define (HDMIBTH has its own marker
	# PICOMITEHDMIBTH and signon banner, and the two MES_SIGNON
	# definitions would collide if both fired).
	if(COMPILE STREQUAL "PICOBTHRP2350")
		target_compile_definitions(PicoMite PRIVATE
			PICOMITEBTH
			CYW43_HOST_NAME="PicoMiteBTH"
		)
	endif()
endif()

target_link_options(PicoMite PRIVATE
	"LINKER:--wrap=gpio_default_irq_handler"
)

target_link_libraries(PicoMite
	pico_stdlib
	hardware_flash
	hardware_irq
	hardware_adc
	hardware_pwm
	hardware_i2c
	hardware_spi
	hardware_dma
	hardware_exception
	hardware_pio
)

if(USES_USB_HOST)
	target_link_libraries(PicoMite
		tinyusb_host
		tinyusb_board
		pico_multicore
	)
endif()

if(USES_PICO_MULTICORE)
	target_link_libraries(PicoMite pico_multicore)
endif()

if(USES_PICO_RAND)
	target_link_libraries(PicoMite pico_rand)
endif()

if(IS_USBWIFI)
	# Part of lwIP: TCP/IP is on the USB Wi-Fi adapter (usbwifi/README.md), and net/USBWiFi.c does tcp_*, udp_*, raw_*,
	# dns_* and dhcp_* by messages to it, and TLS too (altcp_tls). Here only lwIP's buffers, timers and altcp.
	target_link_libraries(PicoMite pico_lwip_arch pico_lwip_core_headers)
	target_sources(PicoMite PRIVATE
		${PICO_LWIP_PATH}/src/core/def.c
		${PICO_LWIP_PATH}/src/core/inet_chksum.c
		${PICO_LWIP_PATH}/src/core/mem.c
		${PICO_LWIP_PATH}/src/core/memp.c
		${PICO_LWIP_PATH}/src/core/pbuf.c
		${PICO_LWIP_PATH}/src/core/stats.c
		${PICO_LWIP_PATH}/src/core/altcp.c
		${PICO_LWIP_PATH}/src/core/altcp_alloc.c
		${PICO_LWIP_PATH}/src/core/altcp_tcp.c
		${PICO_LWIP_PATH}/src/core/timeouts.c
		${PICO_LWIP_PATH}/src/core/ipv4/ip4_addr.c
	)
	target_compile_definitions(PicoMite PRIVATE CYW43_LWIP=1)
	target_link_options(PicoMite PRIVATE
		"LINKER:--wrap=cyw43_arch_poll"
		"LINKER:--wrap=cyw43_cb_process_ethernet"
	)
elseif(IS_WEB)
	target_link_libraries(PicoMite pico_cyw43_arch_lwip_poll)
	# WebInCallback set for as long as any poll runs or a packet is being handed to lwIP (net/WiFi.c)
	target_link_options(PicoMite PRIVATE
		"LINKER:--wrap=cyw43_arch_poll"
		"LINKER:--wrap=cyw43_cb_process_ethernet"
	)
endif()

if(IS_BT)
	# Polled cyw43 + btstack, like the WiFi and BTH builds:
	# pico_cyw43_arch_poll runs the async_context only when ProcessBT()
	# (bt_console_process) or the console paths call cyw43_arch_poll. The
	# SDK only provides it when the pico_lwip target exists, which it does
	# here; CYW43_LWIP=0 because arch_poll otherwise assumes lwIP. The old
	# pico_cyw43_arch_none (threadsafe_background) backend's low-priority
	# IRQ starved the main loop, so I2S audio stalled.
	# We supply our own hal_flash_bank (BTConsole.c) backed by Option
	# struct, so pico_btstack_flash_bank is not required.
	target_link_libraries(PicoMite
		pico_btstack_ble
		pico_btstack_cyw43
		pico_cyw43_arch_poll
	)
	target_compile_definitions(PicoMite PRIVATE CYW43_LWIP=0)
	# The SDK's default TLV bank is inside the A: drive; BTConsole.c hands
	# btstack_cyw43_init() the Option-backed store instead.
	target_link_options(PicoMite PRIVATE
		"LINKER:--wrap=pico_flash_bank_instance"
	)
endif()

if(IS_BTH)
	# Polled cyw43 + btstack, like the WiFi builds: pico_cyw43_arch_poll
	# runs the async_context only when ProcessBT() (= bt_keyboard_poll)
	# calls cyw43_arch_poll from the ProcessWeb sites. The background-IRQ
	# backend (pico_cyw43_arch_none / threadsafe_background) was dropped:
	# its low-priority IRQ re-fired tens of thousands of times a second and
	# starved the main loop, so I2S audio warbled. CYW43_LWIP=0 because
	# arch_poll otherwise assumes lwIP (arch_none used to set it).
	# BLE-central (HOG) reuses pico_btstack_ble; Bluetooth Classic HID
	# host would additionally need pico_btstack_classic, deferred until
	# basic HOG works.
	target_link_libraries(PicoMite
		pico_btstack_ble
		pico_btstack_cyw43
		pico_cyw43_arch_poll
		pico_btstack_sbc_encoder
	)
	if(NOT IS_PC3)
		# (PC3 has lwIP: pico_cyw43_arch_lwip_poll from the IS_WEB block sets CYW43_LWIP=1)
		target_compile_definitions(PicoMite PRIVATE CYW43_LWIP=0)
	endif()
	# The SDK's default TLV bank is inside the A: drive; BTKeyboard.c hands
	# btstack_cyw43_init() the Option-backed store instead.
	target_link_options(PicoMite PRIVATE
		"LINKER:--wrap=pico_flash_bank_instance"
	)
endif()

# TLS support (mbedtls + lwIP altcp_tls glue) for every WiFi (WEB) variant:
# WEBRP2350 / HDMIWEB (RP2350) and WEB (RP2040 WebMite). The mbedtls handshake
# working set is allocated from the MMBasic heap (MBEDTLS_PLATFORM_CALLOC_MACRO),
# not static RAM — the static footprint is ~140 bytes with the AES tables in ROM
# (MBEDTLS_AES_ROM_TABLES). RP2040 has no PSRAM fallback and an 88 KB heap, so it
# uses a smaller TLS record buffer (set below) and software SHA/AES (no rp2350
# hardware-accel ALTs are enabled in mbedtls_config.h). Entropy is get_rand_64()
# (pico_rand: ROSC on RP2040, TRNG on RP2350), pulled in by pico_mbedtls.
if(IS_WEB)
	if(IS_USBWIFI)
		# TLS is on the USB Wi-Fi adapter (usbwifi/README.md): here only mbedTLS's headers, for the altcp_tls and mbedTLS
		# calls net/USBWiFi.c stands in for
		target_link_libraries(PicoMite pico_mbedtls_headers)
	else()
		target_link_libraries(PicoMite
			pico_lwip_mbedtls
			pico_mbedtls
		)
	endif()
	# TLS record input buffer: 16 KB on RP2350 (PSRAM-backed heap) to accept
	# large cert chains; 8 KB on RP2040 to fit the no-PSRAM 88 KB heap — ample
	# for Gmail/SMTP2GO certs (~4-6.5 KB). mbedtls_config.h #ifndef-guards its
	# default so this command-line value wins without a redefine warning.
	if(IS_RP2350)
		target_compile_definitions(PicoMite PRIVATE MBEDTLS_SSL_IN_CONTENT_LEN=16384)
	else()
		target_compile_definitions(PicoMite PRIVATE MBEDTLS_SSL_IN_CONTENT_LEN=8192)
	endif()
	# PICOMITEWEB_TLS gates the LWIP_ALTCP_TLS defines in lwipopts.h. lwIP
	# sources (including altcp_tls_mbedtls.c which pico_lwip_mbedtls pulls
	# into PicoMite via INTERFACE sources) are compiled with PicoMite's
	# PRIVATE flags, so set it here too — not only in configuration.h, which
	# isn't included by lwIP TUs.
	target_compile_definitions(PicoMite PRIVATE PICOMITEWEB_TLS)
	# pico-sdk sets MBEDTLS_CONFIG_FILE on pico_mbedtls_headers INTERFACE
	# (pointing at the sdk default). That definition reaches PicoMite via
	# both pico_mbedtls and pico_lwip_mbedtls -> pico_mbedtls_headers, and
	# our additional definition produces the "redefined" warning. Strip
	# pico-sdk's value from pico_mbedtls_headers, then install ours.
	foreach(_tls_target pico_mbedtls_headers pico_mbedtls pico_lwip_mbedtls)
		if(TARGET ${_tls_target})
			get_target_property(_defs ${_tls_target} INTERFACE_COMPILE_DEFINITIONS)
			if(_defs)
				list(FILTER _defs EXCLUDE REGEX "^MBEDTLS_CONFIG_FILE=")
				set_property(TARGET ${_tls_target} PROPERTY INTERFACE_COMPILE_DEFINITIONS "${_defs}")
			endif()
		endif()
	endforeach()
	target_compile_definitions(pico_mbedtls_headers INTERFACE
		MBEDTLS_CONFIG_FILE="${CMAKE_CURRENT_LIST_DIR}/net/mbedtls_config.h"
	)
endif()

# Emit build_limits.txt containing the resolved per-variant memory limits.
# Consumed by GetHighestHexAddress.py to verify the .uf2 fits within
# FLASH_TARGET_OFFSET and that BSS+heap+stack fits in RAM. Values are pulled
# directly from PicoMite's COMPILE_DEFINITIONS so they cannot drift from
# what was actually compiled in.
get_target_property(_fw_defs PicoMite COMPILE_DEFINITIONS)
set(FW_PICO_HEAP_SIZE "")
set(FW_PICO_CORE0_STACK_SIZE "")
foreach(_def ${_fw_defs})
	if(_def MATCHES "^PICO_HEAP_SIZE=(.+)$")
		set(FW_PICO_HEAP_SIZE "${CMAKE_MATCH_1}")
	elseif(_def MATCHES "^PICO_CORE0_STACK_SIZE=(.+)$")
		set(FW_PICO_CORE0_STACK_SIZE "${CMAKE_MATCH_1}")
	endif()
endforeach()
# Stack top = top of SCRATCH_Y in the pico-sdk default linker script
# (__StackTop = ORIGIN(SCRATCH_Y) + LENGTH(SCRATCH_Y)). Stack grows downward
# from there through SCRATCH_Y, SCRATCH_X (free because PICO_CORE1_STACK_SIZE=0),
# and into main RAM if it spills further. The collision-with-heap check is
# therefore against STACK_TOP, not against RAM_END.
if(IS_RP2350)
	set(FW_STACK_TOP 0x20082000)  # 512 KB RAM + 4 KB SCRATCH_X + 4 KB SCRATCH_Y
else()
	set(FW_STACK_TOP 0x20042000)  # 256 KB RAM + 4 KB SCRATCH_X + 4 KB SCRATCH_Y
endif()
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/build_limits.txt
"COMPILE=${COMPILE}
PICO_HEAP_SIZE=${FW_PICO_HEAP_SIZE}
PICO_CORE0_STACK_SIZE=${FW_PICO_CORE0_STACK_SIZE}
STACK_TOP=${FW_STACK_TOP}
FLASH_BASE=0x10000000
")
