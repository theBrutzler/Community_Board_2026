# Baut beide Images nach build/ und schreibt build/manifest.json.
# Voraussetzung: make, riscv-none-elf-gcc und python im PATH.
all: master slave manifest

master:
	$(MAKE) -C master
slave:
	$(MAKE) -C slave
manifest: master slave
	python -I tools/manifest.py

flash-master: master
	$(MAKE) -C master flash
flash-slave: slave
	$(MAKE) -C slave flash

clean:
	$(MAKE) -C master clean
	$(MAKE) -C slave clean
	rm -f build/manifest.json

.PHONY: all master slave manifest flash-master flash-slave clean
