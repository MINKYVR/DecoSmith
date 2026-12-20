# DecoSmith

A Geode mod for Geometry Dash 2.2091 (Geode 6.1.0 or newer). Select blocks, describe a look, and get real GD decoration. It can also decorate a whole level.

## Get the .geode file (free, nothing to install)

1. Make a free account at github.com and create a new repository.
2. On the repository page choose **uploading an existing file**. Unzip this project and drag in **everything inside** the DecoSmith folder, including the `.github` folder. Press **Commit changes**.
3. Open the **Actions** tab. A build called *Build Geode Mod* starts by itself. If it does not, open it and press **Run workflow**.
4. When it has a green check, open it, scroll to **Artifacts** and download **DecoSmith**. Unzip that to get the `.geode` file.

No `.github` folder in the upload? Some computers hide it. In the repository press **Add file > Create new file**, name it `.github/workflows/build.yml` and paste in the text of that file from this project.

If the build has a red X, open the red job and copy the error text. That text says what to fix.

## Install

- **Windows / Mac:** in the game open Geode, then settings, then *Open Mods Folder*. Put the `.geode` file there and restart.
- **Android:** copy it to `Android/media/com.geode.launcher/game/geode/mods/` and restart.

## Use

1. Open a level in the editor and select some blocks (or select nothing for the whole level).
2. Press the green brick button.
3. Type a look, such as `old moss-covered bricks`, or press an example.
4. Check the preview. **Shape** is your structure, **Drawing** is the full design, **In GD** is what you will really get.
5. Set the object limit, choose **Inside** or **Overhang**, try **Another variant**, then press **Keep**.

Undo removes one whole decoration. **Remove all DecoSmith deco** clears everything the mod placed in the level.
Save a copy of your level before decorating all of it. If you decorate it again, remove the old deco first.

## Free painter and AI

- **Free painter:** no key, no internet. Knows brick, stone, wood, metal, crystal, ice, glass, neon, hell, lava, dirt, sand, scales, candy and clouds, plus moss, snow, vines, icicles, leaves, flowers, cracks, runes, gems, chains, glow, colours and "old" or "dark".
- **AI:** uses your own key from Gemini, ChatGPT, Claude or any OpenAI-style service. It understands any language and can invent its own drawings. Press **Key** in the popup to set it. The service may charge you. Never share your key, and never put it in this repository.

## Files

- `src/painter.hpp` the painter: prompt, shapes and limit in, GD objects out
- `src/ai.hpp` the AI requests and the recipe reader
- `src/main.cpp` the popup and the editor button
