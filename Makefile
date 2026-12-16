CC					= arm-none-eabi-gcc
LD					= arm-none-eabi-ld
OBJCOPY				= arm-none-eabi-objcopy

.DEFAULT_GOAL		:= usage

QEMU				= qemu-system-arm


VERSION				= 2.1.0
VERSION_NAME		= awakening

CPU					= cortex-a53
QEMU_CPU			= max
QEMU_DISPLAY		?= $(if $(shell xdpyinfo >/dev/null 2>&1 && echo yes),gtk,none)

# default config
DEBUG				= 0
DEBUG_OUTLINE		= 0
USE_ADMIN			= 1
SHOW_IMAGE_STATUS	= 0
TRACK_MEMORY_USAGE	= 0
USE_GDB				= 0
BUILD_APPS			= 1
QEMU_EMULATION		?= 0
GPU_ACCELERATION	?= 1
export GPU_ACCELERATION

ifeq ($(DEVICE),C1)
DEVICE_ID			= 0x00010001
else ifeq ($(DEVICE),W1)
DEVICE_ID			= 0x00020001
else
DEVICE_ID			= 0
endif

ifneq ($(filter run export,$(MAKECMDGOALS)),)
ifeq ($(DEVICE_ID),0)
$(error DEVICE must be set to C1 or W1)
endif
endif

QEMU_VIRTIO_GPU_ENABLED = $(if $(and $(filter 1,$(QEMU_EMULATION)),$(filter 1,$(GPU_ACCELERATION))),1,0)

ifneq ($(GPU_ACCELERATION),0)
ifneq ($(GPU_ACCELERATION),1)
$(error GPU_ACCELERATION must be 0 or 1)
endif
endif

ifeq ($(USE_ADMIN), 1)
	SUDO_EXECUTABLE	= sudo
endif


SRC_DIR				= src
OBJ_DIR				= obj
BUILD_DIR			= build
EXPORT_DIR			= export
BOOT_DIR			= $(BUILD_DIR)/boot
MOUNT_DIR			= $(BUILD_DIR)/mnt
FIRMWARE_DIR		= firmware

# staging
STAGING_DIR			?= $(BUILD_DIR)/rootfs_staging
ROOTFS_EXCLUDES		= --exclude='.git' --exclude='/programs/micropython/' --exclude='/programs/lua/'


STDLIB_PATH			= ./compiler/sdk/stdlib/
STDLIB_C_FILES		= $(filter-out $(STDLIB_PATH)memcpy.c $(STDLIB_PATH)memset.c $(STDLIB_PATH)get_next_line.c,$(shell find $(STDLIB_PATH) -name "*.c"))

C_FILES				= $(shell find $(SRC_DIR) -name "*.c") $(STDLIB_C_FILES)
ifeq ($(QEMU_VIRTIO_GPU_ENABLED),1)
C_FILES				:= $(filter-out $(SRC_DIR)/usb/usb.c,$(C_FILES))
else
C_FILES				:= $(filter-out $(SRC_DIR)/usb/virtio_stub.c,$(C_FILES))
endif
S_FILES				= $(shell find $(SRC_DIR) -name "*.s" -o -name "*.S")

O_FILES				= $(patsubst $(STDLIB_PATH)%.c,$(OBJ_DIR)/sdk/stdlib/%.o,$(filter $(STDLIB_PATH)%.c,$(C_FILES))) \
				  		$(patsubst $(SRC_DIR)/%.c,$(OBJ_DIR)/%.o,$(filter $(SRC_DIR)/%.c,$(C_FILES)))
O_FILES				+= $(patsubst $(SRC_DIR)/%.s,$(OBJ_DIR)/asm/%.o,$(filter $(SRC_DIR)/%.s,$(S_FILES)))
O_FILES				+= $(patsubst $(SRC_DIR)/%.S,$(OBJ_DIR)/asm/%.o,$(filter $(SRC_DIR)/%.S,$(S_FILES)))

