#---------------------------------------------------------------------------------
# K-Race 2001 Remaster — Nintendo Switch (NX) Makefile (Pure libnx, Zero Portlibs)
#   make               -> K-Race_2001_VietHoa_NX.nro (Vietnamese Edition)
#   make LANG_MODE=en  -> K-Race_2001_English_NX.nro (English Edition)
#   make all_editions  -> Builds BOTH independent .nro editions!
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=/opt/devkitpro")
endif

LANG_MODE ?= vi

ifeq ($(LANG_MODE),en)
	TARGET      := K-Race_2001_English_NX
	APP_TITLE   := K-Race 2001 Remaster
	APP_ICON    := $(CURDIR)/icon_en.jpg
	ROMFS       := romfs_en
else
	TARGET      := K-Race_2001_VietHoa_NX
	APP_TITLE   := K-Race 2001 Viet Hoa
	APP_ICON    := $(CURDIR)/icon_vi.jpg
	ROMFS       := romfs_vi
endif

TOPDIR ?= $(CURDIR)
include $(DEVKITPRO)/libnx/switch_rules

APP_AUTHOR  := Bonano
APP_VERSION := 1.1.1

BUILD       := build_$(LANG_MODE)
SOURCES     := src
DATA        :=
INCLUDES    := src

ARCH        := -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE
CFLAGS      := -g -Wall -Wextra -O2 -ffunction-sections $(ARCH) $(DEFINES) $(INCLUDE) -D__SWITCH__
CXXFLAGS    := $(CFLAGS) -fno-rtti -fno-exceptions
ASFLAGS     := -g $(ARCH)
LDFLAGS     := -specs=$(DEVKITPRO)/libnx/switch.specs -g $(ARCH) -Wl,-Map,$(notdir $*.map)
LIBS        := -lnx -lm
LIBDIRS     := $(LIBNX)

ifneq ($(BUILD),$(notdir $(CURDIR)))

export OUTPUT   := $(CURDIR)/$(TARGET)
export TOPDIR   := $(CURDIR)
export VPATH    := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir))
export DEPSDIR  := $(CURDIR)/$(BUILD)

CFILES          := z80.c ay8910.c lzhuf.c krace_hw.c main_switch.c
OFILES          := $(CFILES:.c=.o)

export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                   $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                   -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)
export BUILD_EXEFS_SRC := $(TOPDIR)/$(EXEFS_SRC)

ifeq ($(strip $(ICON)),)
	icons := $(wildcard $(APP_ICON))
	ifneq (,$(findstring $(APP_ICON),$(icons)))
		export APP_ICON := $(APP_ICON)
	endif
endif

export OFILES_BIN :=
export OFILES_SRC := $(OFILES)
export OFILES     := $(OFILES_BIN) $(OFILES_SRC)

.PHONY: $(BUILD) clean all_editions

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

all_editions:
	@$(MAKE) --no-print-directory LANG_MODE=vi
	@$(MAKE) --no-print-directory LANG_MODE=en

clean:
	@rm -fr build_vi build_en K-Race_2001_*_NX.nro K-Race_2001_*_NX.elf K-Race_2001_*_NX.nacp K-Race_2001_*_NX.nso

else

DEPENDS := $(OFILES:.o=.d)
$(OUTPUT).nro: $(OUTPUT).elf $(OUTPUT).nacp
$(OUTPUT).elf: $(OFILES)
-include $(DEPENDS)

endif
