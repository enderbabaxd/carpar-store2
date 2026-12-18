# OpenOrbis PS4 Toolchain Makefile
# Keep the target/sysroot/include ordering aligned with the official OpenOrbis SDL2 sample.

TOOLCHAIN ?= $(OO_PS4_TOOLCHAIN)
ifeq ($(strip $(TOOLCHAIN)),)
$(error OO_PS4_TOOLCHAIN is not set. Example: export OO_PS4_TOOLCHAIN=/opt/OpenOrbis/PS4Toolchain)
endif

CXX       := clang++
LD        := ld.lld

TARGET    := eboot.bin
TITLE_ID  := CRPR00001

SRCS      := src/main.cpp src/catalog.cpp src/network.cpp src/ps4_platform.cpp
OBJS      := $(SRCS:.cpp=.o)

# IMPORTANT:
# -isysroot makes clang use the OpenOrbis/MUSL headers instead of host Linux headers.
# -isystem keeps the SDK headers in the system-header search chain (not ordinary -I paths).
TARGET_FLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables \
                -isysroot $(TOOLCHAIN) \
                -isystem $(TOOLCHAIN)/include \
                -isystem $(TOOLCHAIN)/include/c++/v1 \
                -isystem $(TOOLCHAIN)/include/SDL2

CXXFLAGS  := -std=c++17 -O2 -D__ORBIS__ $(TARGET_FLAGS)

# Match the runtime libraries used by the official OpenOrbis SDL2 sample,
# then add the libraries this application actually uses. Keep libraries AFTER
# object files in the final linker command so their symbols can be resolved.
LDFLAGS   := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr
LIBS      := -L$(TOOLCHAIN)/lib --start-group \
             -lc -lkernel -lc++ \
             -lSceSysUtil -lSceAppInstUtil -lSceNet -lSceHttp \
             -lSceUserService -lSceSysmodule -lSceVideoOut -lSceAudioOut -lScePad \
             -lSDL2 -lSDL2_image -lSDL2_ttf -lfreetype -lSceFreeType \
             -lcurl -lmbedtls -lmbedx509 -lmbedcrypto \
             -lpng -ljpeg -lwebp -lz -lm \
             --end-group

all: $(TARGET)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(LD) $(LDFLAGS) $(TOOLCHAIN)/lib/crt1.o $(OBJS) -o $(TARGET) $(LIBS)

clean:
	rm -f $(OBJS) $(TARGET)

.PHONY: all clean
