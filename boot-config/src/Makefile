CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra
LDFLAGS ?=

TARGET = boot-config
SRCS = boot-config.c fit_common.c fit_detect.c fit_repack.c fit_pack.c fit_restore.c
OBJS = $(SRCS:.c=.o)

.PHONY: all clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(OBJS) -o $(TARGET) $(LDFLAGS)

%.o: %.c include/fit_engine.h
	$(CC) $(CFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TARGET)
