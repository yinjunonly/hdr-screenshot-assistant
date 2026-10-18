# Desktop application icon

`icon.svg` is the approved HDR-screen / connected classic-scissors master, used at
32 through 256px and is unchanged by the small-icon correction. `icon-small.svg`
is a separate optical master for 16, 20 and 24px: a nearly full-width, brighter
screen, white font-independent HDR paths and a smaller lower-left scissors mark.
Its 3-by-5 letter shapes align to whole pixels at 16px; inspect the actual rendered
sizes, not only an enlarged vector preview, when changing this artwork.
The small composition is optically centered by a 2-unit downward translation
(exactly one row at 16px), without reducing screen size or changing HDR paths.
The scissors moves upward by only 1/8 unit within that translation so its complete
lower ring stays inside the canvas. The 32px-and-larger master is unaffected.

The scissors adapt Microsoft Fluent UI System Icons Cut 24 Filled with recoloring,
scale/position transforms, a continuous right-blade connection and a visible hinge
pin. This is an adapted composite, not an unmodified Fluent icon or Microsoft
Snipping Tool application logo. Complete source attribution, adaptation details and
the MIT notice are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Future
distributions containing these assets must retain that copyright/permission notice;
this asset update does not change packaging scripts or Store assets.

`app.ico` contains transparent 32-bit RGBA PNG frames at 16, 20, 24, 32, 48, 64,
128 and 256px. `app.rc` embeds that one file as icon groups 1 (host/tray/shell) and
101 (retained native editor). `build.ps1` compiles the resource with MinGW windres
and links it into the host and editor; the capture-only helper is unchanged.

To regenerate with Node 22+ and an already-installed Chrome or Edge:

```powershell
node .\res\generate-icon.cjs
```

The default command places rendering intermediates and its dedicated headless
browser profile under `obj\icon-generation\`, then updates `res\app.ico`.
For an isolated preview, pass an output directory; that mode does not update the
shipped ICO:

```powershell
node .\res\generate-icon.cjs .\obj\icon-preview
```

The script needs no npm packages, downloads, user browser profile, web server or
runtime dependency. Set `HSA_ICON_BROWSER` to an installed browser executable if
automatic Windows-path discovery is insufficient. Render profiles are intentionally
left under the generated-output folder. Reproducibility is byte-for-byte with the
same browser version; browser rasterizer upgrades can legitimately alter pixels.

After building the desktop app, validate real resource loading without executing
either application's entry point:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\icon-resource-tests.ps1
```

This verifies both executable aliases, every exact size, decoded 32-bit alpha,
transparent outside pixels, an opaque core and antialiased pixels, and equality
with the shipped ICO via the real Windows icon-loading API.

Add `-EditorClasses` to that resource test to also link the real editor components
and test both window classes' system-small icons, without creating a window or
running capture, settings, single-instance or clipboard workflows. The test passes
an invalid memory-only image to the real public entry points and inspects the
classes they register.

Before a build, check the actual small PNG payloads for missing upper light
foreground or a return to the thin-rim/dark-hollow appearance:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\icon-small-artwork-tests.ps1
```

These broad raster checks are not OCR and do not establish semantic HDR or
scissors readability. Human inspection at native 16/20/24px on light and dark
backgrounds remains required. The 32/48/64/128/256px PNG payloads must remain
byte-identical for a correction limited to the small optical master.

The native raster mass also has a focused centering check:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\icon-optical-centering-tests.ps1
```

Its optional `-BaselineIconPath` argument compares all 32px-and-larger PNG payloads
byte-for-byte and confirms the 16px upper-screen/HDR pixels moved exactly one row.
These checks protect centering, size, alpha and unchanged artwork; they do not
claim a live Windows tray-pixel, notification, or physical-DPI verification.
