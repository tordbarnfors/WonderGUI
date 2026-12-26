# Known issues

Bugs and limitations we know about but haven't fixed yet. Add an entry when you
find one, and remove it in the same commit that fixes it.

Each entry says what happens, where in the code, and anything known about the cause.

## Starting up

Found when Cybersim set WonderGUI up on its own, without WonderApp. None of them gives an
error message.

### A `Color` made from a `Color8` before `Base::init()` is transparent black

`Color::Color(Color8)` looks the channels up in `unpackLinearTab`, which `_initTables()`
fills in when `Base::init()` runs. Before that the table is all zeros, so a color converted
earlier, such as a constant at namespace scope (`const Color paper = Color8(0xF3F3F3);`),
silently becomes transparent black and stays that way. Skins made with it draw nothing.
Converting the other way, `Color8` from `Color`, goes through `packLinearTab` and has the
same problem (`const Color8 paper = Color::Linen;`). The named colors of `Color` are
constant-initialized, so `const Color paper = Color::Linen;` is safe.

`wax/source/wax_color.cpp`

### Without a `HostBridge`, the first change of pointer style crashes

`InputHandler` calls `Base::hostBridge()->setPointerStyle()` without checking for null, while
`lockHidePointer()`, the clipboard calls in `Base` and the focus calls in `RootPanel` do check.
With `Base::init(nullptr)`, as `example01` does, it crashes as soon as the pointer comes over a
widget with another pointer style, such as a `LineEditor`.

`wondergui/source/base/wg_inputhandler.cpp`

### Without a default `SurfaceFactory`, drawing text with a `FreeTypeFont` crashes

A `FreeTypeFont` that isn't given a cache uses `Base::defaultBitmapCache()`, and
`BitmapCache::_addCacheSurface()` calls `createSurface()` on `Base::defaultSurfaceFactory()`
without checking for null. A host that creates a `RootPanel` with its own device and never
calls `Base::setDefaultSurfaceFactory()` works until the first text is drawn.
`Font::getGlyphAsSurface()` does check. Seen as a crash at the first render with text; the null
factory is from reading the code, since the fix that was tried set the default device and all
three factories at once.

`wax/source/font/wax_bitmapcache.cpp`

## Text system

### Markdown: code fence lines show as empty lines

In `MarkdownTextLayout`'s rendered mode the ```` ``` ```` lines of a fenced code block are
hidden, but their newline isn't, so each fence leaves an empty line above and below the code.
Hidden runs may not span a newline (see `FlowTextLayout::Run`), so fixing this needs a way to
hide a whole line.

`wondergui/source/textlayouts/wg_markdowntextlayout.cpp`

### Markdown: code background only covers the text

The `codeBlock` style's back color is drawn behind the characters only, not across the
width of the block. `FlowTextLayout` has no block backgrounds yet.

`wondergui/source/textlayouts/wg_flowtextlayout.cpp` (`_renderBack()`)

### Markdown: tables, images and raw HTML are not supported

Tables display as plain text with their pipes, images display their alt text, and raw
HTML is displayed as text (`MD_FLAG_NOHTML`).

### Text layout: Thai, Lao, Khmer and Myanmar break lines only at spaces

These scripts have no spaces between words, and finding where words end takes a dictionary,
which libunibreak doesn't have. Lines break at the spaces between phrases, or within a word
when one is too long, and justified lines are spread evenly between all letters rather than
between words.

`wax/source/wax_unicode.cpp` (`lineBreaks()`)

### Text layout: glyphs are not shaped again where a line wraps

Text is shaped a paragraph at a time and lines are broken between its glyphs. A word broken
because it is wider than the line keeps the glyphs it had. For Latin text, as long URLs, that is
right: ligatures are never split, and the line is measured without the kerning against the
letter after the break. Joined letters of Arabic and the forms of Indic scripts are not undone
at the break; only Latin words need to break (Tord, 2026-12-07).

`wondergui/source/textlayouts/wg_flowtextlayout.cpp` (`_layoutLines()`)

### Color fonts: COLRv1 is not drawn, COLRv0 untested

`FreeTypeFont` draws color glyphs of bitmaps (CBDT, sbix) and of layers (COLRv0), as FreeType
renders them. FreeType doesn't render COLRv1, so those glyphs are drawn from their outlines, if
the font has any, in the color of the text. No COLRv0 font was at hand to test with; layers in
the foreground color would be black whatever the color of the text, as the glyph is drawn as a
color glyph.

`wax/extensions/freetypefont/wax_freetypefont.cpp` (`_renderBitmap()`)

### Input methods only with the SDL3 frameworks, and not tried with a real one

Text being composed in an input method (Chinese, Japanese, Korean) is shown in editors with the
SDL3 frameworks only. The SDL2, Win32 and Cocoa frameworks, and plugins (`PluginHostBridge`),
still only get committed text, so nothing shows while composing and the window of the input
method isn't placed by the caret. With SDL3 it is tested with messages made by the test, not with
an input method, as none is installed where it was written.

`wonderapp/source/sdl3/main.cpp` (`SDL_EVENT_TEXT_EDITING`, `setTextInputArea()`),
`wondergui/source/components/wg_editabletext.cpp`

### `StaticText::_setSize()` ignores a scale change if the size is the same

It returns early when `size == m_size`, even if the scale changed, so the `TextLayout`
isn't told about the new scale.

`wondergui/source/components/wg_statictext.cpp`

## Widgets

### The tab key doesn't move keyboard focus, and `tabLock` has no effect

Nothing moves focus from one widget to the next. `Widget` has `tabLock` in its Blueprint with
`setTabLock()` and `isTabLocked()`, described as preventing focus from shifting away with tab,
but only the debugger reads it. `TextEditor` handles the tab key itself through its
`tabKeyAction`, `LineEditor` types nothing for it. A form with several fields has to move focus
itself with `grabFocus()`.

`wondergui/source/widgets/wg_widget.h`

### `TablePanel` reports another minimum when asked about a scale it isn't at yet

`_minSize()` adds up row and column minimums at its own scale, but the minimums of the cells at
any other scale. When a scale change reaches a `PackPanel`, it lays out its children before they
have the new scale, and nothing corrects the result until the next resize. A table with 276
padded rows reports 1112 pts instead of 8. `_defaultSize()` has a separate path for other scales
too and should be checked for the same kind of mismatch.

`wondergui/source/widgets/panels/wg_tablepanel.cpp`

### Adding several entries at once to an `AreaScrollChart` or a `PlotChart` crashes later

