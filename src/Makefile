#
# Makefile
#

CIRCLE_STDLIB_DIR = ../circle-stdlib
YMFM_DIR = ../ymfm/src
YM2414_LLE_DIR = ../YM2414-LLE
CMSIS_DIR = ../CMSIS_5/CMSIS

OBJS = main.o kernel.o minidexed.o config.o userinterface.o uimenu.o \
       mididevice.o midikeyboard.o serialmididevice.o pckeyboard.o \
       tx81zsysex.o tx81zvoice.o tx81zvoiceext.o tx81zperformance.o tx81zopzdriver.o tx81zengine.o performanceconfig.o perftimer.o \
       effect_platervbstereo.o uibuttons.o midipin.o \
       arm_float_to_q23.o arm_scale_zip_f32.o \
       net/ftpdaemon.o net/ftpworker.o net/applemidi.o net/udpmidi.o net/mdnspublisher.o udpmididevice.o

EXTRACLEAN = $(OBJS) $(OBJS:.o=.d)

OPTIMIZE = -O3

OBJS += $(YMFM_DIR)/ymfm_opz.o tx81zopz.o tx81zlle.o $(YM2414_LLE_DIR)/opz_lle.o
CMSIS_DSP_OBJS = $(CMSIS_DIR)/DSP/Source/BasicMathFunctions/arm_add_f32.o \
                 $(CMSIS_DIR)/DSP/Source/BasicMathFunctions/arm_scale_f32.o \
                 $(CMSIS_DIR)/DSP/Source/SupportFunctions/arm_fill_f32.o
OBJS += $(CMSIS_DSP_OBJS)
EXTRACLEAN += $(CMSIS_DSP_OBJS) $(CMSIS_DSP_OBJS:.o=.d)

INCLUDE += -I . -I $(YMFM_DIR) -I $(YM2414_LLE_DIR) -I $(CMSIS_DIR)/DSP/Include -I $(CMSIS_DIR)/Core/Include

include ./Rules.mk
