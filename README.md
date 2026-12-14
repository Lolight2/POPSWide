<p align="center"><img src="assets/popswide.png" width="800" alt="POPSWide"></p>

<p align="center"><img src="assets/ai-disclosure.png" width="800" alt="AI Disclosure"></p>

I used Codex, Claude and Mistral to help develop and document this plugin.

<p align="center"><img src="assets/summary.png" width="800" alt="Summary"></p>

POPSWide gives many 3D PS1 games a wider view on PSP. You can also try it on Vita and in PPSSPP for Windows.

<p align="center"><a name="instructions"></a><img src="assets/instructions.png" width="800" alt="Instructions"></p>

[Download POPSWide 0.5.14](https://github.com/Lolight2/POPSWide/releases/download/v0.5.14-test/POPSWide-v0.5.14-test.zip) and unzip it. Pick the instructions for what you’re playing on.

### PSP and PS Vita

You’ll need custom firmware. Copy the `popswide` folder from `POPSWide/seplugins/` to `seplugins/` on the same storage as your PS1 games. On Vita, use the `seplugins` folder inside `pspemu`.

Add one line to the plugin list you already use:

- **ARK** (`seplugins/plugins.txt`): `pops, ms0:/seplugins/popswide/popswide.prx, on`
- **PRO or Adrenaline** (`seplugins/POPS.TXT`): `ms0:/seplugins/popswide/popswide.prx 1`
- **Epinephrine 8 or newer:** Use the ARK line in `plugins.txt` or `EPIplugins.txt`, whichever you already use.

On **PSP Go**, use `ef0:` instead of `ms0:` for games on internal storage. If you play from both the card and internal storage, install the plugin on both.

On PSP, start a PS1 game, press **HOME**, and choose **Screen Mode → Full Screen**. Tap **L + R + SELECT** to see the current mode, or hold it for a second to switch modes or turn widescreen off. Your choice is saved for that game. On Vita, use your PS1 player’s display settings to fit the picture.

<a name="ppsspp"></a>

### PPSSPP 2.0 for Windows

First, make sure your PS1 game already runs in PPSSPP with Sony PSP firmware. Turn on plugins in PPSSPP, then open its Memory Stick folder.

From the unzipped `POPSWide` folder, copy:

| Copy these files | Into this folder in PPSSPP |
| --- | --- |
| `PPSSPP/plugin.ini` and `seplugins/popswide/popswide.prx` | `PSP/PLUGINS/popswide/` |
| `seplugins/popswide/popswide.ini` | `seplugins/popswide/` |

Create the folders if they’re missing. Start your PS1 game normally. You only have to set this up once. If you still see black bars, you can adjust the game’s display layout in PPSSPP.

<p align="center"><img src="assets/compatibility.png" width="800" alt="Compatibility"></p>

Vita and PPSSPP support are experimental. In some games, you may see gaps at the sides or stretched menus and videos.

<p align="center"><a name="screenshots"></a><img src="assets/screenshots.png" width="800" alt="Screenshots"></p>

Captured on a PSP-3000.

<table>
<tr><th colspan="2">Kula World</th></tr>
<tr>
<td><img src="screenshots/kula-world-1.png" alt="Kula World on a cliffside platform"></td>
<td><img src="screenshots/kula-world-2.png" alt="Kula World approaching a gap between platforms"></td>
</tr>
<tr><th colspan="2">Toy Story 2</th></tr>
<tr>
<td><img src="screenshots/toy-story-2-1.png" alt="Buzz in a bedroom with blue walls and yellow stars"></td>
<td><img src="screenshots/toy-story-2-2.png" alt="Buzz on the rug beside a green sofa"></td>
</tr>
<tr><th colspan="2">R4: Ridge Racer Type 4</th></tr>
<tr>
<td><img src="screenshots/r4-1.png" alt="Side view of a silver race car"></td>
<td><img src="screenshots/r4-2.png" alt="Chase view of a red car approaching a bend"></td>
</tr>
</table>

<p align="center"><img src="assets/license.png" width="800" alt="License"></p>

[MIT](LICENSE). You can use, change and share the code, including commercially. Keep the copyright and license notice with it.

<details>
<summary align="center"><img src="assets/technical-details.png" width="800" alt="Technical Details"></summary>

### How it works

Generic mode changes the horizontal projection of 3D geometry in Sony's PS1 player. It leaves the vertical projection alone. Screen fitting is a separate step. The plugin leaves game files and Sony's saved display settings alone.

Community mode uses an optional [PWIX v3 database](release/DATABASE.md). Put `patches.pwix` beside `popswide.prx`. Compatible game-specific patches take priority by default. Otherwise POPSWide tries Generic. The ZIP contains no third-party patches.

### Settings and removal

- [Default settings](release/popswide.ini). Set `presentation_fit=0` if the picture looks too tall.
- Set `failure_logs=0` to disable automatic reports. Diagnostics are off by default. To save a `capture-*.log` on normal exit, set `diagnostic=1` in `popswide.ini` before launch. Set it back to `0` afterward.
- In PPSSPP, remove `PSP/PLUGINS/popswide/` to stop loading the plugin. Keep `seplugins/popswide/` to save your settings.
- To uninstall on PSP or Vita, remove the POPSWide entry and its folder, then restart the game.

### Source

[Build and test instructions](BUILD.md) · [Plugin source](src/universal_plugin.c) · [Third-party notices](release/LICENSES.txt) · [ZIP checksum](https://github.com/Lolight2/POPSWide/releases/download/v0.5.14-test/POPSWide-v0.5.14-test.zip.sha256)

</details>