`_didAddEntries(pEntry, nb)` sets `pEntry->m_pDisplay` for each of the `nb` entries, where it
should be `pEntry[i].m_pDisplay`. So with `pushBack()` or `insert()` of more than one entry only
the first knows its chart, and the others crash when a color or anything else that needs the
chart is set. Adding them one by one works. AreaChart has it right.

`wondergui/source/widgets/wg_areascrollchart.cpp`, `wondergui/source/widgets/wg_plotchart.cpp`

### Charts aren't updated when a label changes the size of the chart area

`Chart::_didAddEntries()` and `_willEraseEntries()` of grid lines recalculate the chart area but
don't call `_fullRefreshOfChart()`. So with a label added or removed after the chart has been
drawn, an AreaChart keeps waves and a ScrollChart its scroll surface of the size they had, until
the widget is resized or the display range is set. From reading the code.

`wondergui/source/widgets/wg_chart.cpp`

### `Knob` and `RangeSlider` with steps get the wrong value

With `nbSteps` set, the value is set to `1.f / val`, where `val` is the number of the step, and not
to `val / nbSteps` as in `Slider`. So step 4 of 5 is 0.25 and step 0 is infinite. From reading the
code.

`Knob::_setValue()`, `RangeSlider::_setRange()`

### `wg_meter.h` isn't included by `wondergui.h`

`Meter` has to be included on its own, which no other widget has to.

`wondergui/wondergui.h`

## Layout

### `PackLayout`: `Factor::Ordered` expands far too much

The expand step uses `std::max(itemAdd, spaceLeft)` where it should use `std::min`, so the first
item grows to its maximum regardless of the space left. Shrinking with `Factor::Ordered` isn't
implemented.

`wondergui/source/base/wg_packlayout.cpp` (`getItemSizes()`)

### `PackLayout`: hide settings and weight sources look broken

Found by reading the code, not confirmed by running it. In `getItemSizes()`:

- `HideSetting::Restrained` sums its minimums from a pointer that doesn't advance, and subtracts
  a single byte instead of an `spx`.
- `HideSetting::Aggressive` compares every item against the first item's minimum.
- `pWeightSpx` is declared again inside the `if`, so the outer one stays `nullptr` and
  `SizeSource::Weight` doesn't get its values.
- `PackPanel` doesn't handle the -1 lengths that mark hidden items.

`wondergui/source/base/wg_packlayout.cpp`, `wondergui/source/widgets/panels/wg_packpanel.cpp`

## WonderApp

### `Window::setSize()`, `setPos()` and `setGeo()` don't change the window

`_updateWindowGeo()` is an unimplemented stub that returns what it's given, so the window keeps
its geometry while `size()` reports the new one.

`wonderapp/source/wappwindow.cpp`

### SDL frameworks ignore SIGTERM and other requests to quit

The handling of `SDL_EVENT_QUIT` (`SDL_QUIT` for SDL2) is commented out in `process_system_events()`,
so an app only quits when its windows are closed or `update()` says so. `timeout` and Ctrl+C in a
terminal don't stop it, which matters for scripted runs: kill such a process with SIGKILL. Found
with gfxdevicetester, which behaves the same with OpenGL and Vulkan.

`wonderapp/source/sdl3/main.cpp`, `wonderapp/source/sdl2/main.cpp`

### wappsdl2gl draws into the front buffer of its windows

It never swaps, which shows nothing on Wayland, where a window isn't mapped until it has swapped
in a buffer. SDL2 uses X11 by default, so this only hits with `SDL_VIDEODRIVER=wayland`.
wappsdl3gl renders into a surface per window and swaps it in, which wappsdl2gl could copy.

`wonderapp/source/sdl2/backend_opengl.cpp`

### gfxdevicetester with wappsdl3gpu ends with its device alive

With `WAPP_GPU_DEBUG=1` and D3D12, the debug layer lists 467 live objects when gfxdevicetester
ends ("Process is terminating", Arc B580, e5d6c4ae). `backend_specific_exit()` leaves the device
to the process when `SdlGpuBackend::setDevice(nullptr)` says no, which it does while surfaces and
such are alive, so something outlives the backend: of gfxdevicetester, or of WonderApp, in which
case every application has it. Harmless at exit, but it would hide a real leak. Not looked into.

`wonderapp/source/sdl3/backend_sdlgpu.cpp`

### GlBackend on a Mac: palette tests on A8 canvases vary from run to run

With `macos-wappsdl3gl` (x86_64, Debug) gfxdevicetester has 16 tests that differ of 266, at
b3de9d77 and 7a50178a alike, but three of PaletteCapacityTests on A8 canvases change between
runs of the same binary: four runs of only that suite gave Palette8OnA8Canvas DIFFERS with mean
0.190, 0.190, 0.187 and 1.253, and in a full run it was SPECKS with mean 0.021, where
Palette8Capacity16OnA8Canvas was DIFFERS with mean 1.096 in one full run and SPECKS in another.
Palette5sRGBOnA8Canvas was DIFFERS every time, with mean 0.216 and 0.199 in the two full runs and
1.006 in all four runs of the suite alone. Maybe something is read there before it is settled,
with Apple's OpenGL at least: nothing that was run shows the cause. Not looked into, and there is
no run of GlBackend on a Mac from before to compare with.

`wax/extensions/openglgfx`, `wonderapp/tools/gfxdevicetester/testsuites`

### WonderApp on SDL3 doesn't quit when asked to

`wonderapp/source/sdl3/main.cpp` has no case for `SDL_EVENT_QUIT`: the one for SDL2's `SDL_QUIT`
is in a block that is commented out. SDL turns SIGTERM into that event, so on a Mac widgetbench
and editera had to be killed with SIGKILL (7a50178a, `macos-wappsdl3gpu`), where workbench, which
isn't built on WonderApp, quits. Whatever else SDL sends it for, such as Cmd+Q on a Mac, hasn't
been tried.

`wonderapp/source/sdl3/main.cpp`

### macOS: example01 and streamanalyzer embed SDL frameworks that aren't there

With the Xcode generator both fail in a step that copies a framework into the bundle, after they
have compiled and linked: example01 embeds `${WG_ROOT}/SDL3.framework`, which isn't in the
repository, and streamanalyzer lists `${WG_ROOT}/SDL2.framework`, left from SDL2. Xcode stops at
the first, so the rest only builds with `-IDEBuildingContinueBuildingAfterErrors=YES`. Seen with
the presets `macos-wappcocoametal`, `macos-wappsdl3gpu` and `macos-wappsdl3metal` at d9508fe6.

`wondergui/examples/example01/CMakeLists.txt`, `wonderapp/tools/streamanalyzer/CMakeLists.txt`

