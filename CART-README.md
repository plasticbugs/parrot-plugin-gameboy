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
