# Install Lamplight

For the Xteink X4 Pro only. You need the reader's magnetic charging adapter, a USB data cable (not a charge-only one), a microSD card reader and a computer.

A wrong step can leave the reader without a working firmware, and new firmware can end the warranty. Do the steps in this order. Stop when one doesn't do what it says.

You need three files:

- `lamplight.bin`: the file `.pio/build/x4pro/firmware.bin` that your build made
- `crosspoint-<version>-x4pro.bin`: the newest [CrossPoint release](https://github.com/crosspoint-reader/crosspoint-reader/releases). It is your way back
- `card/`: the folder that `press` made, with `.fonts` in it

## Before anything: a locked reader

Some readers, mostly ones bought from third-party stores, ship with USB flashing locked. CrossPoint [warns](https://github.com/crosspoint-reader/crosspoint-reader#usb-locked-devices-xteink-unlocker) that other firmware on a locked reader can leave it dead or stuck for good. Lamplight turns off online updates, so its card installer is then **the only way back**. If it ever fails to open, nothing else will fix it. The safe choice is not to install Lamplight on a locked reader. Go on only if you accept that.

## 1. Is the USB port open or locked?

1. Turn the reader on, attach the magnetic adapter and connect it to the computer with the data cable.
2. Look for a new serial port: `ls /dev/cu.usbmodem*` on a Mac, `ls /dev/ttyACM*` on Linux.
3. None? Try another cable and another port.
4. Still none: the port is **locked**. A port that shows is **open**.

## 2. Save what is on it now

1. Copy the whole card to a folder on the computer.
2. Open port: install esptool with `pip install esptool`.
3. Open port: save the flash, all 16 MB. Use your port's name.

   ```sh
   esptool.py --chip esp32s3 -p PORT -b 921600 read_flash 0x0 0x1000000 backup-1.bin
   ```

4. Open port: do it again as `backup-2.bin`.
5. Open port: compare the two. `cmp backup-1.bin backup-2.bin` must print nothing.
6. Locked port: a backup isn't possible.

## 3. Install CrossPoint first

1. Read the open X4 Pro reports in [CrossPoint's issues](https://github.com/crosspoint-reader/crosspoint-reader/issues). If one matches your reader, stop.
2. Open port: use the installer on [crosspointreader.com](https://crosspointreader.com).
3. Locked port: install CrossPoint with its [Xteink Unlocker](https://crosspointreader.com/#unlock-tool). Never put Lamplight through the Unlocker: it supports only CrossPoint and CrossInk.
4. Check Home, one book, gray letters and the light.
5. Open Settings, About. Write down Display Controller and Display Panel.

## 4. Test the way back

1. Turn the reader off.
2. Hold the lower side key, press the power key and keep it down for a second.
3. The card's firmware installer must open. If it doesn't, stop here and stay with CrossPoint.
4. Back reopens the installer. To leave, hold power until the reader turns off, then start it again.

## 5. Install Lamplight

1. Copy both `.bin` files to the top folder of the card.
2. In CrossPoint, open Settings, System, SD Card Firmware Update, and pick `lamplight.bin`. It goes to the firmware slot that is not running.
3. Test the way back again, now in Lamplight.
4. If it doesn't open, install CrossPoint again at once: Settings, Card and connections, SD Card Firmware Update.

## 6. Copy the reading

1. Turn the reader off, take the card out and put it in the card reader.
2. From `tools/`, with the setup in [tools/press](../../tools/press/README.md) done: `python3 -m press load --usb PATH_TO_CARD`. It checks first and deletes nothing.
3. Eject the card on the computer, put it back and start the reader.
4. Test the way back once more, with the fonts now on the card.

## If something goes wrong

- **It crashes or freezes three times in a row:** the fourth start is safe mode: CrossPoint's screens, the fonts built into the firmware, and no light. Your font choice is kept. Lamplight tries again at the restart after a minute of normal use. Until then Settings shows it as off, and turning it on tries again at once. If it keeps crashing, install CrossPoint again: Settings, Card and connections, SD Card Firmware Update. A freeze that you end yourself, or a crash before anything shows, may not count; use the card installer.
- **It doesn't start at all:** hold the lower side key and power, and pick CrossPoint's file.
- **Not even that opens, and the port is open:** write the backup back.

  ```sh
  esptool.py --chip esp32s3 -p PORT -b 921600 write_flash 0x0 backup-1.bin
  ```

## Five things to check with your own eyes

1. In a dark room, open Settings, Light, Your lowest light. Do you want it dimmer? Does it flicker?
2. By day, are the edges of the letters clean?
3. Turn 20 pages. Is one slow, or does a shadow stay?
4. Put it to sleep. Can you read the title from across the table?
5. Read one article to its end. Write down each moment when you noticed the reader and not the text.