D_FILES				= $(O_FILES:.o=.d)

DISK				?= disk.img

IMG_ROOT_NAME		= d3m0n_os_$(DEVICE)_$(VERSION_NAME)_$(VERSION).img

NAME				= $(BUILD_DIR)/$(IMG_ROOT_NAME)
EXPORT_IMG_NAME 	= $(EXPORT_DIR)/$(IMG_ROOT_NAME)
ELF					= $(OBJ_DIR)/kernel.elf


IMG_SIZE			?= 256

LINKER_SCRIPT		= $(if $(filter 1,$(QEMU_VIRTIO_GPU_ENABLED)),linker-qemu-virt.ld,$(if $(filter 1,$(QEMU_EMULATION)),linker-qemu.ld,linker.ld))
LD_FLAGS			= -T $(LINKER_SCRIPT) -lgcc -Wl,-e,_start
C_FLAGS				= -Wall -Wextra -Werror -ffreestanding -nostdlib -O2 \
					  -Iincludes -mcpu=$(CPU) -marm -fno-omit-frame-pointer -mno-apcs-frame \
					  -Wa,-mno-warn-deprecated \
					  -MMD -MP \
					  -D DEBUG=$(DEBUG) \
					  -D DEBUG_OUTLINE=$(DEBUG_OUTLINE) \
					  -D KERNEL_VERSION=\"$(VERSION)\" \
					  -D KERNEL_VERSION_NAME=\"$(VERSION_NAME)\" \
					  -D SHOW_IMAGE_STATUS=$(SHOW_IMAGE_STATUS) \
					  -D TRACK_MEMORY_USAGE=$(TRACK_MEMORY_USAGE) \
					  -D D3M0N_QEMU=$(QEMU_EMULATION) \
					  -D GPU_ACCELERATION=$(GPU_ACCELERATION) \
					  -D D3M0N_QEMU_VIRTIO_GPU=$(QEMU_VIRTIO_GPU_ENABLED) \
					  -D CURRENT_DEVICE=$(DEVICE_ID)

QEMU_MACHINE		= raspi2b
QEMU_DISK_OPTIONS	= -sd $(DISK)
QEMU_GPU_OPTIONS	=
QEMU_VIRTIO_OPTIONS	=
QEMU_INPUT_OPTIONS	= -usb -device usb-kbd -device usb-mouse
ifeq ($(QEMU_VIRTIO_GPU_ENABLED),1)
QEMU_MACHINE		= virt
QEMU_CPU			= max
QEMU_DISK_OPTIONS	= -drive if=none,file=$(DISK),format=raw,id=disk -device virtio-blk-device,drive=disk
QEMU_GPU_OPTIONS	= -device virtio-gpu-device
QEMU_VIRTIO_OPTIONS	= -global virtio-mmio.force-legacy=false
QEMU_INPUT_OPTIONS	= -device virtio-keyboard-device -device virtio-mouse-device
endif

QEMU_OPTIONS		= -machine $(QEMU_MACHINE) \
					  -cpu $(QEMU_CPU) \
					  -serial mon:stdio \
					  -m 1G \
					  -kernel $(OBJ_DIR)/kernel.elf \
					  $(QEMU_VIRTIO_OPTIONS) \
					  $(QEMU_DISK_OPTIONS) \
					  $(QEMU_GPU_OPTIONS) \
					  $(QEMU_INPUT_OPTIONS) \
					  -display $(QEMU_DISPLAY)

ifneq ($(DEBUG),0)
C_FLAGS				+= -g3
endif
ifneq ($(USE_GDB),0)
QEMU_OPTIONS		+= -S -s
endif


