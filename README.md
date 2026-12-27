# Game Boy

This plugin plays Game Boy and Game Boy Color games on the ColecoVision.

## Setup

Copy `GB.CVP` into the `/PLUGINS` folder on the card. Put your `.gb` and `.gbc` files in `/Game Boy` or `/Game Boy Color`, or anywhere else on the card. Pick one in the menu to play it.

A `.zip` file works too. The plugin plays the first Game Boy game inside, up to 8 MB. Zips in `/Game Boy`, and in folders inside it, open right away. Anywhere else, `/Game Boy Color` too, the menu may ask which plugin to open the zip with. Pick Game Boy. To skip that question for Color games, put their zips in a folder inside `/Game Boy`, such as `/Game Boy/Color`.

A zip takes a little longer to start, because the cart unpacks it each time.

USB pads need a powered hub on the cart's USB port, because the cart can't power them. A Switch Pro Controller or a plain HID pad works.

## Controls

On the ColecoVision controller:

- The joystick is the D-pad.
- Left fire is B, and right fire is A.
- Keypad # is Start, and keypad * is Select.
- Keypad 1 to 5 pick the colors. 1 is pea soup, 2 is gray, 3 is sky and 4 is sunset. 5 is full color, for Game Boy Color games.
- Keypad 6 turns flicker blending off and on. The border turns white for on and magenta for off.
- Hold keypad 7 for a second to save a state, or 9 to load it.
- Press RESET on the console to go back to the menu, or hold both fire buttons and \* for 2 seconds (Select and Start on a USB pad).

On a USB pad:

- The D-pad or the left stick is the D-pad.
- The right face button is A, and the bottom one is B, as on a Nintendo pad.
- Plus is Start, and minus is Select.
- L and R step back and forward through the colors.
- Hold ZL for a second to save a state, or ZR to load it.

A second pad controls the game too.

## Flicker

Many games show things on every other frame, and the Game Boy's slow screen blends them. Some draw a second background that way, or more sprites than the Game Boy can show at once. The console doesn't show every frame, so parts of the picture could be missing. The plugin blends them as the Game Boy's screen does. Things that blink on purpose still blink. Keypad 6 turns it off if a game looks better without it. It's on again the next time you start a game.

## Saves

- Battery saves go next to the game, with the same name, so `Zelda.gb` saves to `Zelda.sav`. Other emulators use the same files. The cart writes them as the game changes them and when you press RESET.
- A save state holds the whole Game Boy. It goes next to the game as a `.state` file, one for each game.
- A zip's saves go by the zip's name. `Zelda.zip` and `Zelda.gb` in the same folder share `Zelda.sav` and `Zelda.state`.
- If you move a game to another folder, move its `.sav` and `.state` files with it.
- While you hold 7 or 9, the border turns yellow. Then it turns green when the state is saved, cyan when it's loaded, or red if it didn't work.

## Credits

- Peanut-GB 1.3.0 by Mahyar Koshkouei, under the MIT license. The source is at https://github.com/deltabeard/Peanut-GB
- Game Boy Color support from Peanut-GB's cgb branch, by froggestspirit, adapted by Tomas Vecera.
- minigb_apu by Alex Baines and Mahyar Koshkouei, from Peanut-GB's examples, under the MIT license.
- TinyUSB by Ha Thach, under the MIT license. The source is at https://github.com/hathach/tinyusb
- OGX-Mini's Xbox pad drivers by wiredOpposite, OpenStickCommunity, Jason Skuby and Ryan Wendland, under the MIT license. The source is at https://github.com/wiredopposite/OGX-Mini
- The plugin itself is by Parrot Cart.

Game Boy and Game Boy Color are trademarks of their owners. This plugin isn't made or approved by them.

## Build it yourself

You need the Raspberry Pi Pico SDK 2.1.1, an Arm GNU toolchain, CMake,
Ninja, Python 3, sjasmplus and picotool. Releases are built with the Arm
GNU Toolchain 9-2019-q4 (GCC 9.2.1) and picotool 2.3.1. With those you get
the same file, byte for byte.

```sh
cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build
```

This makes `build/GB.CVP`. Copy it into the `/PLUGINS` folder on the card.

On Ubuntu, `tools/ci/setup.sh` installs the same tools that GitHub uses to
build each release.

`CART-README.md` is the text the cart shows on the plugin's page. It is
the start of this README.

## License

The plugin is under the MIT license (`LICENSE`), and its zip reader under
BSD 3-Clause (`src/LICENSE-gbzip`). `THIRD-PARTY.md` lists
the parts that came from elsewhere, and their licenses.
