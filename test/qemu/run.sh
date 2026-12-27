set -e
cd ~/qtest; B=.pio/build/papers3; rm -f sd.img flash.bin; truncate -s 64M sd.img; mkfs.vfat -F 32 -s 1 -S 512 -n TESTE sd.img >/dev/null
for f in casmurro.epub casmurro.azw3 cubas-old.mobi manual.pdf cracha.png cracha.jpg casmurro.fb2 guia-ja.epub links.epub; do mcopy -i sd.img ~/samples/out/$f ::; done
head -c $((0x960000)) sd.img > sd.part
tail -c +$((0x960001)) sd.img | tr -d "\0" | wc -c
B0=$(find ~/.platformio/packages/framework-arduinoespressif32 -name boot_app0.bin)
~/.platformio/penv/bin/python -m esptool --chip esp32s3 merge-bin -o flash.bin --flash-size 16MB --pad-to-size 16MB 0x0 $B/bootloader.bin 0x8000 $B/partitions.bin 0xe000 $B0 0x10000 $B/firmware.bin 0x690000 sd.part | tail -1
timeout ${T:-60} /root/qemu/qemu/bin/qemu-system-xtensa -nographic -machine esp32s3 -m 8M -global driver=ssi_psram,property=is_octal,value=true -drive file=flash.bin,if=mtd,format=raw -serial mon:stdio 2>&1 < /dev/null | tee /tmp/qemu.log | head -200
