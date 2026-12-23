#
# Makefile
#

CIRCLE_STDLIB_DIR = ../circle-stdlib
SYNTH_DEXED_DIR = ../Synth_Dexed/src
CMSIS_DIR = ../CMSIS_5/CMSIS
YMFM_DIR = ../ymfm/src
YM2414_LLE_DIR = ../YM2414-LLE

OBJS = main.o kernel.o minidexed.o config.o userinterface.o uimenu.o \
       mididevice.o midikeyboard.o serialmididevice.o pckeyboard.o \
       sysexfileloader.o tx81zsysex.o tx81zvoice.o tx81zperformance.o tx81zopzdriver.o tx81zengine.o performanceconfig.o perftimer.o \
       effect_platervbstereo.o uibuttons.o midipin.o \
       arm_float_to_q23.o arm_scale_zip_f32.o \
       net/ftpdaemon.o net/ftpworker.o net/applemidi.o net/udpmidi.o net/mdnspublisher.o udpmididevice.o

EXTRACLEAN = $(OBJS) $(OBJS:.o=.d)

OPTIMIZE = -O3

OBJS += $(YMFM_DIR)/ymfm_opz.o tx81zopz.o tx81zlle.o $(YM2414_LLE_DIR)/opz_lle.o
INCLUDE += -I $(YMFM_DIR) -I $(YM2414_LLE_DIR)

include ./Synth_Dexed.mk
include ./Rules.mk