## Documentation and scripts

### The guide doesn't build with Hugo 0.169

The vendored hugo-book theme calls `resources.ToCSS`, which Hugo 0.169 doesn't have, so every
page fails to render. Updating the theme or changing the call should fix it.

`wondergui/doc/guide/themes/hugo-book/layouts/partials/docs/html-head.html`

### `build-wg-superheader.sh` and `build-package.sh` use paths that no longer exist

They expect `src/baselibrary/` and `build/gnumake/` from older repository layouts.

`scripts/`

## Not yet verified

### API reference generation

`make_docs.bat` was updated for the current layout. Copying the sources and running
`predoxy.rb` has been tested, but not `doxygen` and `postdoxy.rb` (which needs the Ruby
module nokogiri), since neither was available on the machine.

### `TablePanel::setMinRowHeight()` had no visible effect

In Cybersim's report page a `TablePanel` of 4 rows of `TextDisplay` cells, with no `rowLayout`
and with `setMinRowHeight(0, 4, 30)` called right after creating it, drew its rows at the height
of the text, about 23 points. `columns[i].setMinWidth()` on the same table did work. Not looked
into further: the rows got their spacing from `rowSpacing` instead.

`wondergui/source/widgets/panels/wg_tablepanel.cpp`

### Text system rewrite on macOS

The UTF-8 text system was built and tested on Linux (SDL2 software and OpenGL) and has
been run on Win32/DX12. The macOS frameworks (Cocoa software/Metal, SDL2 Metal) haven't
been built with it yet.

### GlBackend on GpuBackend timed on few GPUs

GlBackend on GpuBackend and the generated GLSL runs gfxdevicetester on Windows, on a 2013 Mac Pro
(AMD, macOS OpenGL 4.1) and on Mesa's llvmpipe, with PaletteBlitTests passing on the Mac Pro too,
where texelFetch() of palettes once gave black pixels.

Timed with gfxdevicetester on llvmpipe, which runs shaders on the CPU and so shows every
instruction, it is faster overall than the old GlBackend (483 ms against 518 ms for one run of
each test), but blurs are about 20% slower, tiled blits 20%, palette blits up to 35% and rounded
boxes 15%: the shared shaders branch on constants where the old GLSL had a program for each case,
and the GLSL from SPIRV-Cross reads a buffer element again wherever it is used, which llvmpipe
doesn't merge, see `openglgfx/compile_shaders.py`. Timed on Intel UHD 770 (Mesa) since, where it is
faster than the old GlBackend overall (0.78 times as long for one run of each test), with blurs as
the exception (2.6 times as long), and on an Arc B580 on Windows, see "GlBackend: drawn shapes are
slow on Windows" below.

### VulkanBackend on Windows and on other GPUs

Only run on Linux, with lavapipe and Intel UHD 770 (Mesa).

### SdlGpuBackend on few GPUs

gfxdevicetester has run it with Vulkan on Linux (lavapipe and Intel UHD 770), with D3D12 and
Vulkan on Windows (Arc B580, e5d6c4ae) and with Metal on one Mac (x86_64, d9508fe6, so before
"GPU vertices without u and v"), nothing else. SDL_GPU binds storage buffers as raw buffer views
on D3D12, where the shaders declare StructuredBuffers, which is how SDL's own examples have it and
what the driver of the Arc B580 takes without a word from the debug layer, but may not be what
every driver takes. See under Graphics for what differs with Metal and with Vulkan on Windows.

`wax/extensions/sdlgpugfx`

### MetalSurface with surfaces that change while drawing

MetalSurface sends pixels to its texture when the surface is used, in a command buffer committed
ahead of the session, since e4e1e9b5. gfxdevicetester gives the same results as before, but it
fills most of its surfaces once. An application that writes to surfaces every frame hasn't been
run with it: widgetbench was only started and left on its first test, with nobody at it.

## Graphics

### gfxdevicetester: tests that differ on GlBackend and VulkanBackend alike

SegmentTests Circles, MipmapTests Mipmapped_0.4 and EdgemapTintTests ReplaceVerticalAndFlat differ
from ReferenceBackend by the same amounts on GlBackend (llvmpipe) and VulkanBackend (lavapipe and
Intel UHD 770), so it is likely something they have in common with each other, and maybe with the
other GPU backends, rather than a bug of one backend. Not looked into yet. At bcf58e51 (2026-11)
Circles was no longer among those that differ on VulkanBackend (Intel UHD 770) or MetalBackend,
the other two were, on both. The same at d9508fe6, and on SdlGpuBackend with Vulkan and with Metal.

On llvmpipe GlBackend has a third: CanvasFormatTests DrawToRGB_565_linear (max 72, mean 0.010,
over 129), at d95b33a1 and d9508fe6 alike. On Windows (Arc B580) it has specks (max 50, over 4).
Not looked into.

### gfxdevicetester's ReadbackTests differs on VulkanBackend

The RGB_565 canvas is kept as XRGB_8, as on DX12Backend and MetalBackend, which keeps the dark
colors a Replace leaves in a linear canvas, where RGB_565 rounds them to black. Expected, see the
comment in `readbacktests.h`. Readback (max 28, mean 0.796) and Rectangles (max 28, mean 0.276,
worst pixel the same) differ for it, by the same amounts on VulkanBackend, MetalBackend and
SdlGpuBackend with Vulkan, D3D12 and Metal.

### SdlGpuBackend with Vulkan on Windows: blend modes and alpha canvases differ

With `SDL_GPU_DRIVER=vulkan` on Windows (Arc B580, driver 101.9033, Release, e5d6c4ae) 13 of 266
tests differ, where the same build has 10 with D3D12 and Linux has 4 with Vulkan (Intel UHD 770,
Mesa). Besides Mipmapped_0.4, ReplaceVerticalAndFlat and the two of ReadbackTests:

    A8Tests         A8_Fills             max  38  mean 0.664  over  22389
    BlendRuleTests  MorphTransparency    max  84  mean 0.860  over  16264
    BlendRuleTests  AlphaCanvasEffects   max 208  mean 1.210  over  18280
    BlendRuleTests  CanvasWithoutAlpha   max 255  mean 0.599  over   4368
    BlendRuleTests  PaintEdges           max  44  mean 0.432  over  10392
    RoundedBoxTests BlendModes           max 255  mean 2.808  over  19817
    RingTests       BlendModes           max 255  mean 2.282  over  13309
    WarpTests       BlendModes           max 255  mean 4.579  over  35934
    LineCapTests    BlendModes           max 255  mean 1.373  over   9746

