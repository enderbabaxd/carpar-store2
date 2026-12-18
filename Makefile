# OpenOrbis PS4 Toolchain Makefile
# PacBrew installs third-party portlibs under $(TOOLCHAIN)/usr,
# while OpenOrbis SDK stubs and CRT files live directly under $(TOOLCHAIN).

TOOLCHAIN ?= $(OO_PS4_TOOLCHAIN)
ifeq ($(strip $(TOOLCHAIN)),)
$(error OO_PS4_TOOLCHAIN is not set. Source /opt/pacbrew/ps4/openorbis/ps4vars.sh first.)
endif

CXX       := $(TOOLCHAIN)/bin/clang++
LD        := $(TOOLCHAIN)/bin/ld.lld

TARGET    := eboot.bin
TITLE_ID  := CRPR00001

SRCS      := src/main.cpp src/catalog.cpp src/network.cpp src/ps4_platform.cpp
OBJS      := $(SRCS:.cpp=.o)

# OpenOrbis SDK headers + PacBrew portlib headers.
TARGET_FLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables \
                -isysroot $(TOOLCHAIN) \
                -isystem $(TOOLCHAIN)/include \
                -isystem $(TOOLCHAIN)/include/c++/v1 \
                -isystem $(TOOLCHAIN)/usr/include \
                -isystem $(TOOLCHAIN)/usr/include/SDL2

CXXFLAGS  := -std=c++17 -O2 -D__ORBIS__ $(TARGET_FLAGS)

# SDK libraries are in lib/; PacBrew portlibs are in usr/lib/.
LDFLAGS   := -m elf_x86_64 -pie --script $(TOOLCHAIN)/link.x --eh-frame-hdr
LIBS      := -L$(TOOLCHAIN)/lib -L$(TOOLCHAIN)/usr/lib --start-group \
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
