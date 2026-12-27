Changes since 0.1.11:

- Sprites and backgrounds that a game shows on every other frame no longer disappear. The plugin blends them, as the Game Boy's screen does. Chikyuu Kaihou Gun ZAS draws its two backgrounds this way.
- With more than ten sprites on a line, the ones on the right were always missing. Now they are all there when a game takes turns with them.
- Keypad 6 turns the blending off and on.
- Games in `.zip` files. The plugin plays the first Game Boy game in the zip. Zips in `/Game Boy` and the folders inside it open right away. In other folders, `/Game Boy Color` too, the menu may ask which plugin to use.
- Battery saves are written a second after the game stops changing them, as they should be. They were often written many times in a row.

Source: https://github.com/plasticbugs/parrot-plugin-gameboy/tree/v0.1.13
