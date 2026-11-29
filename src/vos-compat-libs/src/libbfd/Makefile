# BFD from Debian Binutils 2.35.2-2, x86_64 Linux.
CC ?= cc
CFLAGS ?= -O2 -fstack-protector-strong -fPIC
CPPFLAGS += -DHAVE_CONFIG_H -D_FORTIFY_SOURCE=2 -Iinclude
BUILD_DIR ?= $(abspath ../../../../build/libbfd)
BFD_NAMES = archive archures bfd bfdio bfdwin cache coff-bfd compress corefile \
            elf-properties format hash init libbfd linker merge opncls reloc section \
            simple stab-syms stabs syms targets binary ihex srec tekhex verilog \
            elf64-x86-64 elfxx-x86 elf-ifunc elf-vxworks elf64 elf elflink elf-attrs \
            elf-strtab elf-eh-frame dwarf1 dwarf2 elf32-i386 elf32 pei-i386 peigen \
            cofflink coffgen pei-x86_64 pex64igen elf64-gen elf32-gen pe-x86_64 \
            pe-i386 plugin cpu-i386 cpu-iamcu cpu-l1om cpu-k1om archive64
IBERTY_NAMES = cplus-dem cp-demangle concat d-demangle filename_cmp getpwd hashtab \
               hex lbasename lrealpath make-relative-prefix objalloc rust-demangle \
               safe-ctype unlink-if-ordinary xmalloc xstrdup xstrerror xexit
OBJECTS = $(addprefix $(BUILD_DIR)/bfd/,$(addsuffix .o,$(BFD_NAMES))) \
          $(addprefix $(BUILD_DIR)/libiberty/,$(addsuffix .o,$(IBERTY_NAMES)))
OUTPUT ?= $(BUILD_DIR)/libbfd-2.35.2-system.so

BFD_TARGETS = x86_64_elf64_vec i386_elf32_vec iamcu_elf32_vec x86_64_elf32_vec \
              i386_pei_vec x86_64_pei_vec l1om_elf64_vec k1om_elf64_vec \
              elf64_le_vec elf64_be_vec elf32_le_vec elf32_be_vec \
              x86_64_pe_vec x86_64_pe_big_vec i386_pe_vec
BFD_ARCHITECTURES = bfd_i386_arch bfd_iamcu_arch bfd_l1om_arch bfd_k1om_arch
empty :=
space := $(empty) $(empty)
comma := ,
BFD_TARGET_FLAGS = $(addprefix -DHAVE_,$(BFD_TARGETS))
BFD_TARGET_LIST = $(subst $(space),$(comma),$(addprefix &,$(BFD_TARGETS)))
BFD_ARCH_LIST = $(subst $(space),$(comma),$(addprefix &,$(BFD_ARCHITECTURES)))

.PHONY: all
all: $(OUTPUT)

$(OUTPUT): $(OBJECTS)
	$(CC) -shared $(LDFLAGS) -Wl,-z,defs,-soname,libbfd-2.35.2-system.so -o "$@" $^ -lz -ldl

$(BUILD_DIR)/bfd/archures.o $(BUILD_DIR)/bfd/targets.o: CPPFLAGS += \
  '-DDEFAULT_VECTOR=x86_64_elf64_vec' '-DSELECT_VECS=$(BFD_TARGET_LIST)' \
  '-DSELECT_ARCHITECTURES=$(BFD_ARCH_LIST)'

$(BUILD_DIR)/bfd/dwarf2.o: CPPFLAGS += -DDEBUGDIR='"/usr/lib/debug"'

$(BUILD_DIR)/bfd/%.o: bfd/%.c
	@mkdir -p "$(dir $@)"
	$(CC) $(CPPFLAGS) $(CFLAGS) $(BFD_TARGET_FLAGS) -DBINDIR='"/usr/bin"' \
	    -DLIBDIR='"/usr/lib/x86_64-linux-gnu"' -Ibfd -MMD -MP -c "$<" -o "$@"

$(BUILD_DIR)/libiberty/%.o: libiberty/%.c
	@mkdir -p "$(dir $@)"
	$(CC) $(CPPFLAGS) $(CFLAGS) -D_GNU_SOURCE -Ilibiberty -MMD -MP -c "$<" -o "$@"

-include $(OBJECTS:.o=.d)