The amounts vary from run to run of the same build (2026-11-26): two runs after each other gave
A8_Fills mean 0.665 over 22425 and mean 0.423 over 13974, and CanvasWithoutAlpha mean 1.220 over
9777 and mean 0.788 over 6238, with the same max. The tests that differ are the same each time.
So it is not, or not only, a rule of blending that differs: maybe something is read that isn't
settled when it is read. Nothing that was run shows the cause.

All are about blending, none about what was drawn, so a guess is a blend factor or operation
this driver does differently, or that SDL_GPU sets up differently for it. Not looked into, and
not run before e5d6c4ae, so that it is the driver and not that commit is taken from Linux, where
Vulkan gives the same lines before and after. VulkanBackend has not run on Windows at all.

`wax/extensions/sdlgpugfx`

### gfxdevicetester: tests that differ on DX12Backend and MetalBackend alike

On a Mac (x86_64, Debug, 2026-11-23) twelve tests differ from ReferenceBackend, the same at
bcf58e51 as at d155b18a, so not from the blending moved to GpuBackend. Three are those of the
two entries above. The other nine differ by exactly the same amounts on DX12Backend (Windows,
Arc B580), so it is something the two have in common and not the GPU. They don't differ on
VulkanBackend (Intel UHD 770), and on GlBackend (Arc B580) the three of palettes and BlitGridNear
are OK and the other five have specks:

    BlitConsistencyTests  BlitGridNear             max 255  mean 0.314  over  1293
    SamplingTests         RotScaleNearestAlpha     max 151  mean 0.068  over   665
    SamplingTests         RotScaleNearestRGBX      max 148  mean 0.060  over   420
    PaletteCapacityTests  Palette8                 max 215  mean 0.058  over    65
    PaletteCapacityTests  Palette8Capacity16       max 215  mean 0.058  over    65
    PaletteCapacityTests  Palette256               max 232  mean 0.047  over    71
    WarpTests             Blit nearest wave        max 199  mean 0.097  over   404
    WarpTests             Blit source rectangle    max 199  mean 0.051  over   465
    WarpTests             Tiling not power of two  max 199  mean 0.062  over   344

Few pixels each, far off. Several are of nearest sampling by their names, so a guess is which
texel D3D12 and Metal pick at the border between two, where GL and Vulkan pick the other. Not
looked into.

On the Mac that ran all tests 2026-12-02 (Cocoa/Metal, after 3bf8e00b) none of the nine
differs: BlitGridNear and the three of palettes are OK, the other five have specks, of 1 to 20
pixels. Whether that is another Mac or something that has changed is not known.

On DX12Backend 2026-12-03 (c9763d5f) the nine differ by the amounts above still.

At d9508fe6 MetalBackend has the same twelve, and Rectangles of ReadbackTests, which is new.
SdlGpuBackend with Metal has the six of BlitGridNear, SamplingTests and WarpTests by the same
amounts, and specks for the three of palettes. So has SdlGpuBackend with D3D12 (Arc B580).

### PluginSurfaceFactory drops the baggage and the finalizer of a Blueprint

`_convertBlueprint()` has nothing to put them in, as `wax_surfaceBP` has neither, and the
PluginSurface is made from an empty Blueprint, so a surface a plugin creates with `baggage` or
`finalizer` in its Blueprint has no baggage and its finalizer is never called. `setBaggage()`
and `setFinalizer()` on the surface afterwards work, on the PluginSurface. Found 2026-11-25 when
restorers were passed on, which are in the same place.

`PluginSurfaceFactory::_prepareSurface()` in `wondergui/extensions/plugin/wg_pluginsurfacefactory.cpp`

### A surface with no height gets past `_isBlueprintValid()`, and pluginworkbench aborts on it

`Surface::_isBlueprintValid()` turns down a size that `isEmpty()`, which a SizeI only is when
both width and height are zero. So 64 x 0 and 390 x -51 get through. DX12Surface then fails to
make its texture and GpuSurface asks for pixels of a negative size, which ends in `std::bad_alloc`
and an abort. Not tried on the other backends.

That is how pluginworkbench ends in its first frame on wappwin32dx12 (2026-11-25, the first
time it ran a plugin on Win32): the CanvasCapsule of `canvasCapsuleGlowTest()` in the test plugin
asks for a canvas of 390 x -51 pixels, as its skin takes more room than it is given. So there are
two things: the check, and CanvasCapsule asking for a canvas when it has no room for one. With
the check alone fixed CanvasCapsule gets no canvas, which it then begins a canvas update with.
Whether pluginworkbench does the same on SDL hasn't been tried.

`Surface::_isBlueprintValid()` in `wax/source/surface/wax_surface.cpp`,
`CanvasCapsule::_renderCanvas()` in `wondergui/source/widgets/capsules/wg_canvascapsule.cpp`

### MetalSurface: pixels asked for during a session miss what it rendered

MetalBackend marks a canvas as rendered into when it binds it, as DX12Backend and VulkanBackend
do, but what it renders isn't in the texture until its command buffer is committed, when the
session ends. `pushPixels()` between the two reads the texture back as it was. So does `alpha()`,
and its alpha map then counts as up to date, so `alpha()` stays without what the session rendered
until the surface is rendered into the next time. DX12Surface and VulkanSurface have every
backend submit what it has recorded before they read back, which MetalSurface has no way to ask
for.

It can't happen through a device: DeviceGen2 opens and closes the session of a canvas update
inside the call that ends it (`_doFlattenLayers()`), so nothing of the caller runs in between,
also with nested canvas updates. It takes code that drives the backend itself and asks for pixels
between `beginSession()` and `endSession()`. The texture is right all along, so drawing from the
surface is.

`MetalBackend::_bindCanvas()`, `MetalSurface::_readBack()`, `GpuSurface::_readAlphaMap()`

### DX12Backend: canvas layers take 1.5-3 times as long as on GlBackend

On Windows (Arc B580), gfxdevicetester's tests drawing into canvas layers took 130-200 times as
long as on GlBackend, then 5-9 times with the pixels of a DX12Surface in CPU cached memory
(95e05825). A canvas layer no longer gets a pixel buffer, nor an upload of transparent black, see
"DX12Surface: canvases without a pixel buffer" in ROADMAP.md, which leaves this (gfxdevicetester,
Release, two runs of each, 2026-11-23):

    Test                                        at first   95e05825      now       GlBackend
    CanvasLayerTests     CanvasLayerTest1       54.9 ms    2.45 ms       0.76 ms   0.27 ms
    FlattenLayersTests   WithCanvasLayers       84.1 ms    3.1 ms        1.16 ms   0.59 ms
    LayerRoundTripTests  ViaCanvasLayer         26.6 ms    0.82-0.87 ms  0.23 ms   0.15 ms
    ReadbackTests        Readback                4.7 ms    3.3 ms        3.2 ms    2.0 ms

