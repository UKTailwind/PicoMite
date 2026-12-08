"""make.py: radiotouch.app, the internet radio worked from a touch screen, with its own on-screen keyboard: a fork of
radio.app's screens (Peter, 8 December 2026: "remove the need for a keyboard by utilising the existing OSK. Create a
fork of the app and integrate the OSK into it").

    python apps/radiotouch/make.py [options]       out/radiotouch.app, for the PicoMite

Only the screens are forked: ui.c, screen.c and osk.c here stand for apps/radio's ui.c and screen.c. The radio
itself (radio.c, player.c, source.c, episode.c, library.c), the decoders and the network are apps/radio's, built by
its make.py, which this calls: its options (aac=, name=, arena=, stack=, -O3...) are this one's too.

It is for the PicoMite only: the touch screen is read through the loader's touch service (loader/pmimg.h), which
the firmware has after 8.00.00RC2 and the Colour Maximite 2 does not have. Then, at the prompt:
    RUN "B:/radio/radiotouch.app"
in radio.app's folder: it keeps the same lists there (stations.txt, podcasts.txt) and uses the same cacert.pem.
"""
import importlib.util, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
RADIO = os.path.join(os.path.dirname(HERE), 'radio')


def main():
    if any(a in ('cmm2', 'host') for a in sys.argv[1:]):
        sys.exit('radiotouch is for the PicoMite only (the loader\'s touch service)')
    spec = importlib.util.spec_from_file_location('radio_make', os.path.join(RADIO, 'make.py'))
    radio = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(radio)
    radio.main(sys.argv[1:], ui=[os.path.join(HERE, f) for f in ('ui.c', 'screen.c', 'osk.c')], home=HERE,
               default_name='radiotouch')


if __name__ == '__main__':
    main()
