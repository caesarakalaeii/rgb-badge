# Doom on the PC (doomgeneric, Xlib window, no sound), mirrored to the badge.
# Flash the stream firmware first: pio run -e stream -t upload
# `make` fetches and builds everything, then starts Doom.
PORT ?= /dev/ttyUSB0
BAUD = 2000000
DOOMGENERIC = e257a09527062bfb986b6e5e0780839b6cbd5b71
# Shareware DOOM1.WAD v1.8 (MD5 5f4eb849b1af12887dec04a2a12e5e62 on DoomWiki)
WAD_URL = https://www.pc-freak.net/files/doom-wad-files/Doom1.WAD
WAD_SHA256 = bb449c7480e9a02a62012d041406e8e43daa51caa0650646d1307d8650b8f837

run: doom doom1.wad
	stty -F $(PORT) $(BAUD) raw -echo
	BADGE_PORT=$(PORT) ./doom -iwad doom1.wad

doom: badge.c | doomgeneric
	cc -O2 -Wall -I doomgeneric/doomgeneric -c badge.c -o badge.o
	rm -f doomgeneric/doomgeneric/doomgeneric
	$(MAKE) -C doomgeneric/doomgeneric CC=cc LDFLAGS="-Wl,--wrap=DG_DrawFrame $(CURDIR)/badge.o"
	cp doomgeneric/doomgeneric/doomgeneric $@

doomgeneric:
	git clone -q https://github.com/ozkl/doomgeneric
	git -C doomgeneric checkout -q $(DOOMGENERIC)

doom1.wad:
	curl -fL -o $@.part $(WAD_URL)
	echo "$(WAD_SHA256)  $@.part" | sha256sum -c
	mv $@.part $@