Without canvas layers the same tests are faster on DX12Backend (NoCanvasLayers 18 us against
210 us, ViaSurface 15 us against 100 us).

What is left is making the texture of each layer, a committed resource, which DeviceGen2 does for
every canvas update (`_beginCanvasUpdate()`). Timed by itself it grows with the size, less than
the pixel buffer did (ARGB_8, two runs of 20 each):

    Size         Texture          Pixel buffer
    64x64        150-250 us       65 us
    512x512      160-280 us       95 us
    1024x1024    210-410 us       205 us
    2048x2048    390-1050 us      630 us
    3840x2160    740-1860 us      1210 us

Tried: D3D12_HEAP_FLAG_CREATE_NOT_ZEROED makes no difference. A texture placed in a heap that is
there already takes 21 us, but needs a heap kept between updates, which is what GL drivers do.
Decided with Tord not to keep canvases or memory for them behind the scenes: if anything, layer
surfaces are to be supplied or kept by whoever owns the canvas.

`_createDeviceObjects()` in `wax/extensions/dx12gfx/wax_dx12surface.cpp`

### DeviceGen2 makes a surface for every canvas layer, used or not, of the size of the canvas

`CanvasLayers` says that the surface of a layer is made when something first draws to the layer,
so that layers not used cost nothing. DeviceGen2 makes one for every layer with a format or a
function of its own when the canvas update begins, clears it, and blends it onto the canvas when
the update ends, also when nothing was drawn to it. The surfaces are of the size of the whole
canvas, however small the rectangles to update are. RootPanel and CanvasCapsule begin a canvas
update with their layers for every render, so a window with layers pays for all of them each time
something in it changes. All backends.

`DeviceGen2::_beginCanvasUpdate()` and `_doFlattenLayers()` in `wax/source/wax_device_gen2.cpp`,
`wax/source/wax_canvaslayers.h`

### DeviceGen2 allocates while recording every frame

A canvas update starts the lists it records into anew: a `RenderCanvas` in a `std::deque`, and
vectors of clip lists, layers, rectangles, colors and objects that then grow as commands come.
So each frame allocates, around a dozen times for one canvas with some text in it, and more as
more is drawn. Found while making text draw without allocating (allocationTest in
`wondergui/tools/unittester/tests/textsystem.cpp` leaves the device out). Keeping the lists
between frames would avoid it, but is memory kept for reuse, so it is for Tord to decide.

`DeviceGen2::_beginCanvasUpdate()`, `fill()`, `_transformBlitSimple()`, `_encodeStateChanges()` in
`wax/source/wax_device_gen2.cpp`

### DX12Backend: shaders changed outside Windows leave its bytecode out of date

DX12Backend draws with bytecode that is checked in (`wax_dx12shaders.cpp`), compiled by FXC,
which only runs on Windows. After a shader in `wax/extensions/hlsl` is changed on Linux or macOS,
DX12Backend keeps drawing with the old one until `dx12gfx/compile_shaders.py` is run on Windows.
CMake warns about it when a DX12 build is configured, if it finds a Python, and
`compile_shaders.py --check` tells anywhere.

`wax/extensions/dx12gfx/compile_shaders.py`

### DX12Surface: a small surface takes at least 64 KB

The texture of a DX12Surface is a committed resource, which D3D12 makes at least 64 KB, and there
are one or two descriptor heaps besides. A 32x32 icon has 4 KB of pixels. Its pixels in plain
memory take what they are since 2026-11-24, where they were a second committed resource. Edgemaps,
Warpmaps and palettes get their buffers from DX12BufferPool, see ROADMAP.md, but textures would
need a heap to be placed in.

Accepted as it is (Tord, 2026-11): graphics is meant to be baked into larger surfaces, for
performance too, so nothing is planned for this.

`_createDeviceObjects()` in `wax/extensions/dx12gfx/wax_dx12surface.cpp`

### DX12BufferPool keeps a block for as long as one buffer is left in it

Buffers aren't moved, so a block that had many buffers and has one left stays, 64 KB of it. New
buffers go to the oldest block with room, which lets newer ones empty.

`wax/extensions/dx12gfx/wax_dx12bufferpool.cpp`

### DX12BufferPool releases nothing until something is drawn or allocated

What is given back while the GPU may still read it waits for `collect()`, which runs at the next
`beginRender()` of any DX12Backend and at the next `alloc()`. An application that stops drawing,
like the editor of a plugin, keeps a buffer too big for a block that it let go of, or a block
that emptied, until then. Textures and frame buffers don't have this, the thread pool of DX12Backend releases
them when the GPU is done, see ROADMAP.md.

`DX12BufferPool::free()` and `collect()` in `wax/extensions/dx12gfx/wax_dx12bufferpool.cpp`

Having the callbacks of that thread pool release these too was looked at and left: one only runs
for a submission that held a texture or an outgrown buffer, and it runs on another thread, so the
pool would need a lock and its own wait. A buffer given back when the GPU is done already, as
when a widget goes between frames, is released at once, and its block with it if it emptied
and another is empty already.

### GlBackend: drawn shapes are slow on Windows, and come at two speeds

Timed with gfxdevicetester on an Arc B580 (driver 32.0.101.9033, wappsdl3gl), the tests drawing
pie charts, rings, rounded boxes, line caps, circles and ellipses take 3-11 times as long as on
DX12Backend on the same GPU, where all tests taken together are level (median ratio 1.01). The
thread calling us mostly waits during them, no core is loaded more than 20%.

The shape shaders have been made faster since, which on Intel UHD 770 (Mesa) made rounded boxes
2.6 times as fast and the other shapes 10-20%, see "Shape shaders on GPUs" in ROADMAP.md. Timed
on Windows after that, the shapes were level with the old GlBackend but for line caps, which
took up to 4 times as long. The line shader has been rewritten since, without arrays indexed at
run time, which made line caps 2-3 times as fast on Intel UHD 770. On Windows that made them 1.5-13
times as fast, but for the tests drawing each line in a clip of its own, which stayed 4.6 times
as slow. Those switched pipelines twice per line, which is gone now, not timed on Windows since.

DX12Backend has run the new line shader, compiled by FXC, in all of gfxdevicetester on Windows
(Arc B580, 2026-11-23): LineCapTests pass, not timed. MetalBackend has run the MSL made from it
(a Mac, x86_64, 2026-11-23), not timed: LineCapTests come out as on DX12Backend and GlBackend,
eight OK and Round solaris and Dots with specks (max 21 and 24). It is the same shader as
GlBackend and VulkanBackend have, where it gives the same results as before.

