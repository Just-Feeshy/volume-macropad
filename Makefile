# Makefile for macropad_volume.c (EndeavourOS / Arch ARM)
# Usage:
#   make
#   sudo make install
#   sudo make install-service
#   sudo systemctl enable --now macropad-volume.service
#   make clean

CC      ?= cc
CFLAGS  ?= -O2 -Wall -Wextra -pedantic
LDFLAGS ?=
PKG     := libgpiod

BIN     := macropad_volume
SRC     := macropad_volume.c
PREFIX  ?= /usr/local
BINDIR  := $(PREFIX)/bin

SERVICE_NAME := macropad-volume.service
SERVICE_PATH := /etc/systemd/system/$(SERVICE_NAME)

# If you have pkg-config, these will populate correctly
PKG_CFLAGS := $(shell pkg-config --cflags $(PKG) 2>/dev/null)
PKG_LIBS   := $(shell pkg-config --libs   $(PKG) 2>/dev/null)

.PHONY: all clean install uninstall install-service uninstall-service reload-service

all: $(BIN)

$(BIN): $(SRC)
	@echo "==> building $@"
	$(CC) $(CFLAGS) $(PKG_CFLAGS) $< -o $@ $(LDFLAGS) $(PKG_LIBS)

clean:
	rm -f $(BIN)

install: $(BIN)
	@echo "==> installing $(BIN) to $(BINDIR)"
	install -d "$(BINDIR)"
	install -m 0755 "$(BIN)" "$(BINDIR)/$(BIN)"

uninstall:
	@echo "==> removing $(BINDIR)/$(BIN)"
	rm -f "$(BINDIR)/$(BIN)"

# Creates a basic systemd unit. Edit CHIP/DEBOUNCE as needed after install.
install-service:
	@echo "==> installing systemd service to $(SERVICE_PATH)"
	@echo "[Unit]"                                   | sudo tee "$(SERVICE_PATH)" >/dev/null
	@echo "Description=Pi5 GPIO Volume Buttons"      | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "After=multi-user.target"                  | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo ""                                         | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "[Service]"                                | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "Type=simple"                              | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "ExecStart=$(BINDIR)/$(BIN) --chip /dev/gpiochip4 --debounce-ms 60" | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "Restart=on-failure"                       | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "RestartSec=1"                             | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo ""                                         | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "[Install]"                                | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "WantedBy=multi-user.target"               | sudo tee -a "$(SERVICE_PATH)" >/dev/null
	@echo "==> reloading systemd"
	sudo systemctl daemon-reload

uninstall-service:
	@echo "==> removing systemd service $(SERVICE_PATH)"
	-sudo systemctl disable --now macropad-volume.service >/dev/null 2>&1 || true
	sudo rm -f "$(SERVICE_PATH)"
	sudo systemctl daemon-reload

reload-service:
	sudo systemctl daemon-reload
	sudo systemctl restart macropad-volume.service

