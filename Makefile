# OpenOrbis PS4 Toolchain Makefile
# PacBrew portlibs are installed under $(TOOLCHAIN)/usr.
# clang++ and ld.lld are provided on PATH by ps4vars.sh / GitHub Actions.

TOOLCHAIN ?= $(OO_PS4_TOOLCHAIN)
ifeq ($(strip $(TOOLCHAIN)),)
$(error OO_PS4_TOOLCHAIN is not set. Source /opt/pacbrew/ps4/openorbis/ps4vars.sh first.)
endif

CXX       := clang++
LD        := ld.lld

TARGET    := eboot.bin
SRCS      := src/main.cpp src/catalog.cpp src/network.cpp src/ps4_platform.cpp
OBJS      := $(SRCS:.cpp=.o)

TARGET_FLAGS := --target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables \
                -isysroot $(TOOLCHAIN) \
                -isystem $(TOOLCHAIN)/include \
                -isystem $(TOOLCHAIN)/include/c++/v1 \
                -isystem $(TOOLCHAIN)/usr/include \
                -isystem $(TOOLCHAIN)/usr/include/SDL2

CXXFLAGS  := -std=c++17 -O2 -D__ORBIS__ $(TARGET_FLAGS)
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
