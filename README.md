# Photo Snap

**Your photo archive, on your terms.**

[![Publish Release](https://github.com/e-500/photo-snap/actions/workflows/publish-release.yml/badge.svg)](https://github.com/e-500/photo-snap/actions/workflows/publish-release.yml)

Photo Snap is a completely free, open-source, cross-platform desktop application for Windows, macOS, and GNU/Linux, built for managing a domestic picture archive. Bring photos from many folders into one handy, date-based library while the originals stay in their folders. Browse a fast local thumbnail catalog, find a moment by year and month, and copy the photos you want into an export folder.

🎯 No subscription. ☀️ No cloud library. 🔀 No reshuffling your archive.

<img width="975" height="625" alt="photo-snap-screenshot" src="https://github.com/user-attachments/assets/31f6b58f-a426-48d7-93fb-e8316ce75b4e" />



Downloads (latest release):
- [Windows installer](https://github.com/e-500/photo-snap/releases/latest/download/Photo-Snap-Setup.exe)
- [macOS package](https://github.com/e-500/photo-snap/releases/latest/download/Photo-Snap-1.1.1.dmg)
- [Linux package](https://github.com/e-500/photo-snap/releases/latest/download/photo-snap_1.1.1_amd64.deb)

The interface is available in **English (UK)**, **English (US)**, **Italian**, **German**, **French**, and **Spanish**. Use the language selector in the photo bar; restart Photo Snap to apply a change. English (UK) is the default.

## One library for all your folders

Photo Snap brings together folders from internal drives, external disks, and removable media in one timeline. It records each photo’s location and keeps a local thumbnail and metadata cache, so there’s no need to move or duplicate your originals just to organize them.

Browse by **year → month**, ordered by either **shooting date** or **file creation date**. When a source drive is disconnected, its cached thumbnails and catalog entries remain available; reconnect it to open or export the originals again.

## An on-demand cache

The cache works when you ask Photo Snap to use it. Opening the library reads the catalog, and **Scan folder** opens the saved scan-folder list. Add a folder there, then select it to scan or rescan its subfolders for photos to add or relink. The list records when each scan last completed. Removing a folder removes its photos from the catalog, but does not delete the original files. Photo Snap does not continuously watch folders, monitor drives, or scan files in the background.

For each photo, the cache records its path, metadata, thumbnail, and a SHA-256 content hash. A scan checks the path first. If a photo with the same hash is found elsewhere and the cached original path no longer exists, Photo Snap asks whether to relink it and apply the detected folder change to other matching entries. If the original still exists, the incoming copy is skipped as a duplicate. This lets you move or reorganize folders and update the library by scanning them, without manually rebuilding the catalog.

## Made for everyday photo sorting

- **See your whole archive together.** Scan multiple folders and browse them in a single library.
- **Edit without replacing the originals.** Stage rotation, preset or pixel-sized crops, resize crops with their corner handles, and adjust images in the detail panels, then confirm or cancel them together.
- **Undo and redo edits.** Changes are reversible until the photo is closed or a new photo is opened.
- **Export at full resolution.** Save the edited image as JPEG, PNG or TIFF while keeping the source file unchanged.
- **Find photos by date.** Explore collapsed year and month sections using shooting or creation dates.
- **Group photos into events.** After a successful folder scan, optionally cluster photos using configurable GPS distance, time-gap, and event-duration limits. Photos without GPS are grouped by time separately, without assigning them a location. Each event is saved as a colored label and shown under its photos in the library.
- **Get a quick preview.** A local SQLite cache stores metadata and small thumbnails; the library loads thumbnail batches as you scroll.
- **Correct a shooting timestamp.** Edit the EXIF shooting date and time, and Photo Snap updates its catalog entry. This operation writes the metadata to the original image file.
- **Rotate while viewing.** Turn the current view to inspect an image in the right orientation.
- **Export with copy and paste.** Copy the current photo or selected library photos, then paste them into an export folder. File copies retain their original filenames; image content can also be pasted into compatible applications.
- **Keep your archive in place.** Scanning and organizing photos does not move or rename source files.

## Get started

Open a photo from the command line, or launch Photo Snap and press **Ctrl+O**:

```sh
photo-snap /path/to/photo.jpg
```

Use **Open library** in the image title bar or press **Ctrl+Shift+B** to browse the local catalog. Choose **Scan folder** in the library title bar to manage saved scan folders. Use **Add folder** to register a folder, then select it and choose **Rescan** to add photos from it and its subfolders. Scanning skips photos already at their cached paths, detects moved photos by content hash, and builds thumbnails for new readable images.

Useful shortcuts:

| Shortcut | Action |
| --- | --- |
| `Ctrl+O` | Open a photo |
| `Ctrl+Shift+B` | Open or close the library |
| `←` / `→` | Previous or next photo in the current folder |
| `Ctrl+C` | Copy selected library photos, or the current photo |
| `Ctrl+Shift+E` | Export the current edited photo |
| `Ctrl+R` | Rotate the current view |
| `F` | Fit photo to window |
| `1` | Show at actual size |
| `F11` | Toggle full screen |

## Your files stay yours

Photo Snap keeps its cache in a per-user SQLite database named `image-cache.sqlite` under the operating system’s application data directory. Use **Settings → Reveal database in file explorer** to open its folder for backup. It stores scan-folder paths and last-completed times, photo paths, metadata, SHA-256 hashes, and 128 × 128 PNG thumbnails, not full copies of the photos. A small local service shares the cache between Photo Snap processes while Photo Snap is running.

As a planning estimate, the cache uses about **0.37% of the total photo archive size**. For **1 TB of photos, reserve roughly 4 GB** for previews and metadata so the library has room to run smoothly. Actual cache size varies with the number and type of photos.

You can back up this database and copy it to another PC without losing its catalog information. Restore it to Photo Snap’s application data directory on that PC, then scan your photo folders to resynchronize their paths and confirm the files are available. If a folder’s path changed, hash matching can relink the moved photos and offer to apply the folder change to other entries. The database backup does not include the original photo files, so those must also be present and accessible for opening or exporting photos.

Removing or disconnecting a source does not erase its cached catalog entries. The cached preview remains available; the original file must be accessible to open or paste a file copy. Editing a shooting timestamp is the exception to the “originals stay untouched” workflow: it writes the corrected EXIF timestamp into that image’s metadata.

## Build

Requirements: CMake 3.16 or newer, a C++17 toolchain, and Qt 5.15 or Qt 6 with the Widgets, Quick, Quick Widgets, QML, SQL, and Network modules.

The photo viewer and crop overlay use Qt Quick's scene graph for GPU-accelerated rendering; the surrounding desktop interface remains Qt Widgets.

Configure and build with CMake:

```sh
cmake -S . -B output/build
cmake --build output/build --config Release
```

To create a deployable application, use the script for your platform:

```powershell
.\tools\02-make-executable\windows.ps1
```

```sh
bash tools/02-make-executable/linux.sh
bash tools/02-make-executable/macos.sh
```

The Windows and Linux executables are placed in `output/bin/`; the macOS app bundle is placed in `output/`. CMake build files are kept in `output/build/`.

To check build dependencies and verify that the project can compile:

```powershell
.\tools\01-check-build-tools\windows.ps1
```

```sh
bash tools/01-check-build-tools/linux.sh
bash tools/01-check-build-tools/macos.sh
```

The scripts honor `CMAKE_PREFIX_PATH` and `Qt6_DIR` / `Qt5_DIR` when set, and check common local Qt installer locations otherwise.

## License

Photo Snap is free and open-source software released under the **GNU General Public License, version 3 or (at your option) any later version**. See [LICENSE.md](LICENSE.md) for the license text.
