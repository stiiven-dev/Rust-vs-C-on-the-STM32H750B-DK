# C benchmark build.   make                 -> speed build  (-O3), compare with Rust --release
#                      make OPT=size        -> size build   (-Os), compare with Rust --profile size
#                      make CACHE=1         -> same, with the instruction cache ON (output in build/<opt>-icache)
#                      make flash           -> flash + stream RTT output (needs probe-rs)
CC      := arm-none-eabi-gcc
SIZE    := arm-none-eabi-size
OPT     ?= speed
CACHE   ?= 0
BUILD   := build/$(OPT)$(if $(filter 1,$(CACHE)),-icache,)

ifeq ($(OPT),size)
  OPTFLAGS := -Os
else
  OPTFLAGS := -O3
endif

ifeq ($(CACHE),1)
  CACHEFLAGS := -DICACHE_ON
else
  CACHEFLAGS :=
endif

# Same CPU / FPU settings as Rust's thumbv7em-none-eabihf target on a Cortex-M7.
ARCH := -mcpu=cortex-m7 -mthumb -mfpu=fpv5-d16 -mfloat-abi=hard

RTT := third_party/segger_rtt

# -flto            whole-program optimisation (Rust: lto = "fat")
# -ffp-contract=off  no fused multiply-add, matching Rust's behaviour
# -ffunction-sections / --gc-sections  drop unused code (the linker does this for Rust by default)
CFLAGS  := $(ARCH) $(OPTFLAGS) $(CACHEFLAGS) -flto -ffp-contract=off -g \
           -ffunction-sections -fdata-sections -Wall -Wextra -std=gnu11 \
           -I$(RTT) -Isrc
LDFLAGS := $(ARCH) $(OPTFLAGS) -flto -T linker.ld -nostartfiles \
           --specs=nano.specs --specs=nosys.specs \
           -Wl,--gc-sections -Wl,-Map=$(BUILD)/bench.map

SRCS := src/main.c src/kernels.c src/startup.c \
        $(RTT)/SEGGER_RTT.c $(RTT)/SEGGER_RTT_printf.c
ASMS := $(RTT)/SEGGER_RTT_ASM_ARMv7M.S
OBJS := $(patsubst %.c,$(BUILD)/%.o,$(SRCS)) $(patsubst %.S,$(BUILD)/%.o,$(ASMS))
ELF  := $(BUILD)/bench.elf

all: $(ELF) size

$(ELF): $(OBJS) linker.ld
	$(CC) $(OBJS) $(LDFLAGS) -o $@

$(BUILD)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/%.o: %.S
	@mkdir -p $(dir $@)
	$(CC) $(ARCH) -x assembler-with-cpp -c $< -o $@

size: $(ELF)
	$(SIZE) -A $(ELF)

flash: $(ELF)
	probe-rs run --chip STM32H750ZB $(ELF)

clean:
	rm -rf build

.PHONY: all size flash clean