C1=\033[0;38;5;69;49m
C2=\033[0;38;5;105;49m
C3=\033[0;38;5;141;49m
C4=\033[0;38;5;177;49m
C5=\033[0;38;5;213;49m

COLOR_INFO=\033[36m
COLOR_ERROR=\033[31m
COLOR_SUCCESS=\033[32m
COLOR_WARN=\033[33m
R=\033[0m


all: banner show-config config $(NAME)

usage:
	@printf "Usage: make <target> [options]\n"
	@printf "  make run DEBUG=1 DEVICE=C1|W1 [GPU_ACCELERATION=0]\n"
	@printf "  make export DEVICE=C1|W1 [GPU_ACCELERATION=0]\n"
	@printf "  make applications\n"
	@printf "  make print-version\n"


define onoff
$(if $(filter 1,$(1)),$(COLOR_SUCCESS)ENABLED$(R),$(COLOR_ERROR)DISABLED$(R))
endef

CONFIG_VARS := DEBUG DEBUG_OUTLINE USE_ADMIN SHOW_IMAGE_STATUS TRACK_MEMORY_USAGE USE_GDB BUILD_APPS CPU QEMU_EMULATION GPU_ACCELERATION DEVICE_ID
VARS := DEBUG DEBUG_OUTLINE USE_ADMIN SHOW_IMAGE_STATUS TRACK_MEMORY_USAGE USE_GDB BUILD_APPS GPU_ACCELERATION
MSG_OUTLINE_COLOR=$(C1)
MSG_COLOR=$(C3)
show-config:
	@printf "    $(MSG_OUTLINE_COLOR)╔═════════════════╣ CONFIG ╠══════╦══════════╗$(R)\n"
	@$(foreach v,$(VARS), \
		printf "    $(MSG_OUTLINE_COLOR)║$(R) $(MSG_COLOR)%-31s$(R) $(MSG_OUTLINE_COLOR)║$(R) %-17b $(MSG_OUTLINE_COLOR)║$(R)\n" \
			"$(v)" \
			"$(call onoff,$($(v)))"; \
	)
	@printf "    $(MSG_OUTLINE_COLOR)╚═════════════════════════════════╩══════════╝$(R)\n"
	@printf "\n"

banner:
	@printf "    $(C1)██████╗ ██████╗ $(C1)███╗   ███╗ $(C1)██████╗ $(C2)███╗   ██╗$(R)\n"
	@printf "    $(C1)██╔══██╗╚════██╗$(C1)████╗ ████║$(C2)██╔═████╗$(C3)████╗  ██║$(R)\n"
	@printf "    $(C2)██║  ██║ █████╔╝$(C2)██╔████╔██║$(C3)██║██╔██║$(C4)██╔██╗ ██║$(R)\n"
	@printf "    $(C2)██║  ██║ ╚═══██╗$(C3)██║╚██╔╝██║$(C3)████╔╝██║$(C4)██║╚██╗██║$(R)\n"
	@printf "    $(C3)██████╔╝██████╔╝$(C4)██║ ╚═╝ ██║$(C4)╚██████╔╝$(C5)██║ ╚████║$(R)\n"
	@printf "    $(C5)╚═════╝ ╚═════╝ $(C5)╚═╝     ╚═╝ $(C5)╚═════╝ $(C5)╚═╝  ╚═══╝$(R)\n"
	@printf "\n"


CONFIG_FILE = $(OBJ_DIR)/.config
CONFIG_HASH = $(shell printf '%s\n' $(foreach v,$(CONFIG_VARS),$(v)=$($(v))) | sha1sum | awk '{print $$1}')

$(CONFIG_FILE):
	@true

config:
	@mkdir -p $(OBJ_DIR)
	@printf '%s\n' $(foreach v,$(CONFIG_VARS),$(v)=$($(v))) | sha1sum | awk '{print $$1}' > $(CONFIG_FILE).tmp
	@if ! cmp -s $(CONFIG_FILE).tmp $(CONFIG_FILE) 2>/dev/null; then \
		mv $(CONFIG_FILE).tmp $(CONFIG_FILE); \
		printf "Config changed, recompiling...\n"; \
	else \
		rm -f $(CONFIG_FILE).tmp; \
	fi

$(O_FILES): $(CONFIG_FILE)

$(NAME): $(O_FILES) $(LINKER_SCRIPT)
	@mkdir -p $(BUILD_DIR)
	@mkdir -p $(OBJ_DIR)

	@printf "$(COLOR_INFO)[LD] Linking kernel...$(R)\n"
	$(CC) $(C_FLAGS) $(O_FILES) $(LD_FLAGS) -o $(OBJ_DIR)/kernel.elf

	@printf "$(COLOR_INFO)[OBJCOPY] Creating kernel.img...$(R)\n"
	@$(OBJCOPY) -O binary $(OBJ_DIR)/kernel.elf $(BUILD_DIR)/kernel.img

	@cp $(BUILD_DIR)/kernel.img $(NAME)

	@printf "$(COLOR_SUCCESS)[OK] Build done: $(NAME)$(R)\n"


$(OBJ_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(dir $@)
	@printf "$(COLOR_INFO)[CC] $<$(R)\n"
	@$(CC) $(C_FLAGS) -c $< -o $@

$(OBJ_DIR)/sdk/stdlib/%.o: $(STDLIB_PATH)%.c
	@mkdir -p $(dir $@)
	@printf "$(COLOR_INFO)[CC] $<$(R)\n"
	@$(CC) $(filter-out -Iincludes,$(C_FLAGS)) -U KERNEL_VERSION -Icompiler/sdk/lib -c $< -o $@


$(OBJ_DIR)/asm/%.o: $(SRC_DIR)/%.s
	@mkdir -p $(dir $@)
	@printf "$(COLOR_INFO)[AS] $<$(R)\n"
	@$(CC) $(C_FLAGS) -c $< -o $@

applications:
	@mkdir -p ./rootfs/apps/

#	@find applications -mindepth 1 -type d -exec sh -c 'path="$$1"; mkdir -p "rootfs/apps/$${path#applications/}"' _ {} \;
#	@find applications -type f -name "*.d3m0n" -exec sh -c 'path="$$1"; cp "$$path" "rootfs/apps/$${path#applications/}"' _ {} \;
#	@printf "$(COLOR_SUCCESS)[OK] Copied applications list to disk!$(R)\n"

ifneq ($(BUILD_APPS),0)
	@chmod +x applications/builder.sh
	@bash applications/builder.sh "./rootfs/apps/"
	@printf "$(COLOR_SUCCESS)[OK] Compiled and installed apps!$(R)\n"
endif



staging:
	@mkdir -p "$(STAGING_DIR)"
	@rsync -a --delete --delete-excluded $(ROOTFS_EXCLUDES) rootfs/ "$(STAGING_DIR)/"
	@printf "$(COLOR_INFO)[IMG] Staged rootfs: $$(du -sh $(STAGING_DIR) | cut -f1)$(R)\n"

disk: applications staging
	@printf "$(COLOR_INFO)[IMG] Creating disk image...$(R)\n"
	@rm -f "$(DISK)"
	@truncate -s $(IMG_SIZE)M "$(DISK)"
	@$(SUDO_EXECUTABLE) parted "$(DISK)" --script mklabel msdos
	@$(SUDO_EXECUTABLE) parted "$(DISK)" --script mkpart primary fat32 1MiB 65MiB
	@$(SUDO_EXECUTABLE) parted "$(DISK)" --script mkpart primary fat32 65MiB 100%
	@$(SUDO_EXECUTABLE) parted "$(DISK)" --script unit s print
	@mkfs.vfat -F 32 -n D3M0NFS --offset=133120 -h 133120 "$(DISK)"
	@mcopy -i "$(DISK)@@68157440" -s "$(STAGING_DIR)"/* ::
	@echo "Apps Structure:"
	@tree rootfs/apps/
	@printf "$(COLOR_SUCCESS)[OK] Disk ready: $(DISK)$(R)\n"



export: all applications staging
	@printf "$(COLOR_INFO)[IMG] Creating SD image...$(R)\n"

	@mkdir -p $(EXPORT_DIR)
	@mkdir -p $(BOOT_DIR)
	@mkdir -p $(MOUNT_DIR)

	@truncate -s $(IMG_SIZE)M $(EXPORT_IMG_NAME)

	@parted $(EXPORT_IMG_NAME) --script mklabel msdos
	@parted $(EXPORT_IMG_NAME) --script mkpart primary fat32 1MiB 65MiB
	@parted $(EXPORT_IMG_NAME) --script mkpart primary fat32 65MiB 100%
	@parted $(EXPORT_IMG_NAME) --script set 1 boot on

	@LOOP=$$($(SUDO_EXECUTABLE) losetup --find --show --partscan $(EXPORT_IMG_NAME)); \
	$(SUDO_EXECUTABLE) partprobe $$LOOP || true; \
	for i in 1 2 3 4 5; do [ -b "$${LOOP}p1" ] && [ -b "$${LOOP}p2" ] && break; sleep 0.1; done; \
	$(SUDO_EXECUTABLE) mkfs.vfat -F 32 $${LOOP}p1; \
	$(SUDO_EXECUTABLE) mkfs.vfat -F 32 $${LOOP}p2; \
	mkdir -p $(MOUNT_DIR)/boot; \
	mkdir -p $(MOUNT_DIR)/root; \
	$(SUDO_EXECUTABLE) mount $${LOOP}p1 $(MOUNT_DIR)/boot; \
	$(SUDO_EXECUTABLE) mount $${LOOP}p2 $(MOUNT_DIR)/root; \
	$(SUDO_EXECUTABLE) cp $(BUILD_DIR)/kernel.img $(MOUNT_DIR)/boot/kernel.img; \
	$(SUDO_EXECUTABLE) cp -r $(FIRMWARE_DIR)/* $(MOUNT_DIR)/boot/ 2>/dev/null || true; \
	$(SUDO_EXECUTABLE) cp -r $(STAGING_DIR)/* $(MOUNT_DIR)/root/; \
	$(SUDO_EXECUTABLE) umount $(MOUNT_DIR)/boot; \
	$(SUDO_EXECUTABLE) umount $(MOUNT_DIR)/root; \
	$(SUDO_EXECUTABLE) losetup -d $$LOOP

	@printf "$(COLOR_SUCCESS)[OK] Bootable SD image created: $(EXPORT_IMG_NAME)$(R)\n"


run:
	@$(MAKE) DEBUG=1 QEMU_EMULATION=1 DEVICE=$(DEVICE) GPU_ACCELERATION=$(GPU_ACCELERATION) all
	@printf "$(COLOR_WARN)[QEMU] Starting emulator...$(R)\n"
	@test -f "$(DISK)" || (printf "$(COLOR_ERROR)Disk image not found: $(DISK)$(R)\n" && exit 1)
	@$(MAKE) --no-print-directory qemu-run DEBUG=1 QEMU_EMULATION=1 GPU_ACCELERATION=$(GPU_ACCELERATION)

qemu-run:
	@$(QEMU) $(QEMU_OPTIONS)


clean:
	@printf "$(COLOR_WARN)[CLEAN] Removing objects...$(R)\n"
	@rm -rf $(OBJ_DIR) $(BUILD_DIR)

fclean: clean
	@printf "$(COLOR_WARN)[FCLEAN] Removing exports...$(R)\n"
	@rm -rf $(EXPORT_DIR) $(DISK)

re: fclean all

submodules:
	git submodule update --remote rootfs/programs/micropython
	git submodule update --remote rootfs/lib/d3gl
	git submodule update --remote rootfs/programs/lua
	@printf "$(COLOR_SUCCESS)[SUBMODULES] Updated successfully!$(R)\n"

print-version:
	@echo "$(VERSION) $(VERSION_NAME)"

-include $(D_FILES)

.PHONY: all banner disk staging run qemu-run clean fclean re export show-config applications config submodules print-version usage
