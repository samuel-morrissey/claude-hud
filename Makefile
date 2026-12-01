CXX ?= c++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O1
BUILD := out
# Placa: esp32c3 (visor de 96x54) ou esp32c6 (painel de 320x172).
ENV ?= esp32c3

.PHONY: firmware flash test preview font clean

firmware:
	pio run -e $(ENV)

flash:
	pio run -e $(ENV) -t upload

test: $(BUILD)/test_tracker
	$(BUILD)/test_tracker
	python3 test/test_relay.py

preview: $(BUILD)/preview $(BUILD)/preview_wide
	$(BUILD)/preview | python3 tools/ppm2png.py $(BUILD)/preview.png
	$(BUILD)/preview_wide | python3 tools/ppm2png.py $(BUILD)/preview-wide.png
	@echo $(BUILD)/preview.png $(BUILD)/preview-wide.png

# Refaz as letras do painel a partir da JetBrains Mono instalada.
font:
	uv run --with pillow tools/mkfont.py > src/wide/font.h

$(BUILD)/test_tracker: test/test_tracker.cpp src/tracker.cpp src/tracker.h src/hud.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test/test_tracker.cpp src/tracker.cpp

$(BUILD)/preview: tools/preview.cpp src/small/render.cpp src/small/render.h src/hud.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ tools/preview.cpp src/small/render.cpp

$(BUILD)/preview_wide: tools/preview_wide.cpp src/wide/render.cpp src/wide/render.h src/wide/font.h src/tracker.cpp src/tracker.h src/hud.h | $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ tools/preview_wide.cpp src/wide/render.cpp src/tracker.cpp

$(BUILD):
	mkdir -p $(BUILD)

clean:
	rm -rf $(BUILD)