They also come out at one of two or three speeds for a whole run of the tester, the same in all
its passes (PieChartTests 126, 167 or 187 us per run), which makes them the tests that still
differ by 25-40% between two runs. Running on fewer cores doesn't change it. Not looked into what
makes the driver wait.

### Edgemaps and Warpmaps of GPU backends have one buffer for two frames in flight

Changing an edgemap or a Warpmap writes into the buffer the GPU may still be reading for the
previous frame, so it can show the new content early. DX12, Metal and Vulkan alike, not
SdlGpuBackend, whose uploads get a buffer of their own while the GPU reads the old one.

### SdlGpuBackend: Replace and Morph are two draws

SDL_GPU has no dual-source blending, so a Replace that covers pixels partly, and a Morph, first
take away what of the canvas the source replaces and then add the source, each draw command of
them as a whole, see "SdlGpuBackend" in ROADMAP.md. Where two triangles of one draw cover the
same pixel, as two rectangles sharing an edge on a subpixel position do, the result isn't what
blending one after the other gives. Each draw also rounds to the canvas, which makes
MorphTransparency of BlendRuleTests differ by up to 2 rather than 1 from ReferenceBackend.

`wax/extensions/sdlgpugfx/wax_sdlgpubackend.cpp`, `wax/extensions/hlsl/sdlgpu_dual.hlsl`

### VulkanBackend: a lost device stops rendering for good

It is reported once, and nothing renders after that. Replacing the device, as DX12Backend
does, is planned, see ROADMAP.md.

### VulkanBackend: one memory allocation per buffer and image

Drivers can limit allocations to 4096, which an app with that many surfaces would hit.
RangeAllocator (`wax/source/wax_rangeallocator.h`), which DX12BufferPool hands out ranges of its
blocks with, is there to do the same for blocks of Vulkan memory.

`VulkanContext::createBuffer()` and `createImage()` in `wax/extensions/vulkangfx/wax_vulkancontext.cpp`

### Edgemaps: what is not as it is to be yet

Edgemaps were edgemaps until 2026-12-02, when the edgemaps that were, made of columns of
segments, were taken out and these got their name. ROADMAP.md has the names of the time in what
was written before that, see "A note on names" there. Here they have the names of today.

They are drawn by the software backends and the GPU backends, through a stream and for a
plugin. What is short of that, or slower than it might be, is here.

- **A stream of protocol 3.7 can't be played by a StreamPlayer from before it,** which
  skips the chunks it doesn't know and then meets commands it doesn't know: an older player
  only refuses what is older than itself. A StreamPlayer of today refuses streams from
  before 3.7, so recordings have to be made anew.
- **The content of an edgemap is sent whole and as it is, not compressed,** each time it has
  been written, and all edges of the samples that were imported. The mosaic of 300 triangles
  of gfxdevicetester is 1.75 MB each time it changes, the chart 198 KB.
- **Through a Warpmap an edgemap takes 1.4 times as long as the edgemaps that were did on GPU,** with
  Layout::Simple (Intel UHD 770, VulkanBackend; 2.1-2.2 times with DX12Backend on an Intel
  Arc, not looked into), and a complex one more for each edge, as up to three rows are gone
  through for each pixel. On SoftBackend it is 5-10% longer. See "Rastermaps: through a
  Warpmap" in ROADMAP.md.
- **Through a Warpmap that makes an edgemap much smaller, only three rows count for a
  pixel:** that of its center and those next to it, by all backends but ReferenceBackend.
  What the pixel has of them stands for all of it. The same goes for a pixel across the
  seam of an edgemap that is not Layout::Simple in a Warpmap with a period across its
  rows: the rows on the other side of the seam are not looked at.
- **MetalBackend is built and run with them, on one Mac and not timed** (Tord, Cocoa/Metal,
  2026-12-02): all of gfxdevicetester, 309 tests, of which 4 differ, the four that differ
  on VulkanBackend on an Intel UHD 770: Mipmapped_0.4, Readback and Rectangles of
  ReadbackTests and CanvasWithoutAlpha of BlendRuleTests. The edgemap suites are OK, and
  EdgemapWarpTests has specks as on VulkanBackend. It was the first time its edgemap
  classes were compiled, and took one fix (3bf8e00b). Run again
  2026-12-03, with EdgemapRing and EdgemapBox written row by row and their Tints: 311 tests,
  the same four differ, and every test is as it was the day before in what it is called, the
  most a pixel is off and how many are, with the two Tinted tests OK.
- **DX12Backend was built and run again by Tord on Windows 2026-12-03** (c9763d5f), with the
  names changed, EdgemapRing and EdgemapBox written row by row and their Tints. Its shaders
  made again by `dx12gfx/compile_shaders.py` were what the table edited by hand had: only the
  hash of the sources changed. Of 311 tests 13 differ: the four of VulkanBackend, and the
  nine of nearest sampling and palettes that it had before, by the same amounts, see
  "gfxdevicetester: tests that differ on DX12Backend and MetalBackend alike". All edgemap
  suites are OK with the numbers VulkanBackend has on an Intel UHD 770, the two Tinted tests
  among them, and EdgemapWarpTests has its specks. FlattenLayersTests has specks, 24 and 12
  pixels, where VulkanBackend here has 4 and none: not known if that is new, as its specks
  were not written down before. Not timed.
- **Tiled, an edgemap took 4-11% longer than the edgemaps that were on DX12Backend** (Intel
  Arc), without gradients, and 2.1-2.2 times as long through a Warpmap. Everything else was
  faster there. Not looked into, and measured before the index of a color was read only
  where needed.
- **On GPU a figure of many edges in a row is slow,** as the shader goes through the edges of
  a row from the left for every pixel, up to the pixel: 300 triangles over each other take
  16 ms on an Intel UHD 770 where SoftBackend takes 4.9, and a EdgemapRing with slices up
  to 1.2 times what a ring of the edgemaps that were did. A search for where to begin made 21 ms 7.6 but
  needs a shader of its own, see "Rastermaps: the generators ported" in ROADMAP.md. And
  the whole rectangle of an edgemap is drawn, so a wire going across costs its bounding
  box. See "Rastermaps: GPU backends" in ROADMAP.md.
- **A EdgemapPolyline makes a new Edgemap when its size in pixels changes,** so a wire being
  dragged allocates for most of its moves.
