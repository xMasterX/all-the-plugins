# HAM Text

A modified version of [HAM (Human Activity Mimic)](https://github.com/lumen-rot/flipper-ham) by lumen-rot (MIT, see `LICENSE`). It simulates USB keyboard typing and mouse activity from the Flipper. This revision lets you type your own text files.

Source and releases: https://github.com/AzzureSkyy/flipper-ham

## What's different

- **Your own text files:** there is no built-in text. Put any `.txt` file in `apps_data/ham_text/` on the SD card and pick it with the file browser. The choice is remembered. Long files are streamed from the SD card with a buffer that adapts to free memory.
- **Other languages:** set `unicode_input` in `apps_data/ham_text/profile.txt` to type Japanese, Korean, Chinese, Cyrillic, Arabic, accented letters and any other Unicode text through the computer's Unicode hex input (`1` Windows, `2` Linux, `3` macOS). Text files must be UTF-8. Off by default.
- **Formatting:** `line_breaks` types the file's line breaks as Enter (`1`, default), joins hard-wrapped lines into paragraphs (`2`) or types one line (`0`).
- **No stray clicks:** the mouse never clicks unless `allow_clicks=1`, so the text field keeps focus.
- **Controls:** OK starts or pauses, Back opens the text file picker, Back again (or long press) exits.

**File name length:** the full path (`/ext/apps_data/ham_text/<file name>`) must fit in 255 characters. If a name is too long (roughly over 235 characters), HAM shows "Could not read that file or it is empty." Rename the file to something shorter and pick it again. Long names are shortened with `..` on screen, which does not affect typing.

The app uses its own folder, `apps_data/ham_text/`, matching its app id (`ham_text`), so it installs next to the original HAM. If you used HAM before, move your text files and `profile.txt` there.

## Controls

- Up / Down: change activity.
- OK: start or pause.
- Back: open the text file picker; from the picker, Back exits. Long press Back exits at any time.

Tested on official firmware 1.5.1 / API 88.2 with a Mac. The Unicode typing for Windows and Linux follows each system's standard Unicode hex shortcut and has not been verified on every app.
