# Install Polka-FM on your FM-1

You need a computer with **Chrome or Edge** and a **USB data cable** plugged straight into the computer (no hub).

## The quick way: one link

1. Turn the FM-1 on and connect it by USB.
2. Open **<https://thsim42.github.io/Polka-FM/>** in Chrome or Edge.
3. Click **Install** and allow MIDI access when the browser asks.
4. Wait. Don't unplug the cable. The FM-1 restarts by itself when it's done (about a minute).

The link always has the latest build of `main`. The page shows its commit (**Polka-FM xxxxxxx**) under the Install button.

## Testing a branch or pull request

Builds that aren't on `main` yet aren't on the link. Get them from GitHub instead:

### 1. Download the build

1. On GitHub, open the repo's **Actions** tab (or the **Checks** tab of a pull request).
2. Tap the newest green **build** run for the branch you want.
3. Scroll to **Artifacts** and download **polka-fm-xxxxxxx** (the code is the commit).
4. Unzip it. You get a folder with:
   - `install-polka-fm-xxxxxxx.html`: the installer, with the firmware inside it
   - `polka-fm-xxxxxxx.fwsc`: the firmware file on its own

Builds are kept for 30 days. You must be signed in to GitHub to download them.

### 2. Install

1. Turn the FM-1 on and connect it by USB.
2. Double-click `install-polka-fm-xxxxxxx.html`. It opens in your browser. If it opens somewhere else, drag it onto a Chrome or Edge window.
3. Check the page says **Polka-FM xxxxxxx** under the Install button.
4. Click **Install** and allow MIDI access when the browser asks.
5. Wait. Don't unplug the cable. The FM-1 restarts by itself when it's done (about a minute).

That's it. Repeat with a newer build whenever you want; no other steps.

## If something goes wrong

**The browser won't give MIDI access to the downloaded page.** Serve the folder instead. In a terminal, inside the unzipped folder:

```
python3 -m http.server 8000
```

Then open `http://localhost:8000/install-polka-fm-xxxxxxx.html`.

**No browser at all? Use the command line** (needs Python 3):

```
pip3 install mido python-rtmidi
python3 tools/fm1_install.py polka-fm-xxxxxxx.fwsc
```

**The install was cut off.** Plug back in and run the installer again; it finishes the write.

**The FM-1 doesn't start at all.** Use the chip's download mode with M-Flasher, or
[FM-1-transporter](https://github.com/kurogedelic/FM-1-transporter), to write the firmware back.

**Back to stock.** The installer page has *Return to official firmware (V15 / V16)*: pick M-VAVE's `FM-1.fwsc` file there.

## Old and new FM-1s

Newer FM-1s have a different flash chip (UC25HQ80, JEDEC ID `0xB36014`) from the first ones
(Puya, `0x856014`). The Felucca 1.8.4 code this is built on recognises both, so the same file works on every FM-1.

## Building it yourself

Not needed for testing, but see [BUILDING.md](BUILDING.md). On Linux x86-64:

```
git clone --recurse-submodules https://github.com/thsim42/polka-fm.git && cd polka-fm
pip3 install Pillow fonttools
tools/get_toolchain.sh
tools/get_sdk_files.sh
./build.sh
```
