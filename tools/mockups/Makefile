# Desktop build of the UI mockup renderer.
#   make LVGL_DIR=/path/to/lvgl-9.2.2      (default: ./lvgl)
LVGL_DIR ?= lvgl
UI_DIR   := ../../ui
CC       ?= gcc
CFLAGS   ?= -O2 -w
CFLAGS   += -DLV_CONF_INCLUDE_SIMPLE -I. -I$(LVGL_DIR) -I$(LVGL_DIR)/src -I$(UI_DIR)

LVGL_SRC := $(shell find $(LVGL_DIR)/src -name '*.c')
SRC      := main.c $(UI_DIR)/ui.c $(wildcard $(UI_DIR)/fonts/*.c)
OBJ      := $(patsubst %.c,build/%.o,$(notdir $(SRC))) \
            $(patsubst $(LVGL_DIR)/%.c,build/lvgl/%.o,$(LVGL_SRC))

vpath %.c . $(UI_DIR) $(UI_DIR)/fonts

all: render
	mkdir -p out
	./render
	python3 ppm2png.py out

render: $(OBJ)
	$(CC) -o $@ $^ -lm

build/lvgl/%.o: $(LVGL_DIR)/%.c lv_conf.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

build/%.o: %.c lv_conf.h $(UI_DIR)/ui.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -c $< -o $@

clean:
	rm -rf build render out

.PHONY: all clean