- **A band of a complex edgemap has at most 255 edges, and its lists of colors 262144
  entries together** (and it keeps at most 16.7 million bands). A simple edgemap has the
  limit of 255 edges too. Content beyond that is
  refused as a whole: `Edgemap::endContent()`
  reports ResourceExhausted and leaves the edgemap empty, and so do EdgemapFigure and
  EdgemapPolyline, which draw nothing then. A band can't be divided sideways, so a row
  that many shapes pass, such as 130 bars side by side, does not fit. How many entries of
  color a figure needs depends on how its shapes cross and can't be told beforehand: 300
  triangles over each other need 66728. See "Rastermaps: lists" in ROADMAP.md.
- **There is no `exportSamples()`.** The edgemaps that were declared one and returned false
  from it. `samples()` gives the positions of the edges at a sample.
- **`GpuBackend::CanvasConstants` has a value not in use,** `edgemapPitch`, which the shader
  of the edgemaps that were read. It is left so that the constants of the shaders are as
  they were on the backends that can't be run here.
- **On a RGB_565_sRGB canvas an opaque wave takes 7-9% more than it did,** by the edgemaps
  that were. Those had a kernel written by hand there, in
  `addExtraSoftKernelsForBGR565sRGBCanvas()`, for BlendMode::Blend with flat colors, which
  went with them. Timed on a Core i5-12500T, with the kernels of
  `addBaseSoftKernelsForBGR565sRGBCanvas()` and the extras, a wave of 440 x 220 pixels with
  an outline on a canvas of 480 x 272, and a donut of 200 pixels with five slices. Time, and
  instructions for a frame by callgrind, as nothing here runs ARM code:

      |                              | Old, by hand | Old, kernel sets | Now          |
      |------------------------------|--------------|------------------|--------------|
      | Wave, opaque                 |  51 us 0.95M |  52 us 0.94M     |  55 us 1.02M |
      | Wave, translucent, flat back |  57 us 1.25M | 210 us 3.53M     |  61 us 1.26M |
      | Wave, translucent, rows back | 170 us 3.34M | 219 us 3.53M     | 174 us 3.35M |
      | Ring                         |  40 us 0.80M |  42 us 0.86M     |  37 us 0.80M |

  "Rows back" has another color in each row behind the wave, so that no pixel is as the
  one before it down a column. Most of what an opaque wave costs is the pixels an edge
  passes through, about 2300 of them here at some 270 instructions each, where the fill
  is 58000 pixels at 5. Where the last 7% are has not been looked for. See "Edgemaps on a
  RGB_565_sRGB canvas" in ROADMAP.md for what was done and what was left out.

  As ARM code, by instructions for a frame, it is the other way: the opaque wave takes 4%
  fewer than the kernel by hand did, the ring 17% fewer, the translucent wave 1% more on a
  flat background and 12% fewer where no pixel is as the one before:

      |                              | Old, by hand | Old, kernel sets | Now   |
      |------------------------------|--------------|------------------|-------|
      | Wave, opaque                 | 1.01M        | 0.99M            | 0.97M |
      | Wave, translucent, flat back | 1.26M        | 2.51M            | 1.27M |
      | Wave, translucent, rows back | 2.93M        | 2.51M            | 2.57M |
      | Ring                         | 0.92M        | 0.93M            | 0.77M |

  That is Thumb-2 code for ARMv7-A tuned for a Cortex-M7, built as a Linux program and run
  by QEMU, which counts what is run and knows nothing of what it takes: no cycles, and no
  cache, which a kernel that draws down columns leans on. It is not what a compiler for
  bare metal makes for a Cortex-M7 either, though close. See ROADMAP.md for how.
- **What the unit tests compare with.** Up to the tag `edgemaps-checkpoint-3` they had
  edgemaps draw what the edgemaps that were drew, to the level by ReferenceBackend. With
  those gone a wave is compared with the polygon between its lines, with a flipped blit of
  itself, with itself from another origo and with a tint of the device, a ring and a box
  with `drawRing()` and `drawRoundedBox()`, and SoftBackend with ReferenceBackend. Nothing
  outside EdgemapWave says what its outlines are to be where its lines cross.
- **Rows of a simple edgemap that are the same are drawn one by one,** where a complex one
  has them drawn together.

### EdgemapRing and EdgemapBox: what is not as it is to be yet

They are written row by row since 2026-12-02, see "EdgemapRing and EdgemapBox written row by
row" in ROADMAP.md, with edges within a tolerance of the shape (`Blueprint::tolerance`, 4/64
pixel if not set). What is left:

- **A Tint of the spec is made anew for the edgemap each time the shape is written,** one
  for each color that has one: with its stops multiplied by the color and its geometry moved
  from the rect of the spec to that of the edgemap, which is whole pixels. An edgemap has a
  color or a Tint, not both, so the Tint of the spec can't be given to it as it is, other
  than for a white color in a rect on whole pixels.
- **An update writes the whole edgemap again,** unless only colors have changed. For a slice
  that grows at the cost of the next, as in a meter, that is 11-94 us, what making the ring
  takes (the rings of the table in ROADMAP.md). The pieces they were built of kept where
  circles cross rows from one update to the next and took 7-63 us.
- **A ring of many slices takes long to make:** 95 us for 40 slices in 200 pixels, where
  7 slices take 29 us, and 77 us as pieces. Every row gives all slices of its half of the
  ring, those it doesn't reach without width, which is what lets rows be joined by edges
  without looking for where each slice begins and ends.
- **A ring takes 240 slices** (`EdgemapRing::c_maxSlices`), which is what a band of a row has
  edges for when a row crosses them all.
- **How far an edge is from the shape is told by the middle of a band.** That is where a curve
  is farthest from a straight edge, and where an edge turns, as a line between slices does
  when it meets a circle, the band is held to half the tolerance, which bounds it where it
  turns. Measured, no pixel is more than the tolerance off (ROADMAP.md), but it is not proven
  for every case: an edge that turns close to one end of a band while curving the other way
  could be up to three times the tolerance off.
- **Writing into the edgemap is 40% of making a box** (`beginRow()`, `addBand()`, `addEdge()`
  and what they do when a row ends, by callgrind). Not looked into, and the same for whatever
  writes a complex edgemap.

### Edgemaps: edges that cross and are imported in portions

An edgemap with Layout::Simple keeps its edges in order when they are imported: among those
imported together an edge left of the one before it is moved to it, and the edges not
imported give way to those that are.

