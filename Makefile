#---------------------------------------------------------------------------------
# th06ds - Touhou 06 (Embodiment of Scarlet Devil) for Nintendo DS
#---------------------------------------------------------------------------------
.SUFFIXES:

ifeq ($(strip $(DEVKITARM)),)
$(error "Please set DEVKITARM in your environment. export DEVKITARM=<path to>devkitARM")
endif

include $(DEVKITARM)/ds_rules

TARGET   := th06ds
BUILD    := build
SOURCES  := src src/platform src/zun
INCLUDES := include src
DATA     :=
NITRODATA := nitrofiles

# Game title shown in the DS menu / by homebrew launchers.
# Exported from the top-level invocation only: $(CURDIR) changes once make
# re-enters itself inside $(BUILD), which would break the icon path.
export GAME_TITLE    := TOUHOU 06 EoSD
export GAME_SUBTITLE := NDS port
export GAME_AUTHOR   := ZUN / th06 decomp
ifneq ($(BUILD),$(notdir $(CURDIR)))
export GAME_ICON     := $(CURDIR)/resources/icon.bmp
endif

#---------------------------------------------------------------------------------
# code generation
#   -O2 for speed; the ARM946E-S has no FPU and a tiny cache, so we keep
#   everything ARM (not thumb) in the hot paths and let -mthumb handle the rest.
#---------------------------------------------------------------------------------
ARCH  := -march=armv5te -mtune=arm946e-s

CFLAGS := -g -Wall -Wno-unused-function -O2 \
          -fomit-frame-pointer -ffunction-sections -fdata-sections \
          -fno-strict-aliasing $(ARCH) $(INCLUDE) -DARM9

CXXFLAGS := $(CFLAGS) -std=gnu++17 -fno-rtti -fno-exceptions -fno-threadsafe-statics

ASFLAGS  := -g $(ARCH)
LDFLAGS   = -specs=ds_arm9.specs -g $(ARCH) -Wl,--gc-sections -Wl,-Map,$(notdir $*.map)

LIBS    := -lfilesystem -lfat -lnds9
LIBDIRS := $(LIBNDS)

#---------------------------------------------------------------------------------
ifneq ($(BUILD),$(notdir $(CURDIR)))
#---------------------------------------------------------------------------------

export OUTPUT  := $(CURDIR)/$(TARGET)
export VPATH   := $(foreach dir,$(SOURCES),$(CURDIR)/$(dir)) \
                  $(foreach dir,$(DATA),$(CURDIR)/$(dir))
export DEPSDIR := $(CURDIR)/$(BUILD)

CFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.c)))
CPPFILES := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.cpp)))
SFILES   := $(foreach dir,$(SOURCES),$(notdir $(wildcard $(dir)/*.s)))
BINFILES := $(foreach dir,$(DATA),$(notdir $(wildcard $(dir)/*.*)))

export LD := $(CXX)

export OFILES_BIN := $(addsuffix .o,$(BINFILES))
export OFILES_SRC := $(CPPFILES:.cpp=.o) $(CFILES:.c=.o) $(SFILES:.s=.o)
export OFILES     := $(OFILES_BIN) $(OFILES_SRC)
export HFILES     := $(addsuffix .h,$(subst .,_,$(BINFILES)))

export INCLUDE  := $(foreach dir,$(INCLUDES),-I$(CURDIR)/$(dir)) \
                   $(foreach dir,$(LIBDIRS),-I$(dir)/include) \
                   -I$(CURDIR)/$(BUILD)
export LIBPATHS := $(foreach dir,$(LIBDIRS),-L$(dir)/lib)

ifneq ($(strip $(NITRODATA)),)
	export NITRO_FILES := $(CURDIR)/$(NITRODATA)
endif

.PHONY: $(BUILD) clean all

all: $(BUILD)

$(BUILD):
	@[ -d $@ ] || mkdir -p $@
	@$(MAKE) --no-print-directory -C $(BUILD) -f $(CURDIR)/Makefile

clean:
	@echo clean ...
	@rm -fr $(BUILD) $(TARGET).elf $(TARGET).nds

#---------------------------------------------------------------------------------
else

DEPENDS := $(OFILES:.o=.d)

$(OUTPUT).nds : $(OUTPUT).elf $(NITRO_FILES)
$(OUTPUT).elf : $(OFILES)

$(OFILES_SRC) : $(HFILES)

%.bin.o %_bin.h : %.bin
	@echo $(notdir $<)
	@$(bin2o)

-include $(DEPENDS)

endif
