TARGET = popswide
OBJS = src/universal_plugin.o src/patch_engine.o src/database.o src/code_vm.o src/indexed_db.o src/osd.o src/preferences.o src/compatibility.o src/presentation.o src/gte_core.o src/native_pops.o src/native_present.o src/present_trampoline.o
CFLAGS = -O2 -Os -G0 -Wall -Wextra -Werror -D_PSP_FW_VERSION=661 -Iinclude
BUILD_PRX = 1
PRX_EXPORTS = exports.exp
USE_KERNEL_LIBS = 1
PSP_FW_VERSION = 661
LIBS = -lpspsysmem_kernel_660 -lpsploadcore_kernel_660 -lpspge_driver -lgcc
PSPSDK = $(shell psp-config --pspsdk-path)
include $(PSPSDK)/lib/build.mak
src/native_present.o: include/present_blob.h include/present_core.h
