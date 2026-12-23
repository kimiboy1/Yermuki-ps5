# Yermuki PS5 payload
# Requires: export PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk

ifeq ($(PS5_PAYLOAD_SDK),)
$(warning PS5_PAYLOAD_SDK is not set — set it to your SDK root)
endif

include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk

CFLAGS  += -O2 -Wall -Wextra -Iinclude -DYERMUKI_PS5=1
SRCS     = src/main.c src/menu.c src/notify.c
OBJS     = $(SRCS:.c=.o)
OUT      = out/yermuki_ps5.elf

.PHONY: all clean send dirs

all: dirs $(OUT)

dirs:
	@mkdir -p out src

$(OUT): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS) $(LDFLAGS)
	@echo "Built $@"

src/%.o: src/%.c include/yermuki.h
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -f $(OBJS) $(OUT)

# Send to console (elfldr default 9021)
PS5_HOST ?= 192.168.0.100
PS5_PORT ?= 9021

send: $(OUT)
	@echo "Sending $(OUT) -> $(PS5_HOST):$(PS5_PORT)"
	socat -t 5 TCP:$(PS5_HOST):$(PS5_PORT) SYSTEM:'cat $(OUT)'
