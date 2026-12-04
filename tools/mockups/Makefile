# Desktop builds of the UI.
#   make LVGL_DIR=/path/to/lvgl-9.2.2        static mockups      -> out/NN-*.png
#   make simrun LVGL_DIR=/path/to/lvgl-9.2.2 step 3 touch test   -> out/s3-*.png
# (LVGL_DIR defaults to ./lvgl)
LVGL_DIR ?= lvgl
UI_DIR   := ../../ui
CC       ?= gcc
CFLAGS   ?= -O2 -w
CFLAGS   += -DLV_CONF_INCLUDE_SIMPLE -I. -I$(LVGL_DIR) -I$(LVGL_DIR)/src -I$(UI_DIR)

LVGL_SRC := $(shell find $(LVGL_DIR)/src -name '*.c')
COMMON   := $(UI_DIR)/ui.c $(wildcard $(UI_DIR)/fonts/*.c)
LVGL_OBJ := $(patsubst $(LVGL_DIR)/%.c,build/lvgl/%.o,$(LVGL_SRC))
OBJ      := $(patsubst %.c,build/%.o,$(notdir main.c $(COMMON))) $(LVGL_OBJ)
SIM_OBJ  := $(patsubst %.c,build/%.o,$(notdir sim_run.c $(UI_DIR)/app.c $(UI_DIR)/sim.c $(UI_DIR)/profiles.c $(COMMON))) $(LVGL_OBJ)

vpath %.c . $(UI_DIR) $(UI_DIR)/fonts

all: render
	mkdir -p out
	./render
	python3 ppm2png.py out

render: $(OBJ)
	$(CC) -o $@ $^ -lm

simrun: sim_run
	mkdir -p out
	./sim_run
	python3 ppm2png.py out

sim_run: $(SIM_OBJ)
	$(CC) -o $@ $^ -lm

build/lvgl/%.o: $(LVGL_DIR)/%.c lv_conf.h
	@mkdir -p $(dir $@)
	@$(CC) $(CFLAGS) -c $< -o $@

build/%.o: %.c lv_conf.h $(UI_DIR)/ui.h $(UI_DIR)/app.h $(UI_DIR)/sim.h $(UI_DIR)/profiles.h
	@mkdir -p build
	$(CC) $(CFLAGS) -Wall -c $< -o $@

clean:
	rm -rf build render sim_run out

.PHONY: all clean simrun
