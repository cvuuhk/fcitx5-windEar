PREFIX ?= /usr/local
LIBDIR ?= lib64
BUILD_DIR ?= build
CMAKE ?= cmake

all: plugin

plugin:
	$(CMAKE) -S . -B $(BUILD_DIR) \
		-DCMAKE_BUILD_TYPE=Release \
		-DCMAKE_INSTALL_PREFIX=$(PREFIX) \
		-DCMAKE_INSTALL_LIBDIR=$(LIBDIR)
	$(CMAKE) --build $(BUILD_DIR) -j

install: plugin
	DESTDIR=$(DESTDIR) $(CMAKE) --install $(BUILD_DIR) --prefix $(PREFIX)

clean:
	rm -rf $(BUILD_DIR)

.PHONY: all plugin install clean
