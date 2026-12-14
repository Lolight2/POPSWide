<p align="center"><img src="assets/popswide.png" width="800" alt="POPSWide"></p>

<p align="center"><img src="assets/ai-disclosure.png" width="800" alt="AI Disclosure"></p>

I used Codex, Claude and Mistral to help develop and document this plugin.

<p align="center"><img src="assets/summary.png" width="800" alt="Summary"></p>

POPSWide widens the view in PS1 games on PSP and PS Vita. It works automatically in many 3D games, with no game-specific patches to install.

<p align="center"><a name="instructions"></a><img src="assets/instructions.png" width="800" alt="Instructions"></p>

**PSP and PS Vita**

1. [Download POPSWide 0.5.14 (test release)](https://github.com/Lolight2/POPSWide/releases/download/v0.5.14-test/POPSWide-v0.5.14-test.zip) and unzip it.
2. Copy the `popswide` folder from `POPSWide/seplugins/` to `seplugins/` **on the same storage as your PS1 games**. If your games are on an SD card or Memory Stick, install it there. If they're on PSP Go internal storage, install it there. If you use both, install a copy on each.
3. Add the matching line to your existing plugin list for each storage location. Keep the other entries intact.

   - **ARK** in `seplugins/plugins.txt`  
     `pops, ms0:/seplugins/popswide/popswide.prx, on`
   - **PRO** in `seplugins/POPS.TXT`  
     `ms0:/seplugins/popswide/popswide.prx 1`

   Use `ms0:` for the card and `ef0:` for PSP Go internal storage.
4. Start a PS1 game. Press **HOME** and set the screen mode to **Full Screen**.

On PSP, tap **L + R + SELECT** to see the current mode. Hold the same buttons for at least one second to switch modes or turn widescreen off. Your choice is saved per game. Some changes take effect after you exit and relaunch the game.

**PPSSPP 2.0 for Windows (experimental)**

1. Make sure your PS1 game already runs in PPSSPP with Sony firmware. [Download the PPSSPP package](https://github.com/Lolight2/POPSWide/releases/download/v0.5.14-test/POPSWide-PPSSPP-v0.5.14-test.zip) ([SHA-256](https://github.com/Lolight2/POPSWide/releases/download/v0.5.14-test/POPSWide-PPSSPP-v0.5.14-test.zip.sha256)). It contains the same plugin as the PSP package.
2. Merge the `PSP` and `seplugins` folders into your PPSSPP memory stick. Keep any existing settings and preferences. Enable plugins in PPSSPP.
3. The included `PSP/PLUGINS/popswide/plugin.ini` enables the US versions of Crash Bandicoot and Ridge Racer Type 4. For another PS1 game, add its ID without a dash under `[games]`, for example `SCES01000=true`. Start the game from a fresh boot.
4. Adjust the display layout for that game if the picture looks narrow. The included README has example settings.

Generic mode widened the view in the Crash Bandicoot intro on Windows x64. Some scenery can have gaps at the edges. Automatic fitting, Community patches and on-screen notifications are unavailable in PPSSPP. Android is untested. POPSWide targets 16:9 and does not support 21:9.

<p align="center"><img src="assets/compatibility.png" width="800" alt="Compatibility"></p>

PSP and Vita require custom firmware. I've tested POPS on PSP-1000, PSP-2000, PSP-3000, PSP Go, PSP Street and PS Vita 1000. I haven't tested PS Vita 2000 yet.

**PS Vita (Adrenaline)** displays PS1 games differently, so POPSWide can't show on-screen notifications. Widescreen can still work without them. To try switching modes, hold **L + R + SELECT** for at least one second, then exit and relaunch the game to check the result. I haven't confirmed the shortcut on Vita yet.

Some games hide objects near the edges. Menus, videos and 2D backgrounds may still look stretched.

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
- To update, replace only `popswide.prx`. Keep your settings and saved choices.
- To uninstall, remove the POPSWide entry and its folder, then restart the game.

### Source

[Build and test instructions](BUILD.md) · [Plugin source](src/universal_plugin.c) · [Third-party notices](release/LICENSES.txt) · [ZIP checksum](https://github.com/Lolight2/POPSWide/releases/download/v0.5.14-test/POPSWide-v0.5.14-test.zip.sha256)

</details>
