# Internet radio made for the PicoCalc

The internet radio now has a version of its own for the PicoCalc, `radiocalc.app`, with screens made for its 320x320 panel and its keyboard. It plays the same stations and podcasts as `radio.app`.

- **Easier to read:** larger text, accented letters in station names, and a battery gauge.
- **F1 to F5** are labelled along the bottom of the screen: Search, Keep, Player, and the volume down and up.
- **A full-screen player** on F3, with a large clock. Up and Down change the station.
- **Going back:** on stations that keep what they have sent, such as the BBC's, you can go back by minutes or to a time of day.

**You need** the PicoMitePicoCalc firmware, 8.00.00RC8, with `OPTION WIFI` set.

**To install it,** download `PicoMite_Programs-8.00.00RC8.zip` again from the release, as I have added the program to it today, and copy its `radiocalc` folder to the root of the SD card. Then:

```
RUN "B:/radiocalc/radiocalc.app"
```

or, to start with a station playing:

```
RUN "B:/radiocalc/radiocalc.app", "-play BBC Radio 4"
```

It keeps its own favourites, apart from `radio.app`'s. To bring yours across, before you run it for the first time:

```
COPY "B:/radio/stations.txt" TO "B:/radiocalc/stations.txt"
COPY "B:/radio/podcasts.txt" TO "B:/radiocalc/podcasts.txt"
```

The other programs in the zip have not changed, and `radio.app` still runs on the PicoCalc as before.

https://github.com/UKTailwind/PicoMite/releases/tag/PicoMite-V8.00.00RC8