For edges that don't cross, and for all edges imported in one call, they come out as given.
For edges that cross and are imported in more than one call, the edge imported last wins, and
an edge that has given way stays where it was moved to until it is imported again. This is as
decided: edges are not allowed to cross and this is only what happens to those that do. What
generates edges that may change places, as EdgemapWave does for the top and bottom of a
wave, has to put them in order itself. See "Rastermaps: samples" in ROADMAP.md.

`Edgemap::_importSamples()`

### Edgemaps: figures of many shapes are slow

Timed with gfxdevicetester's EdgemapFigureTests on SoftBackend (Core i5-12500T), 300 triangles
on top of each other across 512 x 512 pixels ("Mosaic"):

- **Generating takes 41 ms.** EdgemapOutline looks for crossings by comparing every two chains
  between each pair of splits, and here some hundred chains pass every row. A landscape of 93
  shapes that mostly don't share rows takes 1.6 ms. Keeping chains in order along the row and
  only comparing neighbors, as sweeps for crossing lines do, would take that down.
- **Drawing takes 4.9 ms,** 170 times a fill of the same pixels. Its rows have up to 51 bands
  and 17 on average, as the triangles cross each other all over, and the edgemap strip
  kernel looks at every band for every run and every pixel with an edge through it: some 90
  times a row. Writing the pixels is about 0.35 ms of it, the rest is going through the bands.
  Keeping the bands in order of where their next edge is might take that down, untried.

Shapes in one color and images of tens of shapes are not held back by either.

`EdgemapOutline::_addCrossingSplits()`, `_draw_edgemap_strip()` in `wax_softkernelstanza.impl.h`

### Edgemaps: colors of a tint depend a little on how much is drawn

Colors of a tint are taken from a table, the nearest entry to a position that is stepped along
from where what is drawn begins. So a pixel can get the entry next to the one it gets when
more or less of the edgemap is drawn, a level or two apart in a steep gradient.

EdgemapPolyline and EdgemapFigure have no way to be drawn flipped themselves: draw their
`edgemap()` with `Device::flipDrawEdgemap()`, at `offset()` as it is turned.

`SoftBackend::_beginEdgemap()`, `SoftBackend::_drawEdgemap()`

### EdgemapWave: outlines are a quarter of a pixel wider along the line than the brush

Entry k of the brush, `influenceSlope[k]`, is half its height a quarter of a pixel from its
middle for each k, from 0. `_drawLine()` applies entry 4g + j where the line is g + (j + 1) / 4
pixels from the point, a quarter of a pixel further out. So a sloping line gets an outline that
is a little thicker than the brush. The quarter steps along the line are also rounded towards
zero, so the last of them can be up to 3 spx from the sample it goes to.

Found when `_drawLine()` was made faster, which kept what it draws the same to the spx. Fixing
it changes outlines a little, so it is to be looked at by itself.

`EdgemapWave::_drawLine()`, `EdgemapWave::_generateInfluenceSlope()`

### SoftBackend doesn't use the `mipmap` flag of a surface

`Surface` keeps `mipmap` from its Blueprint, but nothing in `wax/extensions/softgfx` reads it:
no smaller levels are made and blits always sample the full-size pixels. A blit to a much
smaller size, like an `Image` showing a 1173 pixel wide picture 150 wide, should therefore alias.
That hasn't been measured: Cybersim shrinks its pictures itself before making surfaces of them.

`wax/extensions/softgfx/wax_softsurface.cpp`, `wax_softbackend.cpp`

### SoftBackend draws thick rings slower than the grid of nodes did

Linear triangles follow a ring less closely than the bilinear cells of the grid of nodes did, so
for the same precision a ring takes pieces about half the size, around 8 x 15 pixels for a ring
of radius 90 to 148. SoftBackend spends about as much on each piece on each row as on drawing
it, so such a ring takes 1.25 times as long as before, and 1.6 times as long when it is a blit,
which reads the surface in a kernel call for each piece on each row. Thin rings, rounded frames,
focus rings, cylinders and planes in perspective take as long as before or less, down to 0.67.
Measured on x86-64 against commit 2614ea3.

`wax/source/warp/wax_warpgenerator.cpp` (`_bandLayout()`), `wax/extensions/softgfx/wax_softbackend_warp.cpp`

### gfxdevicetester's Perspective warp test differs on SoftBackend

SoftBackend divides for perspective every few pixels and keeps within a quarter of a pixel in
between, as Warpmap allows, while ReferenceBackend is exact. Along sharp edges inside the
textures of the cards that shows in a few hundred pixels, by up to about a third of the color
range. Borders of the source and edges of edgemaps are within 1/64 of a pixel. See the ROADMAP
entry on dividing for perspective for the trade-off.

### MeshCompressor can miss a short stretch of a sequence

MeshCompressor chooses the lag of each sequence by trying lags on 8 windows of 16 values spread
over it. A stretch unlike the rest that is shorter than the space between the windows can fall
between them, and is then coded with a lag that suits the rest. The coverage of a BallWarp of
300 pixels is such a case: all full over the grid, then alternating full and none over a few
hundred vertices along the outline. It takes 818 bytes rather than 19, 5% of the update. Smaller
balls are caught by the windows. Only sent when tilt or roll changes, not when spinning.

`MeshCompressor::compress()` in `wax/source/compression/wax_meshcompression.cpp`

## C API

### `wax_streamChunkId` is not the chunks of the stream

The enum in `wax_c_gfxstream.h` ends at the chunks of surfaces and has the last three of
them one number off from `GfxStream::ChunkId`. It had those of the edgemaps that were, also one off, until they
were taken out 2026-12-02. Nothing in the repository uses it. Found then, not fixed.

`wax/extensions/gfxstream/c-api/wax_c_gfxstream.h`

### `wax_getFreeTypeFontBitmapCache()` returns a retained cache

The other C API getters, such as `wax_getBitmapFontSurface()` and `wax_getDeviceSurfaceFactory()`,
return a borrowed object, but this one retains the cache, so a caller that treats it like the
others leaks a reference. The header doesn't say which is meant. Dropping the retain is a change
of contract for callers that already release it, so it is left until someone decides.

`wax/extensions/freetypefont/wax_c_freetypefont.cpp`

### The C# wrapper doesn't build

`StreamBackend.DefineCanvas()` takes a `StreamSurface`, a class no file of the wrapper has, so
`dotnet build` of `Wax.csproj` stops with CS0246 (dotnet 10.0.402, 2026-11-23). It is the only
error, on v4 and breaking-changes too, so the rest compiles, but nothing of the wrapper has been
run, the `FillColor` of `Surface.Blueprint` included.

`wax/wrappers/c-sharp/wax_streambackend.cs`, `wax/wrappers/c-sharp/Wax/Wax.csproj`
