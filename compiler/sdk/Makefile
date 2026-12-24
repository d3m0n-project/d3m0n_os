VERSION				= 2.1.0
OUT					= d3m0n_sdk_$(VERSION).a
OBJ_DIR				= obj
CXX					= d3c
AR					= arm-none-eabi-ar
C_FILES				= $(shell find . -type d -exec sh -c 'test -e "$$1/.exclude.d3c"' sh '{}' \; -prune -o -type f -name '*.c' -print)
CPP_FILES			= $(shell find . -type d -exec sh -c 'test -e "$$1/.exclude.d3c"' sh '{}' \; -prune -o -type f -name '*.cpp' -print)
ASM_FILES			= $(shell find . -type d -exec sh -c 'test -e "$$1/.exclude.d3c"' sh '{}' \; -prune -o -type f \( -name '*.s' -o -name '*.S' \) -print)
O_FILES				= $(C_FILES:%.c=$(OBJ_DIR)/%.o) \
			 			$(CPP_FILES:%.cpp=$(OBJ_DIR)/%.o) \
			 			$(patsubst %.s,$(OBJ_DIR)/asm/%.o,$(filter %.s,$(ASM_FILES))) \
			  			$(patsubst %.S,$(OBJ_DIR)/asm/%.o,$(filter %.S,$(ASM_FILES)))
D_FILES				= $(O_FILES:.o=.d)
DEBUG				= 0
DEBUG_ALLOC			= 0
GPU_ACCELERATION	?= 1
CONFIG_FILE			= $(OBJ_DIR)/.build-config
C_FLAGS				= -Wall -Wextra -Werror -DVERSION="$(VERSION)" -DDEBUG=$(DEBUG) -DDEBUG_ALLOC=$(DEBUG_ALLOC) \
			  			-DGPU_ACCELERATION=$(GPU_ACCELERATION) -Ilib -MMD -MP

# add roots of dependencies to C_FLAGS
DEPENDENCIES_ROOTS	= $(shell find . -type f -name ".dependency_root.d3c" -exec dirname {} ';')
C_FLAGS				+= $(DEPENDENCIES_ROOTS:%=-I%)

ifneq ($(GPU_ACCELERATION),0)
ifneq ($(GPU_ACCELERATION),1)
$(error GPU_ACCELERATION must be 0 or 1)
endif
endif

# only used in copy_headers
COPY_DEST	?= "/tmp"

all: $(OUT)

.PHONY: FORCE
FORCE:

$(CONFIG_FILE): FORCE
	@mkdir -p "$(@D)"
	@printf '%s\n' 'GPU_ACCELERATION=$(GPU_ACCELERATION)' > "$@.tmp"
	@if ! cmp -s "$@.tmp" "$@"; then mv "$@.tmp" "$@"; else rm -f "$@.tmp"; fi

$(O_FILES): $(CONFIG_FILE)

$(OUT): $(O_FILES) $(CONFIG_FILE)
	@mkdir -p "$(OBJ_DIR)"
	@rm -f "$(OUT)"
	@$(AR) rcs "$(OUT)" $(O_FILES)

$(OBJ_DIR)/%.o: %.cpp
	@mkdir -p "$(@D)"
	@"$(CXX)" -c "$<" -o "$@" $(C_FLAGS)
	@printf "\033[35m  => $<\033[0m\n"

$(OBJ_DIR)/%.o: %.c
	@mkdir -p "$(@D)"
	@"$(CXX)" -c "$<" -o "$@" $(C_FLAGS)
	@printf "\033[35m  => $<\033[0m\n"

$(OBJ_DIR)/asm/%.o: %.s
	@mkdir -p "$(@D)"
	@"$(CXX)" -c "$<" -o "$@" $(C_FLAGS)
	@printf "\033[35m  => $<\033[0m\n"

$(OBJ_DIR)/asm/%.o: %.S
	@mkdir -p "$(@D)"
	@"$(CXX)" -c "$<" -o "$@" $(C_FLAGS)
	@printf "\033[35m  => $<\033[0m\n"

copy_headers:
	@mkdir -p "$(COPY_DEST)"
	cp -r ./lib/. "$(COPY_DEST)/"

clean:
	rm -rf $(OBJ_DIR)

fclean: clean
	rm -rf $(OUT)

re: fclean all

-include $(D_FILES)

.PHONY: all re clean fclean copy_headers
