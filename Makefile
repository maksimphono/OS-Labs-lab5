-include conf/lab.mk
-include conf/info.mk


CC=gcc-13

main: main.o fat32.o
fat32.o: fat32.c fat32.h
main.o: main.c

compile:
	gcc main.c fat32.c -o main

test1:
	./test_1_mkdir

mount:
	sudo mount -o loop,flush,sync -t vfat ~/Maksim/学习/2025秋/操作/Lab/Lab5/fat32-2025fall/fs-2.img /mnt/lab5_fat

format:
	dd if=/dev/zero of=fs-2.img bs=1M count=64
	mkfs.fat -F 32 -S 512 -s 8 fs-2.img

clean:
	rm -f *.o main


STYLE=\033[1;31m
NC=\033[0m
URL=http://114.212.81.7:9999

info-check:
	@if test -z "$(SID)"; then \
		echo "${STYLE}Please set SID in conf/info.mk${NC}"; \
		false; \
	fi
	@if test -z "`echo $(SID) | grep '^[0-9]\{9\}$$'`"; then \
		echo -n "${STYLE}Your SID (${SID}) does not appear to be correct. Continue? [y/N]${NC} "; \
		read -p "" r; \
		test "$$r" = y; \
	fi
	@if test -z "$(TOKEN)"; then \
		echo "${STYLE}Please set TOKEN in conf/info.mk${NC}"; \
		false; \
	fi

submit: clean info-check
	curl -F "token=${TOKEN}" -F "lab_num=${LAB_NUM}" -F "file=@fat32.c" ${URL}/upload_code

report: info-check
	@if ! test -f $(SID).pdf; then \
		echo "${STYLE}Please put your report in a file named $(SID).pdf${NC}"; \
		false; \
	fi
	curl -F "token=${TOKEN}" -F "lab_num=${LAB_NUM}" -F "file=@${SID}.pdf" ${URL}/upload_report

score: info-check
	curl "${URL}/download?token=${TOKEN}&lab_num=${LAB_NUM}"

.PHONY: clean info-check submit report score
