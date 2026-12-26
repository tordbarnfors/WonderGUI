# Roadmap

Planned changes and the design decisions behind what we have, so they don't only live
in someone's memory or an old chat. Add to it when you decide something, move items to
"Decided" when they are done, and remove what is no longer planned.

## Planned

### Text system

- **Shared style table for Markdown.** Today each `MarkdownTextLayout` gets its role styles
  in its Blueprint. A shared, immutable table of named styles would let layouts share
  them and enable named spans like `[text]{.warning}` (Pandoc/Djot syntax), which md4c
  doesn't parse and we would add ourselves. Deferred to keep the first version simple.
- **Markdown block features:** full-width backgrounds for code blocks, hiding code fence
  lines, horizontal rules, tables and images. See KNOWN_ISSUES.md.
- **WYSIWYG Markdown editing,** with markers hidden while editing. For now editing is done
  with `showMarkup` set, where all markers are visible.
- **Shaping, graphemes and bidi,** see "Text system: shaping, bidi and color glyphs" below.

### Text system: shaping, bidi and color glyphs

Work on branch `v4-textsystem`. The goal is what is expected of a text system of today:
Arabic and other scripts that need shaping, right-to-left and mixed text, color emoji
with their sequences, and caret, selection and line breaks that follow Unicode. Decided
with Tord 2026-12-03:

- **Libraries:** HarfBuzz (MIT) for shaping, SheenBidi (Apache-2.0) for bidi and script
  runs, libunibreak (zlib) for line, word and grapheme breaks. All permissive, as WonderGUI
  is also sold under a commercial licence, which rules out FriBidi (LGPL). ICU is too large.
  Apache-2.0 goes with GPL version 3, which "version 2 or later" allows.
- **Shaping is something a font does,** a virtual of `Font`. `FreeTypeFont` does it with
  HarfBuzz, in the `freetypefont` extension rather than one of its own. Fonts without
  shaping (`BitmapFont`, `SysFont`, `DummyFont`) map codepoints to glyphs one to one and
  add kerning.
- **Bidi, breaks and graphemes don't depend on the font** and go with the text, not the
  font extension, behind a build option so that a build for the smallest targets can be
  without them and works on codepoints as today.
- **Shaped glyphs are kept per text** as part of its layout, for now, rather than shaped
  again for each query and draw. About 16-20 bytes a glyph.
- **The `Font` API may break,** and is to be cleaned up while at it: lookups by glyph id
  instead of codepoint, which ligatures, Arabic forms and emoji sequences need. The C API,
  the C# wrapper and the plugin interface follow.
- **Fallback fonts must keep working,** existing products depend on them. With shaping the
  font is picked for each grapheme cluster before shaping, so that an emoji sequence or a
  letter with its marks is shaped with one font.
- **System fonts,** to be kept in mind: finding the fonts of the system and its fallback
  lists (fontconfig, DirectWrite, CoreText) and loading them as `FreeTypeFont`, or fonts
  drawn by the system that shape through the same virtual. Possibly the reason for an
  extension of its own later.

Steps:

1. **Done:** `Font` by glyph id, shaping as a virtual, fallback by cluster. What was decided
   on the way:
   - **Sizes are given in each call** (Tord), so fonts are immutable but for their caches.
     `FreeTypeFont` has an `FT_Size` for each size used, so switching size is cheap, and keeps
     the measures of glyphs for each size as long as it lives. Sizes are rounded to whole
     pixels, as `setSize()` did.
   - **Glyphs are placed on whole pixels:** advances and offsets from HarfBuzz are rounded, as
     glyph bitmaps aren't rendered at fractions of a pixel. HarfBuzz takes its advances from
     FreeType, hinted like the bitmaps, and adds the positioning of the font to them. Kerning
     smaller than half a pixel is lost, as it was with `FT_Get_Kerning()`.
   - **Fonts without shaping identify glyphs by their character** (`BitmapFont`, `SysFont`).
   - **Fallback:** `shape()` picks the first font of the chain with glyphs for all
     characters of a grapheme cluster, default ignorable ones aside. Whitespace stays with the
     font before it, and a cluster no font has gets the missing glyph (U+25A1, else `?`).
     `nominalGlyph()` does the same for single characters, for code that doesn't shape.
   - **Glyphs of the backup fonts are glyphs of the font** (Tord, 2026-12-10): a `GlyphId` has
     the glyph in its own font in the low 24 bits and which of the font and its backup fonts in
     the high 8 (OpenType glyphs are 16 bits, 24 with the extension beyond 64K glyphs; bitmap
     fonts use the character, 21 bits). `advance()`, `kerning()`, `glyphBitmap()` and
     `nominalGlyph()` are calls of `Font` that find the font of the glyph and ask it through
     protected calls each font implements, `_advance()` and so on. So `shape()` doesn't split
     text by font, nothing outside `Font` handles fallback, and text is drawn with the font it
     was shaped with. Kerning is 0 between glyphs of different fonts. `glyphId()` became
     `nominalGlyph()`, as it gives what the character map gives one character, not what text
     shows; `fontFor()` is gone.
   - **A font lists its backup fonts** (Tord, 2026-12-10), in the order they are tried, up to
     16 (Tord: more is never needed), kept in a small array in `Font`, and the place in the list
     is the font's 8 bits of a `GlyphId`, 0 being the font itself. Where a font had one backup font that could have one of its own, the backup fonts
     of a backup font are now not used: a font's fallback is what it lists, no walking of
     chains, and each font answers only for its own glyphs. Glyph 0 never gets the 8 bits, so 0
     is "nothing" whichever font, and the mask stays inside `Font`.
   - **`Printer` doesn't shape;** it prints character by character with fallback and kerning.
   - **Underlines and strikethroughs are where the font puts them** (2026-12-07): text layouts
     take their place and thickness from `FontMetrics` of the font of the style, which
     `FreeTypeFont` reads from the font (`post` and `OS/2` tables) and other fonts make up as
     layouts did before. Fallback fonts within the text don't move the line.
   - **The plugin interface keeps the old font calls** in their places, implemented by the
     host on the new API, and has the new ones at the end, as its compatibility rules ask.
     A `PluginFreeTypeFont` wraps the backup fonts of its font too.
   - **Unicode segmentation is in Wax, its rules in an extension** (`Unicode::`, `wax_unicode.h`;
     Tord, 2026-12-09, to keep Wax lean). Wax has simple rules: codepoints and the common
     combining marks, breaks after spaces, all left to right. SheenBidi and libunibreak are in
     the `unicodetext` extension, about 230 KB of code and tables, a quarter of what Wax was with
     them, and an application installs them with `Unicode::setRules( unicodeTextRules() )`. The
     WonderApp frameworks do. A plugin gets those of its host through the plugin interface, so
     plugins don't carry the libraries. This replaces the build option `WAX_UNICODE_TEXT`.
     `Unicode::bidiLevels()` gives text without right-to-left characters or directional controls
     level 0 at once, without SheenBidi, which allocates.
   - **Shaping writes to a buffer of the caller** (Tord, 2026-12-09), so that drawing text
     allocates nothing, which a vector in the API would have built in. `Font::shape()` goes on
     from a `ShapeCursor` and writes as many whole clusters as fit. It always uses the backup
     fonts (Tord, 2026-12-10): a font without them has none to use, so a second call without
     fallback isn't needed. What a font implements is the protected `_shapeGlyphs()`, for its own
     glyphs from a glyph number on; `FontInternals` reaches it for the plugin interface, as
     plugins do fallback themselves. Going on by glyph number rather than by text position needs no safe places to
     break the text, and `FreeTypeFont` keeps its last shaping in its HarfBuzz buffer, so a text
     is shaped once however small the buffer is. Shaping another text with the same font in
     between costs shaping again, not correctness. `Unicode::scriptRuns()` writes to an array the
     same way. Drawing text and numbers, moving the caret and hit-testing allocate nothing once
     glyphs are in the cache (allocationTest), apart from lines of more than 128 clusters, whose
     clusters go on the heap.
2. **Done:** `FlowTextLayout` shaping runs and keeping the glyphs, caret within ligatures by
   grapheme. What was decided on the way:
   - **The text is shaped into segments**, each of one font at one size, or a tab. A text
     is split where font or size changes, at hidden and substituted runs and at control
     characters. Styles that only change color or decoration don't split it, so a word in
     two colors is still shaped as one. Each part is shaped with fallback.
   - **Glyphs are kept per text** (`TextData::shaping`) and shaped again when the text, its
     styles, its scale or a size that depends on its state changes. Asked for its size at
     another scale, a text is shaped for it on the side.
   - **Everything walks clusters:** line breaking, rendering, hit-testing and caret
     positions go through `ClusterWalker`. A cluster of several graphemes, like a ligature,
     is split into cells of the same width that the caret can go between.
   - **Line metrics come from the fonts of the styles,** not the backup fonts, as before.
   - **Edits shape and lay out again only the paragraphs they touch** (2026-12-04). What is
     before them is kept and what is after them is moved, as nothing in a paragraph depends on
     text outside it: bidi levels, scripts, Unicode breaks and lines all stop at hard newlines.
     If the markup changed outside them (as typing `*` in Markdown can) or a newline turned
     substituted or not, everything is shaped again. Unwrapped lines are kept too when text
     wraps, for the default size. A test makes hundreds of random edits and compares the text
     with the same text laid out from scratch after each.
     Release build, Intel i5-12500T, text of 500 byte paragraphs: typing a letter in 100 KB of
     plain text takes 0.13 ms (16.6 ms when all was shaped), 0.07 ms in 1 KB. Markdown takes
     1.3 ms in 100 KB, most of it md4c parsing the whole text again. Setting a whole text of
     100 KB takes 16-19 ms. A paragraph is still shaped as a whole, so a single paragraph of
     100 KB without newlines costs as much as the whole text.
3. **Done:** grapheme clusters for caret and delete, line breaks by UAX #14, words by UAX #29.
   What was decided on the way:
   - **Flags for each byte** (`Shaping::charFlags`): where graphemes, words and lines may
     begin, worked out with the glyphs for the whole text, hidden markup included.
   - **The caret moves, and Backspace and Delete erase, a grapheme at a time.** Some
     platforms erase a codepoint with Backspace in Indic scripts and after combining marks;
     not done.
   - **Words are those of UAX #29.** Next and previous word stop at words of letters and
     numbers (`Unicode::isWordChar()`, from SheenBidi's general categories), skipping
     whitespace and punctuation, and at newlines. Ctrl+Backspace and Ctrl+Delete erase to
     there, which they didn't do before.
   - **Lines break where UAX #14 allows,** before the cluster or in the hidden text before it,
     so also after hyphens and between ideographs, and not before closing punctuation.
     Without the rules of the unicodetext extension only after spaces and tabs, as before.
   - The flags made an edit about a quarter slower: 0.7 ms for 1 KB, 5.6 ms for 10 KB and
     54 ms for 100 KB with the Debug build.
4. **Done:** bidi: lines reordered for display, caret and selection in mixed text, alignment to
   the start and end of a paragraph. What was decided on the way:
   - **Paragraphs end at newlines** that aren't substituted, and get their direction from
     their first strong character, or from `direction` in the Blueprint of the layout
     (`TextDirection`). Levels come from SheenBidi, and the text is also split by script
     (UAX #24), so each part is shaped with its direction and script.
   - **Glyphs of right-to-left parts are stored in the order of the text,** so line breaking
     doesn't care about direction, and drawn last first. Each line is reordered by rules L1
     and L2 when displayed or measured (`_visualClusters()`), cluster by cluster.
   - **Text layouts have `alignX` and `alignY` instead of `placement`** (Tord, 2026-12-07),
     two `Alignment`s: Begin, Center, End and Justify. Begin and End of `alignX` are where lines
     begin and end, so right-to-left paragraphs align right by default, as "start" and "end" in
     CSS, without giving West and East of `Placement` another meaning. First West and East were
     swapped for right-to-left paragraphs, which Tord didn't want.
   - **Justified text** (Tord, 2026-12-07): `Alignment::Justify` of `alignX` stretches lines
     that wrap to the width by widening their spaces and no-break spaces, not the last line of
     a paragraph, nor spaces at the end of a line or before a tab. Done when lines are reordered
     for display (`_visualClusters()`), so drawing, hit-testing, the caret and selections all
     get the stretched spaces. A line with an ellipsis isn't stretched.
   - **Text without spaces is justified between its letters** (2026-12-07): Chinese, Japanese,
     Thai, Lao, Khmer and Myanmar, by the gap between two of their letters
     (`Unicode::isWrittenWithoutSpaces()`), sharing the width with any spaces, as CSS does with
     `text-justify: auto`. Latin letters among them aren't spread. No kashida for Arabic (Tord):
     it is justified by its spaces, as browsers do.
   - **Lines make room for the backup fonts** (Tord, 2026-12-07, and as a rule of `Font`
     2026-12-10): `Font::lineMetrics()` has the largest ascend and descend of the font and all
     its backup fonts, and layouts and `Printer` use it for every line, with or without glyphs
     of the backup fonts. So the deep letters of Noto Naskh Arabic (0.63 em against 0.29 of Noto
     Sans) don't hang into the next line, and lines stay evenly spaced, but a deep backup font
     makes all lines taller. Fonts are not left out of it, as glyphs drawn beyond their line
     would make every redraw and clip allow for them. `metrics()` stays the font's own, with
     its underline. Glyphs reaching beyond the metrics of their own font, like some marks of
     Devanagari, still can.
   - **Long words break between clusters** (Tord: only Latin needs to, for URLs): ligatures stay
     whole, and the last letter of the line is measured without its kerning against the letter
     after, so lines aligned right or centered end where the letters end.
   - **The caret goes with the character of the higher bidi level** where the direction
     changes (2026-12-04, after Tord's testing): the leading edge of the character at its
     offset, or the trailing edge of the character before if that one is more deeply
     embedded. So the caret stays right after Latin letters typed into Arabic text, and the
     two ends of an Arabic word in English text are two places, not one place twice. Before,
     it always went at the leading edge of the character at its offset.
   - **Left and right move on screen,** to the next place to the right or left, through
     right-to-left text letter by letter, and to the next or previous line in the order of the
     text at the ends of a line. They never stop twice at one place: of offsets at the same
     place, as around a mark of no width, the first in the text is taken.
   - **The caret has a side** (`CaretSide`, 2026-12-04): which character it goes with where
     the direction changes, the one before (`Before`) or after (`After`) its offset. `Auto`
     is the rule of the higher level above. `EditableText` keeps it with the caret: moving
     right the caret goes with the character on its left, moving left with the one on its
     right, a click with the character clicked, Home with the first character of the line,
     End with the last, and typed text with what was typed. `TextItem::_caretSide()` tells
     the layout, and the `TextLayout` calls that move the caret have overloads that take and
     return it. The old ones still give what they gave, as they have no side to keep.
   - **Typed text goes where the caret is shown** (`TextLayout::insertionOffset()`): the
     place of the caret at the far end of an Arabic word in English text is both the end of
     the space before the word and the end of the word, two offsets. Text goes with the one
     next to text of its own direction, by its first strong character, so Latin letters go
     after the space and Arabic letters at the end of the word. Text without a direction,
     like digits, goes at the offset of the caret.
   - **The ellipsis of a right-to-left line is at its left** (2026-12-04): the line keeps what
     fits from its beginning at the right, and the ellipsis goes left of that.
   - **Erasing goes by the text, not the screen:** Backspace and Delete use
     `TextLayout::caretPrevChar()` and `caretNextChar()`. They used `caretLeft()` and
     `caretRight()`, which in right-to-left text erased the wrong way.
   - **A space between Arabic and English text takes the direction of the paragraph,** as the
     bidi algorithm says, so in an English line it is on the right of the Arabic, and a Latin
     letter typed into an Arabic word in English text splits it in two parts that swap sides.
     Browsers do the same. U+200F (right-to-left mark) after the space keeps it with Arabic.
   - **An overwrite caret covers the character it overwrites** (2026-12-07), the one at its
     offset, wherever that is shown, while the insert caret goes where text is inserted. The
     layout gives the `Caret` the cell for `CaretMode::Overwrite` and the place of the caret
     for the other modes, so `Caret` is unchanged.
   - **Selections are drawn as the cells they cover,** so a selection across a change of
     direction can be in two or more pieces on a line.
   - Bidi made an edit about 7% slower: 0.75 ms for 1 KB, 6.3 ms for 10 KB and 57 ms for 100 KB
     with the Debug build.
5. **Done:** color glyphs: `ARGB_8` cache surfaces, drawn without the tint of the text color,
   bitmap strikes scaled (CBDT, sbix) and COLRv0. COLRv1 later. What was decided on the way:
   - **`BitmapCache` has surfaces of both formats,** `getCacheSlot(size, format)`. Its limit is
     now kept as it grows, by removing the oldest surfaces, which it wasn't before. Surfaces
     removed during a frame live on until the session ends, as `DeviceGen2` retains what a
     session uses.
   - **Bitmaps of fixed sizes are scaled** from the size closest above, or the largest, by
     averaging the pixels they cover, and stored with straight alpha. Other sizes are tried if
     a glyph has no bitmap in it.
   - **Fonts with color glyphs take their advances from the metrics of the font,** scaled to the
     size, not from FreeType's hinted or bitmap advances, which don't fit glyphs that are
     scaled.
   - **Color glyphs only take the alpha of the text color,** in layouts, `NumberLayout` and
     `Printer`.
   - **Emoji presentation:** U+FE0F after a character asks for a font with colors among the
     fallback fonts, U+FE0E for one without.
   - **Spaces belong to the font of the text** (2026-12-04, after Tord found bitmap fonts
     drawing a glyph for them): every font counts as having space characters, from a glyph or
     its whitespace advance, so spaces are never shown as the missing glyph and never take the
     width of a backup font, such as the wide spaces of emoji fonts. They are kept in the
     shaped text, as HarfBuzz uses them as context (kerning against a space, the forms of
     Arabic letters next to one) and the caret needs them, but layouts don't draw them.
     `Unicode::isSpace()` is the space separators (Zs).
6. OpenType features and language in `TextStyle`, variable fonts, IME composition.
   - **Features are given by their OpenType tags** with a value (Tord, 2026-12-03), like
     `tnum` = 1 or `liga` = 0, rather than named flags, so every feature of a font can be used.
     `FontFeature` and `fontTag()` in Wax, a list in `ShapeSpec`.
   - **Features and language are in `TextStyle`** (Tord). A feature of an inner style overrides
     the same feature of outer ones, others add up, at most 8 (`TextAttr::c_maxFeatures`). The
     language is inherited if empty. Text is shaped apart where they change. Line breaks take
     the language of the base style of the text.
   - **`NumberLayout` shapes with `tnum`** unless its style sets it (Tord: it will be reworked).
   - **Variable fonts: one font object per setting of the axes** (Tord), in the Blueprint of
     `FreeTypeFont` (`namedInstance`, `variations`), rather than settings per call. Fonts of the
     same Blob share nothing but the Blob: each has its face and glyphs. The coordinates of a
     named instance are read from the font and set with the variations, as FreeType 2.14 leaves
     advances at the default for a face opened as a named instance.
   - **IME composition for SDL3 first** (Tord), the other frameworks later. `TextCompositionMsg`
     from `InputHandler::putComposition()`. `EditableText` puts what is composed into its text
     where the caret is, replaces it as it changes and when committed text comes, and takes it
     away if the composition ends empty or focus is lost. Keys don't edit while composing, as
     the input method uses them. The layout underlines it (`TextItem::_composition()`). Where
     the caret is goes to `HostBridge::setTextInputArea()`, so the window of candidates is next
     to it. SDL3 is told that the application shows the composition
     (`SDL_HINT_IME_IMPLEMENTED_UI`). Text input stays on for all windows, as before, rather than
     only while an editor has focus, since applications may take `TextInputMsg` elsewhere.

### GPU backends

The GPU backends (GlBackend, DX12Backend, MetalBackend, VulkanBackend) each turned the command
stream into GPU work in their own way, so every feature was written four times. GpuBackend
(`wax/source/wax_gpubackend.h`) now does what doesn't need the graphics API, and all four are
built on it and draw with the same HLSL shaders (`wax/extensions/hlsl`). The steps were:

1. **Done:** DX12Backend onto GpuBackend and GpuEdgemap. What is left in it is its root
   signature, descriptor heaps, resource states, device loss and the hooks GpuBackend calls.
2. **Done:** MetalBackend onto GpuBackend and GpuEdgemap. Decided with Tord: its shaders
   are the HLSL, turned into MSL by DXC and SPIRV-Cross (`metalgfx/compile_shaders.py`) and
   checked in, as MoltenVK does it, rather than MSL of our own adapted to GpuBackend. The MSL is
   unreadable, but nobody edits it, and there is one shader source for three backends. Costs:
   macOS 11 (MSL 2.3, for discard to work as in D3D), and pipelines branch on constants like
   DX12 and Vulkan instead of Metal function constants. Each shader is compiled the first time a
   pipeline needs it, with fast math off as the shaders are written for. Both tested by Tord with
   gfxdevicetester on 2026-11-10.
3. **Done:** GlBackend onto GpuBackend and GpuEdgemap. Its hooks record what to do, and
   endSession() uploads the buffers once and plays the recording back, as GL did it before. The
   constants are plain uniforms, set per program when they change: one uniform buffer for all
   draws of a session, bound a range per draw, made llvmpipe copy the whole buffer for every draw.
   Decided with Tord: its shaders are
   the HLSL too, turned into GLSL 3.3 by DXC and SPIRV-Cross (`openglgfx/compile_shaders.py`),
   which also fixes up what GLSL 3.3 lacks: storage buffers become buffer textures, varyings get
   names, and y is flipped for surfaces. GL stays at 3.3, and with that on macOS. GL 4.3 would have
   needed no fixing up, but has no macOS. Code only for GL goes inside `#ifdef WAX_GLSL` in the
   HLSL, so far the vertex input of `vs_warp.hlsl`.
4. **Dropped:** giving GLSL and MSL the file split of the HLSL, as both are generated from it.

For GlBackend, still to do:

- **Timing on GPUs.** gfxdevicetester passes on Windows, on a 2013 Mac Pro and on llvmpipe, but
  has only been timed on llvmpipe, see KNOWN_ISSUES.md.

For MetalBackend, still to do:

- **Reusing buffers.** Each session creates its vertex, color and extras buffers anew, as
  MetalBackend did before, and lets its command buffer keep them until the GPU is done.
- **Smaller MSL, if compiling it at startup turns out slow.** DXC unrolls the loops of the
  shaders at -O3, which makes the MSL about 1 MB. Metal would optimize -Od SPIR-V as well.

For VulkanBackend, still to do:

- **Replacing a lost device,** as DX12Backend::setDevice() does. A lost device is reported and
  rendering stops.
- **A memory suballocator.** Every buffer and image has an allocation of its own, which stays
  well within limits for a GUI, but Windows drivers can have as few as 4096 allocations.
- **wappsdl2vk,** a Win32 framework, and running on Windows at all.

For SdlGpuBackend, still to do, see "SdlGpuBackend" under Decided:

- **What differs with Vulkan on Windows,** see KNOWN_ISSUES.md: the tests of blend modes with the
  Vulkan driver of an Arc B580. It has drawn with D3D12 and Metal since 2026-11-25, see
  "SdlGpuBackend" under Decided.
- **Timing on other GPUs than Intel UHD 770,** where it is as fast as VulkanBackend but for the
  fixed cost of a session, about 0.1 ms more, from a command buffer of its own.
- **A lost device,** which SDL_GPU doesn't tell us about. Restorers are never called.

### GPU surfaces: left after "pixels kept once"

"GPU surfaces: pixels kept once" under Decided is done but for this:

- **It went into v4 from gl-shape-performance,** in one piece with what has no API change (Tord,
  2026-11-24: "just move on with 2 and 3 locally", 2026-11-25: "you can merge branch to v4").
  breaking-changes has none of it: not the restorer, `buffered` leaving, nor what went out of
  GlSurface and MetalSurface.
- **`loadSurface()` of WonderApp gives no restorer,** so what it loads keeps its pixels (Tord,
  who plans to change its API). Until then, what an application loads through it takes twice its
  pixels on all backends, which on GlBackend is more than before.
- **Restorers are only called by DX12Backend,** which is the one that replaces its device. On
  the others a restorer says the same about what to keep, and is called once they can replace
  theirs, see "VulkanBackend: a lost device stops rendering for good" in KNOWN_ISSUES.md.
- **Alpha in one pass:** pixels with alpha written to a surface with restorer are gone through
  twice, for the alpha map and for premultiplying, where one function could do both.
- **Alpha without the second pass:** a flag for pixels the producer has premultiplied, or a
  texture with straight alpha that the shader multiplies, which is right at 1:1 and with nearest
  sampling but lets the color of transparent texels in at edges when scaled.
- **Video as YUV planes, and decoding on the GPU.**
- **Writing into the texture without staging on integrated GPUs.** Each API has something for it
  as I recall (`WriteToSubresource()`, `VK_EXT_host_image_copy`, `replaceRegion`), not looked up.
- **`RGB_565` textures for sRGB pixels,** which Tord would rather have where the driver has them.
  No API has an sRGB 565 format, so it takes decoding in the shaders and pipelines for it.

### Edgemaps

**A note on names.** On 2026-12-02 the edgemaps that were, made of columns of segments, were
taken out, and rastermaps were given their name: `Rastermap` is `Edgemap`, `RastermapWave` is
`EdgemapWave`, `drawRastermap()` is `drawEdgemap()` and so on, see "Edgemaps taken out, and
rastermaps given their name" under Decided. What was written in this file before that date
has the names of its time and is left so: there a rastermap is what the code now calls an
edgemap, and an edgemap, `Edgemap`, `EdgemapWave`, `EdgemapRing` or `EdgemapBox` is one of
those that were taken out. The sections named "Rastermaps" under Decided are those.
KNOWN_ISSUES.md has the names of today. The state with both is the tag
`rastermaps-checkpoint-3`.

Left to do, in the names of today:

1. **Curves** flattened into polygons and polylines by shared code, for EdgemapFigure and
   EdgemapPolyline to take, and an outline around a wire, which is a second outline inside
   the first.
2. **Faster for figures of many shapes,** see "Edgemaps: figures of many shapes are slow" in
   KNOWN_ISSUES.md: looking for crossings when a figure is generated, and rows of many short
   runs in many colors when it is drawn. On GPU a search for the first edge at a pixel, as a
   shader of its own, see "Rastermaps: the generators ported" under Decided.
3. **Time it on a CPU without FPU.** Rows are drawn in 32-bit math for that, see Decided, but
   nothing has been timed there, and EdgemapPolyline works out its outline in 64 bits.
4. **Through a Warpmap on an Intel Arc** they took 2.1-2.2 times what the edgemaps that were
   took, where it was 1.4 times on a UHD 770. Not looked into, and nothing to compare with
   is left but the tag.
5. **EdgemapRing and EdgemapBox:** an update that writes only what has changed, and rings of
   many slices made faster, see "EdgemapRing and EdgemapBox: what is not as it is to be yet"
   in KNOWN_ISSUES.md. And writing into an edgemap, which is 40% of making a box.

### Warpmaps

- **Warpmaps as triangle meshes,** replacing the grid of nodes so that the number of triangles
  follows the shape: one or two for a PerspectiveWarp, single quads along the straight sides of
  a RoundedRectWarp. Each vertex has a position in the Warpmap and u, v and w (w for
  perspective, interpolated with u and v and divided per pixel or per short run). Done in steps:
  1. **Done:** the Warpmap class and its definition, ReferenceBackend, the stream format, the C
     API, the plugin interface and the tests. Generators still calculate a grid of nodes and make
     two triangles of each cell, with cells sqrt(2) smaller than before to stay within precision.
  2. **Done:** PerspectiveWarp as the quad of its corners with weights, a pixel larger for
     antialiasing and clipped just before the horizon and to the Warpmap, in a fan of at most 7
     triangles. Exact everywhere, so its cell size and precision are gone. Generators can make
     their own mesh through `_meshSize()` and `_generateMesh()`.
  3. **Done:** SoftBackend and LinearBackend set up triangles when the content changes
     (`SoftWarpmap::Setup`) and draw them row by row, with their edges stepped exactly from row
     to row, in spans classified outside/solid/mixed. GlBackend keeps the mesh of a GlWarpmap on
     the GPU as it is, in its own vertex and index buffers, and draws it once per clip rectangle
     with that as scissor.
  4. **Done:** meshes that follow the shape. CircularWarp and RoundedRectWarp share a band along
     an outline of straight sides and corners (`WarpGenerator::_bandMesh()`): quads along the
     sides, sectors split across the band around the corners, polygons where the band reaches
     past the centers of the corners, all the way around and a pixel beyond the band. CylinderWarp
     is strips along its axis, narrower towards the rims. The grid of nodes that generators could
     implement instead was removed once none did: `_meshSize()` and `_generateMesh()` are what a
     generator implements. A grid builder for making meshes by hand would share vertices between
     cells and is a helper of its own, not part of WarpGenerator.
  5. **Done:** DX12Backend and MetalBackend keep the mesh as GlBackend does, with the vertex
     shader reading the vertices from the buffer of the Warpmap, drawn with its triangles as index
     buffer. Both are tested.

  Decided so far:
  - **Vertices in spx:** positions in spx of the Warpmap, u and v in spx of the source as the
    nodes are now, not multiplied by w. w is a separate fixed point weight per vertex, 1.0 for
    no perspective, of which only the ratios within a triangle matter. Backends multiply u and v
    by it when setting up triangles. A grid builder for making meshes by hand comes later.
  - **Software backends divide for perspective every 16 pixels** along a row and interpolate
    linearly in between. Interpolating over L pixels is off by about L^2 / (4 * d), d being the
    distance to the horizon in pixels, so runs close to the horizon are shorter: 1, 2, 4, 8 or
    16 pixels, chosen for each run from W at its start to keep within a quarter of a pixel (not
    once per triangle, which gave short runs all over a plane near the horizon). Runs with a
    border of the source or an edge of an edgemap in them are split into runs that keep within
    1/64 of a pixel, since a quarter of a pixel shows as a quarter of the coverage of a pixel along
    a border. Keeping interior runs within 1/16 of a pixel too was tried: it halves how much
    colors swim over sharp textures, but drew a steep floor 50% slower (`c_runShift` in
    `wax_softbackend_warp.cpp`), so it stays at a quarter of a pixel for now.
  - **Software backends work out triangles when the content changes,** including where each edge
    starts and how it steps from row to row, so that drawing steps them without divisions, in 32
    bits but for the column. Edges along a row only limit the rows of a triangle. Only triangles
    with pixels are kept, perspective data only for those in perspective, and only the triangles
    on the rows being drawn while drawing: 190 KB for a thick ring of 992 triangles rather than
    480 KB. Without `__int128`, values are worked out in 64 bits where they fit, with the same
    rounding, which makes setting up the ring 9 times faster on a CPU without it.
  - **Spans are cheap to set up,** as a triangle costs a span on every row it crosses, which
    for small or thin triangles costs more than its pixels. Drawing triangle by triangle rather
    than row by row wouldn't change that, as a triangle is still drawn a row at a time, and would
    lose joining spans across triangles into runs (edgemaps) and touching each canvas row once.
    Without perspective, the steps of a triangle are rounded and limited once when it starts,
    spans are made in place without clearing them, pixels drawn straight onto the canvas are only
    marked when not all of a span is, and the triangles of a row are kept sorted by merging those
    starting on it with those from the row above. 6-9% fewer instructions and 5-13% less time for
    blits of rings, balls and lenses, with the same pixels.
  - **Perspective runs divide once per point:**  - **Perspective runs divide once per point:** positions and derivatives at the start of a run
    share one W, which a reciprocal (one division) divides by exactly, with a few steps of the
    remainder, and steps along a run are divided by its length with a shift where it is a power of
    two, as runs mostly are. Results are the same as with divisions. Coverage of a pixel
    (`halfPlaneCoverage()`) keeps its 32 bit divisions, which CPUs from the 68020 on do in
    hardware, as a reciprocal would cost about as much and give other results.
  - **PerspectiveWarp stays in floating point,** a few dozen operations per generate for a mesh of
    at most 9 vertices, a couple of milliseconds per generate without an FPU. Turning the corners
    (`rotated()`) is in integers.
  - **Vertex positions are within +-2^23 spx** (131072 pixels), so that the steps of edges fit in
    32 bits in software backends and positions are exact as floats in GPU backends.
  - **Perspective in the software backends is limited to u and v within 32768 pixels of the
    source from the first corner of a triangle,** so that W * (u - u0) fits in 64 bits with
    weights scaled to 2^28. Setting up triangles uses 128 bit products, `__int128` where the
    compiler has it.
  - **No overlapping triangles.** A Warpmap stays a map from each pixel to at most one position
    in the source, with no depth or draw order. Overlapping triangles give undefined rendering:
    nothing checks for it, and generators don't make them.
  - **Triangle edges are not antialiased.** Each pixel belongs to exactly one triangle (shared
    vertices, no T-junctions, a fill rule for centers on an edge), and coverage still comes from
    where the position leaves the source or crosses an edgemap edge, as with the grid. The mesh
    reaches about a pixel beyond the drawn shape, with u and v continued outside the source, so
    that coverage is 0 at its border.
  - **Fill rule:** top-left, as GPUs have it. A center on an edge belongs to the triangle that has
    it as a left edge, or as a horizontal top edge. Centers are 32 spx into the pixel and vertex
    positions are whole spx, so the test is exact with integers.
  - **The triangle that draws a pixel gives positions over the whole pixel,** also where the
    pixel reaches outside it, for coverage as well as colors. Backends estimate coverage from the
    derivatives of that triangle's mapping, and ReferenceBackend samples it.
  - **Counts are fixed when created, content isn't.** The number of vertices and triangles is in
    the Blueprint. Vertices, triangles and periods can all be changed, periods on their own too,
    since u and v are no longer stored brought into the period: they are wrapped after
    interpolation. Unused triangles have all corners in one vertex and draw nothing.
  - **Sizes of the pieces of a band** are chosen for the least work in a software backend, which
    goes by the rows each triangle covers: the number of quads times their length along the
    outline plus their size across. Fewest triangles gave thin slivers, as long as the band is
    deep, which drew a thick ring 1.5 times slower. Precision is shared between how the outline curves
    within a sector (r * a^2 / 8) and the diagonals of its triangles (a * h / 4).
  - **Shape and precision fix the number of triangles,** so changing the radii of a ring or the
    outline of a frame can make generate() create a new Warpmap. Angles, spans and offsets don't
    change it, since the mesh always goes all the way around.
  - **GPU backends keep the mesh as it is** and let the GPU set up the triangles: vertices with
    u * w, v * w and w passed on without perspective correction, so they are linear over the
    canvas, and the position in the source as their ratio at each pixel, with derivatives from
    theirs, which are exact. Updating copies what changed, with nothing worked out on the CPU, and
    drawing only gives where, the source offset and the periods. u and v are relative to those of
    the first vertex, to keep the precision of floats. Working out a mapping per triangle on the
    CPU, which GlBackend first did, took four times the memory and a quarter of the time of an
    update of a thick ring.
  - **Corners of triangles are 16 bits,** a hard limit of 65536 vertices and twice as many
    triangles, which is more than any shape needs. Halves the memory of triangles everywhere and
    is the index format of the GPU buffers. Generators make their pieces larger to keep within it.
  - **Stream format:** `WarpmapUpdate` gives flags, ranges of vertices and triangles and the
    periods, followed by `WarpmapVertices` (sequences of all x, y, u and v, and w only if the flag
    `WarpmapFlags::Weights` is set) and `WarpmapTriangles` (sequences of all a, b and c), compressed
    by MeshCompressor. The sender leaves the weights out when all of an update are 1.0. Replaces
    `WarpmapNodes`, without backwards compatibility. Unknown flags are ignored.
  - **MeshCompressor** replaced NodeCompressor, whose prediction (left + above - above left in
    rows of pairs) was made for the grid of nodes: in a row of a vertex, left is another of its
    values. Each sequence is predicted from its own values a lag back (1 to 32, a column of the
    mesh for most generators), as they are or continuing their change, chosen per sequence by
    trying them on 128 of its values, with runs of zeros in two bytes. The corners of
    triangles are then almost all zeros. A thick ring streams in 1.6 KB rather than 7.9 KB
    (10.1 KB with weights and NodeCompressor), better than zlib or lzma on the same data.
    Encoding takes about 90 us for it on x86, mostly trying lags; trying lags 1 to 64 on 256
    values would save 8% more for eight times that. The 128 values are 8 windows of 16 spread
    over the sequence, as the start of a mesh is often unlike the rest: a BallWarp is a grid
    followed by vertices along its outline. That made balls 10-20% and rings 7-13% smaller, at
    the same speed, within 8% of trying lags on whole sequences, which takes 5 to 25 times as
    long. 4 windows of 32 did worse on small balls. A short stretch unlike the rest can still fall
    between the windows, see KNOWN_ISSUES.md.
  - **Vertices have coverage** (0 -> `coverageOne`), interpolated linearly over a triangle without
    perspective and multiplying the coverage of each pixel, for outlines that aren't borders of
    the source, such as of a ball covered by a map. A row of triangles from full coverage half a
    pixel inside an outline to none half a pixel outside it gives the coverage of a straight edge.
    Software backends only fade triangles that have a corner below full coverage, in spans drawn
    as mixed, so the rest costs nothing; GPU backends multiply by it. A vertex is 24 bytes, and the
    stream only sends coverage (`WarpmapFlags::Coverage`) when an update has any below full.
  - **Weights stay in Warpmap::Vertex** also for meshes without perspective, rather than a
    Blueprint flag that leaves them out. Software backends find out which triangles have
    perspective from the weights of their corners when setting them up, which a flag for the
    whole mesh wouldn't improve on, while GPU backends would need a second vertex layout and
    shaders for it. Leaving them out would save 4 of the 24 bytes of a vertex, so it is only done
    in the stream.
- **WaveWarp:** straight waves (amplitude vector, wavelength, angle, phase) with envelopes
  (none, pinned at the start like a flag, pinned at both ends). Animated with `setPhase()`
  and generating again, or for waves without an envelope by `travel()`: generated one
  wavelength larger and drawn shifted by whole pixels with a matching source offset and a
  clip. Then **RippleWarp** for rings spreading from a point (regenerated per frame). To stay
  solid at the borders, they map onto a source inset by the amplitude rather than a clamping
  edge mode.
- **Filtering when shrinking** hard, such as near the horizon of a PerspectiveWarp or the rims
  of a CylinderWarp. Mostly backend work.
- **Skipping empty or fully covered parts** of a Warpmap, worked out by the backends from the
  triangles, if measuring on real hardware shows that it pays off.
- **Perspective for CylinderWarp,** and a warp along a path.
- **Room to extend before the backend API and stream format freeze:** a flags word in the warp
  commands and plugin functions (unknown bits ignored, so new ones may only add things whose
  absence looks acceptable, such as sub-pixel placement, filtering hints or shading), and
  Warpmap chunks that skip trailing bytes they don't know. `WarpmapUpdate` has a flags field,
  the rest is not done yet; to be settled before the freeze.

## Decided

### Text system (2026-10)

- **UTF-8 everywhere.** Text is stored and passed as UTF-8 `std::string`/`std::string_view`.
  Invalid UTF-8 is replaced with U+FFFD when set. `Utf8::` in Wax has the helpers.
- **Byte offsets.** All character offsets between components and layouts are byte offsets.
  The `TextLayout` decides which offsets are valid caret positions.
- **Markup is part of the text** and interpreted by the `TextLayout`. `PlainTextLayout`
  interprets nothing. `MarkdownTextLayout` interprets CommonMark through md4c (vendored,
  unmodified, `wondergui/source/textlayouts/md4c`).
- **`FlowTextLayout`** is the shared engine: line breaking, rendering, hit-testing and caret
  movement through a single cursor. Subclasses only implement `_parse()`, producing styled
  runs (possibly hidden or shown as one substitute character) and indented blocks.
- **Styles stack** in this order: default style, widget style (the body text), block role,
  nested inline roles, then `State`. Undefined fields inherit. The widget style stays as the
  base style; the layout owns the styles of markup roles.
- **`TextStyle::sizeScale`** scales the inherited size when no size is set, for headings.
- **`TextDecoration` is a bitmask.** Decorations add up when styles stack; `None` removes
  inherited ones.
- **No per-character styling from code.** `setCharStyle()` and `CharBuffer`-style styled
  text are gone; styling comes from markup. Styling ranges without changing the text
  (search highlights etc.) was considered and not needed.
- **Editing Markdown** is done in source mode (`showMarkup`), where the layout maps every
  byte one to one.
- **Legacy GUI** keeps the old `Char`, `CharBuffer`, `CharSeq`, `String` and `TextTool`
  classes, moved into `wondergui/extensions/legacygui`. It is not getting new text features.

### Backends in `wg` (2026-12-09)

- **Users of WonderGUI should rarely need to tell Wax and WonderGUI apart.** Each backend has a
  header in `wondergui/source/base` (`wg_softgfx.h`, `wg_gfxstream.h`, `wg_openglgfx.h`,
  `wg_metalgfx.h`, `wg_dx12gfx.h`, `wg_vulkangfx.h`, `wg_sdlgpugfx.h`) that includes it and brings
  its classes and functions into `wg`. They are not in `wg_wax.h` or `wondergui.h`, as not every
  project builds every backend.
- **Only gfxstream is renamed:** its `Stream*` classes are `GfxStream*` in `wg`.
- **Left out:** helpers internal to a backend (`SoftShapes`, `SoftTint`, `DX12BufferPool`, the
  shader namespaces, the `.impl.h` kernel templates).
- **FreeTypeFont too:** `wg_freetypefont.h` brings it into `wg` the same way.

### ScrollCapsule (2026-11)

- **Scrolling doesn't need scrollbars.** `scrollX` and `scrollY` alone decide if an axis scrolls.
  Without a displayable scrollbar it still scrolls through the mouse wheel and `setViewOffset()`,
  and the scrollbar takes no space.
- **Minimum size along a scrolled axis** comes only from the scrollbar, not the child, and is
  0 if the scrollbar can't be displayed.

### Values that aren't finite (2026-12-17)

Came from a customer whose loudness meters send -inf dB for silence to an AreaScrollChart.

- **Infinite values are ordinary input where values are displayed,** not errors: -inf is what
  silence is in dB. The widgets take them, so that not every user has to clamp first.
- **In charts an infinite sample is right outside the display range,** far enough for its outline
  not to be seen, and lines go to its neighbours from there. NaN is right outside the floor.
  `Chart::ValueMapper` does this for all charts. Samples are kept as they are given, as where
  infinity is displayed changes with the range.
- **Finite samples outside the range are not moved to its edge,** which was suggested. It would
  change the slope of the lines from them to what is displayed, so that a curve of few samples
  would bend at the edges of the range when zoomed in. So a line to -1000 dB is steeper than one
  to -inf.
- **No assert for a display range where ceiling and floor are the same,** which also was
  suggested. A transition that turns a chart upside down passes through it. Setting one is an
  error by `throwError()` and is ignored, and `ValueMapper` handles the moment in a transition.
- **EdgemapWave and Edgemap limit what they are given** to `Edgemap::maxSamplePosition()`, as
  they are used without the charts too. There NaN is 0 for a wave.
- **`limit()` makes NaN its min,** which covers Meter, Slider, Knob and the rest that limit what
  they are given.

### EdgemapWave speed (2026-12-18)

- **NaN is checked with `std::isnan()`, not `x != x`, decided with Tord,** although `x != x` made
  converting float samples 20% faster with MSVC: the library is to be used in many projects, and
  `x != x` is false under fast-math. GCC and Clang may take `std::isnan()` as false too under
  `-ffinite-math-only`, so only a test of the bits of the float would hold there.
- **The origo of the samples is an offset and a factor,** `EdgemapWave::SampleTransform`, taken
  once for each call to `setSamples()` and not switched on for each sample. Converting is 25 to
  50% faster and the same for all origos.
- **`_drawLine()` applies one entry of the brush to all points before the next,** with a quarter
  of the step between two samples taken once for each sample. Before, each point went through
  the brush and divided again for every group of four entries. The loops have no branches and
  compare with `?:`, as MSVC doesn't vectorize `std::min()` and `std::max()` here, and it then does
  on plain SSE2. What it draws is the same to the spx, checked against the old code for every
  thickness. A 1 px outline went from 5.9 to 1.9 ns a point on a Core i5-12500T, a frame of a
  1000 px wave with two outlines from 18.7 to 11.1 us. The rest of the frame is mostly
  `importSamples()`.

### Warpmaps (2026-11)

- **Positions in the source and periods are in spx of the source.**
- **No backwards compatibility in the stream** with the grid format, since it was never used.
- **No cell size for the generators,** only `precision`. Cell size was the size of the cells of
  the grid of nodes. With meshes that follow the shape it meant something different for each
  generator (sectors and parts of a band, strips of a cylinder, pieces of a ball, rings and pieces
  of a lens), as a size in two dimensions for pieces that are seldom rectangles, and nothing for
  PerspectiveWarp. Generators choose their pieces from precision for their shape, such as a single
  piece along a cylinder's axis where positions are linear.
- **WarpGenerators** size their pieces from `precision` and generate with integers per vertex:
  CORDIC angles and sines, integer square roots, fixed point factors. Floating point is limited to
  converting the settings once per generate and choosing the layout when the shape changes, for
  CPUs without an FPU. The layout of a band and the strips of a cylinder are kept until what they
  depend on changes, so animating angles, spans or offsets doesn't work them out again. The mesh
  is written straight into the Warpmap in one pass, after counting it without the maths, with
  values that are the same across the band worked out once rather than for each vertex: 13 us
  rather than 45 us for a thick ring on x86.
- **Precision is the same for all generators:** the largest distance on screen between where a
  pixel shows the source and where it would exactly, measured as the error in the source through
  the inverse of the exact mapping. An audit with that one measure (a scratch tool, comparing
  each generator against its exact geometry at precisions 1 to 0.05) found CircularWarp and
  RoundedRectWarp at 0.7-0.9 of precision, LensWarp at 0.3-0.7 (rings given half of it), BallWarp
  over it (1.05-1.4) and CylinderWarp over it at fine precision, its strips being at least 2
  pixels wide and the last one at each rim taking up to a pixel more. Now all keep within
  precision with 10-40% to spare: pieces are sized for precision less 1/64 pixel
  (`_piecePrecision()`, now `_pieceTolerance()`), for rounding the vertices to spx; ball pieces span
  sqrt(3.4 * precision / r) rather than sqrt(4 * ...); lens rings get 0.7 of precision.
  Cylinder strips are laid out from the rims inwards, so what is left goes to the widest strip in
  the middle and finer precision never gives fewer strips; the last two are made as wide as each
  other, and the middle is one strip across where that keeps within precision. The tests check within precision
  itself, measured on screen (the 1.5 times allowed before came from the grid), and that finer
  precision never gives fewer triangles. Positions in the source are whole spx, so a magnified
  source limits precision to about magnification / 128 pixels, which is left as it is. Any
  precision above 0 is allowed; at several pixels, generators reach their least pieces (8 sectors
  of a ring, 16 x 8 of a ball, 16 around a lens) and the outline becomes a visible polygon. Balls
  and lenses had fewer, but pieces over 22.5 degrees went over precision (2.4 times for a lens
  with falloff at precision 8), as the estimates assume small angles.
- **Precision is 1 by default, and curved outlines are kept within half a pixel**
  (`WarpGenerator::c_outlinePrecision`, `_outlinePrecision()`, now `c_outlineTolerance` and
  `_outlineTolerance()`) whatever precision is set. Most
  GUIs are expected to use 1, hardly any finer than 0.5, and 2 where performance is short. Drawn
  side by side at 0.25 to 2, the inside of shapes off by 1-2 pixels hardly shows, while curved
  outlines and edges along them off by as much show as corners. Precision also hardly changes the
  time to draw on SoftBackend at these sizes, which goes by the pixels (1 -> 2 saves 0-15%), but
  halves generating, memory and streaming. So: sectors of rings and rounded corners keep their
  radii within half a pixel, which also keeps edges of edgemaps along them round; a lens has as
  many pieces along its rim as that takes, rings inside it fewer by precision; a ball adds points
  along its outline between the crossings of the grid (exact positions in the map found by turning
  the point back onto the ball), at most 2 * pi / sqrt(8 * p / r) of them, reserved only where
  the grid alone would leave the outline off by more. At precision 2: a 160 px ball 835 rather
  than 748 triangles, a gauge 56 rather than 48, a lens with falloff about 1.9 times as many, as
  its rim's pieces go for all its rings, with outlines off by at most 0.45 pixels rather than up
  to 1.05.
- **Precision is a quality factor, higher gives more triangles.** It was the largest position
  error in pixels, so a higher value gave fewer triangles, the wrong way around for a setting
  called precision. Generators now keep within `WarpGenerator::c_tolerance / precision` pixels,
  `c_tolerance` being 1, so the default 1 still means a pixel, 2 half a pixel and 0.5 two pixels.
  What 1 means can be tuned later by changing `c_tolerance` alone. Internally pieces are sized from
  `_pieceTolerance()` and `_outlineTolerance()`, in pixels. Values of precision in the entries
  above, written before this, are in pixels: precision 0.25 there is 4 now, 2 is 0.5 and 8 is
  0.125.
- **Lens rings have any number of pieces, not halvings.** They first had half, a quarter or an
  eighth of the pieces of the rim (11-19% fewer triangles for a bubble), which took halvings
  per ring, radius limits for each, a pass keeping neighbours within one halving, the rim
  rounded to a multiple of 8 and two ways to join rings. Once the rim got its pieces from the
  outline tolerance, removing that would have taken 36% more triangles at precision 0.5, 14%
  at 1 and 5% at 2 (ten lenses). Instead each ring has as few pieces as keeps it within the
  tolerance, at most as many as the rim, and at least a quarter more than the ring inside it
  where it has more, so that most rings have as many as the next. Two rings are joined by
  walking around both and taking the next piece of the one whose next piece has its middle
  first, which works for any numbers and makes their sides span at most half a piece of each.
  Where rings are as close as allowed and the change doesn't fit, a pass from the rim inwards
  gives the inner ring the pieces of the outer, moving the change inwards. Shorter code, and on
  the same ten lenses as many triangles at precision 0.5, 8% fewer at 1, 6% fewer at 2 and 7%
  fewer at 4. Single lenses range from 29% fewer to 47% more: most bubbles have fewer, while a
  plain glass (70 -> 103) and a falloff of 0.1 (286 -> 379) have more at 0.5, as halving could
  halve the ring at the inner edge of the outline. Tried and dropped: the ring at the inner edge of the outline with
  half of the pieces of the rim (13-16% fewer altogether, but the outline 0.8 pixels off, as
  its vertices don't line up with those of the rim as halving had them), placing rings for the
  pieces of the rim and reducing afterwards (too few reductions), and choosing per ring between
  its fewest pieces and those of the rim by triangles per pixel (more triangles altogether).
- **GPU warps bias positions by 1/32768 of a texel with Nearest sampling,** so that one exactly on
  a border between texels takes the texel after it, as in SoftBackend, rather than either one by
  how the interpolation rounds, which showed as lines where an edge of a Warpmap runs along such
  a border. SoftBackend has positions in steps of 1/65536 of a pixel, so a larger bias moves
  those it has just before a border: 1/1024 made GlBackend differ in more pixels than none,
  1/65536 to 1/32768 in the fewest (gfxdevicetester's Nearest tests from 139, 19 and 19 to 13, 7
  and 1). The GPU backends have it in the fourth value of the third extra, see GpuBackend.
- **Pieces are at least two pixels across.** Narrower ones are only needed where the source is
  squeezed into each pixel (the rims of a cylinder seen almost to its sides at fine precision, a
  steep falloff of a lens), where they don't show, as the source is still sampled once per
  pixel, but cost a backend for each row they cross. Positions there can be off by more than
  precision: up to 1.5 times it where the source is squeezed up to 4 times, more beyond. Compared
  by drawing over a sharp test image against meshes many times finer: one pixel and two differ
  as little where the source is magnified, while two take fewer rings for steep falloffs.
- **Animation without generating again** through source offsets: `CircularWarp::rotationOffset()`,
  `RoundedRectWarp::shiftOffset()` (in parts of the outline, not degrees),
  `CylinderWarp::rotationOffset()`, `BallWarp::rotationOffset()`. A LensWarp is moved by its
  source rectangle.
- **No culling of empty cells in the GPU backends.** Tried for OpenGL and reverted: the gain was
  questionable for the complexity. Metadata about skippable parts is the planned alternative.
- **No edge mode** (clamping positions outside the source). Generators that need solid borders
  map onto a smaller part of the source instead.
- **PerspectiveWarp:** the Blueprint has only the four corners where the corners of the source
  end up (any convex quadrilateral, counter clockwise mirrors). `rotated()` makes corners from a
  rectangle rotated roll, then turn, then tilt around a pivot and seen from an eye at a distance
  in spx (not a field of view), straight in front of the pivot unless given. Drawing a different
  back side, or hiding it, is left to the caller. Its mesh has weights proportional to the divisor
  of the projection at each vertex, scaled so that the largest is `Warpmap::maxWeight` for the
  most precision, and is cut off where the divisor drops to half of its lowest at the corners,
  which keeps it off the horizon. The mesh is made in floating point, a few dozen calculations
  per generate.
- **BallWarp:** a ball seen from far away (orthographic, no perspective), with an
  equirectangular map of the whole ball as source, periodic in its width, its middle facing the
  viewer. Turned by tilt (the north pole towards the viewer) and roll (clockwise on screen), spun
  around its axis by a source offset. The mesh is the grid of meridians and parallels cut by the
  outline: a cell is the polygon of its corners in front of the outline and where its sides cross
  it, fanned, with a ring of quads from those crossings out to coverage 0, on a circle half a
  pixel beyond the outline. Crossings are on a circle half a pixel inside the outline, so the ring
  antialiases it as a straight edge does; crossings are worked out on the sphere (where the
  meridian or parallel crosses it), not by interpolating between grid points. Each pole has a
  vertex for each cell around it, with the u of the middle of the cell. Pieces are the same angle
  all over the ball, sqrt(4 * precision / radius) radians, which keeps positions within
  precision also at the outline, where pieces are seen most from the side. The counts are the most the grid can have for
  its size and precision, unused vertices and triangles left empty, so tilting and rolling never
  makes a new Warpmap. Integer maths per vertex, as for the other generators.
- **LensWarp:** a round lens magnifying what is under it, drawn with a source rectangle of the
  same size at the same place, so that moving it takes no generating. One profile for all looks:
  magnification m within R * (1 - falloff), then a cubic Hermite curve to no magnification and
  slope 1 at the rim, which can't fold for m >= 1 (Fritsch-Carlson) and meets the surroundings
  without a seam. falloff 0 is a magnifying glass with a hard edge, 1 a bubble. Round only, and
  magnification only (no concave lenses), for now. The mesh is the middle as one polygon in a
  strip from top to bottom (linear there, and few triangles per row), rings through the falloff
  and a coverage ring around the outline. Every other ring is turned by half a piece, so the
  sides of the triangles between rings span half a piece, which halves how far positions turn
  where s changes fast between rings, and the rings can be further apart: 20-30% fewer
  triangles than rings in line, looking the same. Rings keep both the bend along a radius
  (|s''| d^2 / 8 / s') and that turn within 0.7 of precision, and are at least two pixels apart.
  Pieces along the rim keep the outline within precision; positions between the vertices of a
  ring are off by less, as the source follows the same circle. Rings close to the middle have
  fewer pieces, as few as keeps each within precision, see the next entry. Fewer than 16 pieces
  only within an eighth of the radius. Lenses measure 0.6-0.8 of
  precision where the source isn't squeezed. Altogether 30-55% fewer triangles than with rings in
  line, a pixel apart and pieces within half of precision, and 12-27% less time to draw on
  SoftBackend, with a largest difference against a fine mesh of 41-62 rather than 30-52 levels
  where the source is magnified. Rings 1/32 pixel apart kept steep falloffs within precision
  everywhere, but only where the source is squeezed many times into each pixel, which doesn't
  show, and took up to 4 times the triangles. The layout is in floating point, a few hundred
  operations when settings change, the vertices in integers.
  A LensCapsule widget, drawing a lens over a CanvasCapsule where the pointer is, comes later.
- **wax::Base,** not wax::Core, is the static base class of Wax. `wg::Base` inherits it, and code
  using both namespaces says `wg::Base` or `wax::Base`.

### GPU backends (2026-11)

- **What doesn't need the graphics API is shared,** where it was written for each backend:
  GpuTools (decoding state changes, blur taps, lines without caps), GpuShapes, TintTools, and
  GpuBackend and GpuEdgemap, which do the whole command stream and the content of edgemap
  buffers through a dozen protected methods a backend implements. Those methods are called per
  draw, not per vertex, so being virtual costs nothing measurable. What does need the API stays
  in each backend, duplicated in structure where the APIs are alike, as that is where they differ
  in ways that matter for reliability: lifetime of resources, synchronization, device loss.
- **Blending and the choice of pipeline are GpuBackend's too.** `_blendState()` works out the
  fixed-function blending of a kind of draw, blend mode and kind of canvas in factors and
  operations of its own, which each backend turns into those of its API with a table. It is the
  only place the blend modes are mapped to the GPU blender, where all four had a copy of it.
  GpuBackend drops draws with Ignore and normalizes the blend mode before it asks the backend to
  bind a pipeline (`_bindPipeline()`), and `_pipelineKey()`, `_vertexShaderName()`,
  `_pixelShaderName()` and `_nbVertexAttributes()` are what the backends tell pipelines, shaders
  and vertex inputs apart by. All four find their shaders by those names, VulkanBackend from a
  table CMake makes of `vulkangfx/spirv`. An alpha only canvas gets the factors of alpha in their
  color form for its colors, which serves the R8 of GL, Metal and Vulkan and the A8 of DX12
  alike. DX12Backend offers all four vertex inputs to every vertex shader, as D3D12 wants each
  one a shader declares, also those it doesn't read. Vulkan and Metal only get those a shader
  reads, as DXC removes the unused one from their shaders. gfxdevicetester gives the same
  results as before the change on all four: DX12Backend and GlBackend on Windows (Arc B580),
  VulkanBackend on Linux (Intel UHD 770 with Mesa, validation layer on and silent) and
  MetalBackend on a Mac (x86_64, Debug), each at bcf58e51 against d155b18a.
- **What GpuBackend tells the error handler of once, it says once for each backend**
  (`_firstReport()`, a bit for each kind in `m_reported`). They were statics of the functions, 17
  of them, so once for the process: a second backend said nothing, nor did one that came after a
  device was replaced. A buffer that is full is told of once for each kind of draw it drops.
- **A session without one of its three frame buffers draws nothing** (`m_bSessionHasBuffers`, set
  by `_reserveBuffers()`, which is what says so). Each draw looked for the buffers it writes to,
  to draw what could be drawn without the missing one. A backend only leaves a buffer out when it
  couldn't make it, and next to nothing draws without all three. A buffer that couldn't grow is
  still there and still draws what fits.
- **One `_addQuad()` writes the six vertices of a quad,** which fills, blits, lines with and
  without caps, edgemaps and shapes each did in a loop of their own. Timed with DX12Backend
  (Arc B580, gfxdevicetester, two runs each): the median of the 262 tests is 0.999 of what it
  was, each between 0.93 and 1.04.
- **Left as it is:** blits, lines and edgemaps step through their part of the command stream
  themselves, as they read it one rectangle or line at a time, where the other draws are handed
  what processCommands() has read.
- **Decided with Tord: edgemaps keep a GPU buffer of their own,** as surfaces have their
  textures. Copying what a frame draws of them into its extras buffer was considered and turned
  down: an edgemap can be drawn many times a frame, and a resource shouldn't fill up the buffers
  of the frame. So each backend keeps its edgemap class, which is what makes that buffer. The
  64 KB a small DX12Edgemap, DX12Warpmap or palette took is solved by shared blocks instead, see
  "DX12Backend: small buffers out of shared blocks" below.
- **DX12Backend and VulkanBackend draw with the same HLSL shaders** (`wax/extensions/hlsl`), see
  its README.md. DX12 gets them as bytecode compiled by FXC, Vulkan as SPIR-V compiled by DXC.
  The constants are declared once, in constants.hlsl, as root constants for DX12 and push
  constants for Vulkan. A local variable may not be named like a constant, as they are defines
  for Vulkan.
- **SPIR-V is checked in** (`vulkangfx/spirv`), as binaries rather than as generated source,
  which was three times the size, and turned into arrays by CMake, so building needs no shader
  compiler.
- **VulkanBackend needs Vulkan 1.3** with dynamic rendering, synchronization2, timeline
  semaphores, demote to helper invocation (how DXC compiles discard) and dual-source blending,
  and VK_KHR_push_descriptor. That is what lets it work like DX12Backend: render targets without
  render pass objects, resources bound per draw like root descriptors, constants like root
  constants.
- **One timeline semaphore counts all submissions to the one queue** that all VulkanBackends
  share. A resource let go of is destroyed once the GPU has passed every submission that may use
  it, including those still being recorded (VulkanContext::destroyLater()), so nothing has to hold
  on to them per command buffer as DX12Backend does.
- **Alpha_8 is R8 in Vulkan,** read as alpha through the swizzle of the view, rather than A8, which
  needs an extension. The shaders write the value of an alpha only canvas to all channels, so the
  blend factors of color do what those of alpha do on A8. XRGB is BGRA read with alpha 1 and
  rendered into without touching alpha, as Vulkan has no BGRX.
- **Windows render into an image of their own,** copied to the swap chain when something was
  drawn, as Wax only draws what changed and swap chain images don't keep their content.
  wappsdl3gl does the same, see WonderApp on Wayland below.
- **Mipmaps are made with linear blits** in Vulkan, rather than the shaders DX12Backend draws them
  with, which average the same four texels.

### Surfaces created without pixels (2026-11)

Decided with Tord: `Surface::Blueprint` has `fillColor`, which a surface created without pixels
is filled with. It defaults to `Color::Undefined`, which fills nothing in and leaves the content
unspecified until all of it has been drawn or written. It was unspecified already on SoftSurface
(memory as it came) and GlSurface (a texture given no pixels), while DX12Surface filled its pixels
with zeroes and uploaded them, which cost more than making the surface for something like a
canvas layer that is cleared right after.

- **How it is filled is up to the surface.** For now each fills the pixels it keeps with
  `PixelTools::fillBitmap()`, as `Surface::fill()` does, and sends them to its texture as it sends
  supplied pixels. GlSurface fills a buffer for the upload when it keeps none. A clear on the GPU
  is the faster way for a canvas that keeps no pixels, and is left for when there are such.
- **Ignored when pixels are supplied,** and `Surface::blueprint()` returns it undefined: it says
  how the surface was to start out, not what it is.
- **Indexed surfaces** get the nearest color of their palette.
- **gfxstream:** the CreateSurface chunk ends with the fill color, 48 bytes instead of 40. The
  player reads it when the chunk is that long, so older streams still play, but an older player
  can't read a new stream.
- **C API:** `wax_surfaceBP` has `useFillColor` besides `fillColor`, as a zeroed struct would
  otherwise ask for transparent black. In C# `Surface.Blueprint.FillColor` is null by default.

### Software tiling (2026-11)

- **Tiling surfaces of any size.** SoftBackend and LinearBackend wrap tile positions by the size
  of the surface, not a power-of-two bit mask, like the GPU backends and ReferenceBackend.
- **No per-pixel wrapping.** Straight tiles step a pointer and jump back at the edge of the
  source. Transform tiles reduce their steps to less than the source and read in runs that stay
  inside it, wrapping between runs. Cheap enough that keeping a separate power-of-two path wasn't
  worth it: only nearest sampling without blending or tinting, scaled down, measured slower
  (about 15-20%).
- **Custom transform steps are rounded up past the float's rounding error** (see
  `SoftBackend::_transformStep()`), so positions that should land exactly on a pixel boundary do,
  whether stepping forwards or backwards. This matches ReferenceBackend's snapping to boundaries.

### Line caps on CPUs without FPU (2026-11)

- **The ends of lines are rasterized in 32-bit math,** see `SoftShapes::_rasterizeSmallPart()`.
  Integer math alone wasn't enough: `int64_t` for every coordinate made a 1 pixel wide line take
  about 10 ms on a 16 MHz 68030, most of it in the general rasterizer. Parts up to 128 pixels
  use coordinates relative to the part, with only 32x32 to 64-bit multiplications left, about
  2.2 times faster there. Larger parts stay with the general 64-bit rasterizer, where
  pixel writes dominate anyway.
- **Same pixels as the general rasterizer, by design.** Reciprocals are kept as the bits above
  and below the 5 lowest of 2^37 / n so that every product comes out exactly as in 64 bits,
  which lets the two be compared pixel for pixel.
- **Setup of lines is in 32-bit math too,** see `SoftShapes::prepareLine()`. Thickness is limited
  to 65535 spx, which is all that commands can hold, so profiles of caps fit in 32 bits. Only a
  handful of 64-bit divisions per line remain, one set for the direction and slope and one per
  Vertical or Horizontal cap and per round cap, and lines allocate nothing once buffers have grown.
  Output is the same as before, down to the rounding.

### Rastermaps (2026-11-27)

Wires between nodes in transparent colors were asked for, which lines drawn one after another
can't do: they blend twice where they overlap. A first answer, `drawPolyline()` as a shape each
backend draws from the points, is on the branch `polylines` and was left there: it took three
implementations of the same figure (rows of edges in SoftBackend, a pixel shader, exact areas in
ReferenceBackend) that differed where polylines cross or turn back on themselves.

- **Decided with Tord: figures are rasterized once, by shared code, into a rastermap,** a
  resource like an edgemap that backends only fill from. `drawPolyline()` is dropped. Use is
  retained: a widget keeps a RastermapPolyline and generates it again when the wire changes.
- **Decided with Tord: a row is its edges between colors, as many as it needs,** not shapes with
  a left and a right edge each. An edge has x at the top and at the bottom of the row and the
  color to its right, one of them being none. Nothing in a rastermap overlaps, so every pixel
  is blended once, also where a polyline crosses itself.
- **Decided with Tord: rows are divided into bands** where something begins, ends or turns
  inside a row, each band with a height and edges of its own, any number of them. Samples at
  the boundaries between rows alone, as edgemaps have between columns, can't hold a horizontal
  edge inside a row: a wire 0.3 pixels into a row would become a wedge from nothing to its full
  width. A band has no place in its row, only a height, as what an edge covers of a pixel
  doesn't depend on where in the row it is. Bands are added up, not blended one after another.
- **Colors are a table of the rastermap,** so a color can change without the rows, and a draw
  takes none. One color so far.
- **An edge is 6 bytes** (until 2026-11-30, see "Rastermaps: lists" below)**:** two positions
  of 20 bits in spx, so a rastermap is at most 16383 pixels wide, and a color of 8 bits. A row is its number of bands, then for each band its
  height, its number of edges and its edges, with an offset of 4 bytes to each row: 22 bytes
  for a row a wire passes through.
- **Rows that are the same as the row before them are kept once,** with the same offset, which
  the writer of a rastermap sees to. So `Rastermap::sameRows()` tells how many rows can be drawn
  together without comparing them, and a wire along x and y across 460 x 460 pixels is 2 KB
  where one going straight across is 10 KB.
- **RastermapPolyline makes the outline of the polyline and what is inside it by winding
  number,** the code written for SoftShapes on `polylines`, now in Wax itself: caps, sides, the
  arc of each round join and the point where sides meet on the inside of a turn, as chains going
  steadily down or up, with splits where chains begin, end and cross. A row gets a band for each
  part between two splits, and more where a chain has a vertex further than the tolerance from
  the straight edge, 1/16 pixel unless set. Against points taken 24 x 24 to a pixel, polylines
  are within 5 of 255 levels with no tolerance and within 14 with the default one, which makes
  rastermaps of curves about half the size.
- **SoftBackend and LinearBackend drew straight from the rows at first,** in
  `SoftShapes::rasterizeRastermap()`, which is gone since the kernels (see below). What was
  learned from it: a first version gave each band to the row rasterizer of
  shapes as a sub-row, which drew the right pixels but took 20 of the 33 us of a wire in its
  bookkeeping, for every row. Three things changed that:
  - Rows the rastermap keeps as one are done once and given to the kernels together. A wire
    along x and y went from 33 to 10 us, one a pixel thick on whole pixels from 23 to 3.7 us.
  - Rows are gone through directly: the edges of all bands of a row together from the left,
    with what is right of an edge in a pixel worked out in 32-bit math from positions of 20
    bits, a division for an edge and row at most and none below 16 pixels of width. On its own
    this was no faster than the row rasterizer on a desktop CPU. It is there for CPUs without
    64-bit registers, where the row rasterizer of shapes was the slow part of lines with caps,
    see "Line caps on CPUs without FPU". Not timed on one.
  - One color that is the same on all pixels, as that of a polyline, skips adding up by color.
    That is what made rows cheaper: a wire straight across went from 41 to 34 us and a curve
    of 120 segments from 107 to 72 us.
  Pixels are within 2 levels of ReferenceBackend, as they were through the row rasterizer.
- **Decided with Tord: a kernel for rastermaps like the one for the segment strips of
  edgemaps, and drawing turned.** `_draw_rastermap_strip()` draws a row of a rastermap, and the
  rows after it that are the same, in one call: pixels any number of bytes apart, so along rows
  or columns of the canvas and from either end. `Device::flipDrawRastermap()` takes the twelve
  of GfxFlip, with the transforms blits have, and a rastermap drawn flipped is what it is drawn
  as it is and then blitted flipped. The kernel goes through the bands of the row together.
  Pixels all in one color are a run: skipped, written or blended as the segment strips do.
  Others, with an edge through them or with bands that differ, get the colors by how much of
  the pixel each has and are blended as one partly covered pixel, by the rules the coverage
  kernels have, now in `_blend_coverage_pixel()` for both. What an edge leaves of a pixel is the
  area under a straight line, in 32 bits for edges up to 16 pixels wide. There is one for each
  blend mode and pixel format in the kernel sets, next to the coverage kernel.
  It took the place of going through rows for runs in SoftShapes where the tint of the
  device is one color, which was kept at first for where it isn't and for kernel sets without
  it. For
  more than one color it is what rastermaps lacked: the wave of EdgemapCompareTests went from
  106 to 56 us, the landscape from 0.68 to 0.52 ms, the icons from 1.0 to 0.76. In one color
  the donut went from 64 to 47 us and the wires stayed at 0.25 ms.
- **The kernel as first written was slower than the rows through SoftShapes for figures of
  many small parts** (the mosaic 7.0 ms where it took 5.4), for three reasons found by
  profiling both with callgrind, none of them the bands being gone through for every pixel,
  which both do:
  - An edge that is all within one pixel, 92% of those evaluated in the mosaic, went the
    general way with three multiplications. It is what is after its end and half of what it
    passes, as SoftShapes had it.
  - The pixels an edge begins and ends in were worked out each time it was looked at. They are
    in RastermapEdge now, set once for the row, and the bands point at their next edge.
  - Setting up a row divided for each edge, behind a branch on the edge having a width, which
    was wrong for three in ten. Now a table of 2^24 / n for widths below four pixels, without
    a branch.
  With these the mosaic takes 4.9 ms and most other tests got 10-20% faster as well, those
  that mostly blend 2-3%. Tried and left out, for no gain: adding up what each color has of a
  pixel before multiplying.
- **Decided with Tord (2026-11-28): the kernels are the only way SoftBackend and
  LinearBackend draw rastermaps.** `SoftShapes::rasterizeRastermap()` and what it needed are
  removed, and SoftShapes is as it is on v4. Two things went with it: a tint on the device
  that varies is now one color for a rastermap drawn as it is too, as it was when turned
  (until 2026-11-30, when the kernels got tints, see "Rastermaps: tints"), and a kernel set without a rastermap strip kernel for the blend mode and
  format draws nothing and reports a RenderFailure, as for other missing kernels.
- **Timed on SoftBackend** (Core i5-12500T, release, nothing else running): a wire across 460
  pixels takes 15-21 us to generate and 4-34 us to draw, the least along x and y and the most
  straight across. Drawing it from its points took 26 us on `polylines`. gfxdevicetester's
  RastermapTests, kept rastermaps of what PolylineTests drew from points there: wires 0.24
  against 0.46 ms, curves 0.45 against 0.99, short segments 0.62 against 2.8, tight turns 0.42
  against 4.1.
- **Decided with Tord: rastermaps are for more than wires.** RastermapFigure makes one of any
  number of shapes: polygons, ellipses, rings, polylines and shapes of several outlines, such as
  one with holes, each with a color and on top of those before it. A point has the color of the
  topmost shape there and nothing of those under it, also if that color is transparent, as the
  rows of a rastermap have one color in each place. Shapes of the same color become one, shapes
  wholly under others leave nothing, and shapes meeting along an edge leave no gap, as a pixel
  on the edge is shared between them by area. What is inside a shape goes by winding number, or
  by odd and even if asked for.
- **One writer of rows for all generators,** RastermapOutline: outlines of shapes as chains,
  splits where they begin, end and cross, and for each part of a row the chains from the left,
  counting for each shape the outlines passed. A chain where the topmost shape that is inside
  changes color is an edge. RastermapPolyline is the outline of a polyline, made by
  PolylineOutliner, as its one shape.
- **Timed on SoftBackend,** gfxdevicetester on a canvas of 512 x 512 (Core i5-12500T, release,
  nothing else running). Large shapes in one color, RastermapShapeTests: a donut 480 pixels
  across draws in 64 us, where drawRing() takes 109, a box in 29, as fill() does, a triangle in
  39, a disc in 51. In a transparent color the donut takes 308, which is the kernels blending.
  Generating takes 48 us for the donut and 25 for the triangle. Images of many shapes,
  RastermapFigureTests: a landscape of 93 shapes draws in 0.68 ms and takes 1.6 ms to generate,
  36 icons of 116 shapes draw in 1.0 ms, and 300 triangles over each other in 5.5 ms, after 41
  ms to generate.
- **Sizes of the same rastermaps:** the box 2 KB, as all its rows are one, the triangle 10 KB,
  the disc 11 KB and the donut 14 KB, which is 4 bytes for each row and 6 for each edge. Images
  take what their edges take: the landscape 102 KB for 15700 edges, the chart 232 KB, the icons
  221 KB and the 300 triangles 2.1 MB for 336000 edges, more than the 1.8 MB its pixels would
  be at 32 bits. A row is only kept once if all of it is the same as the row before, so the line
  across the chart leaves the 40 edges of its bars and grid in every row it passes.
- **A join is the wedge between the segments, not a disc,** as in SVG and PDF. With whole discs
  a join less than half the thickness from an end with a flat cap would stick out beyond it.

### Rastermaps: lists (2026-11-30)

Step 1 towards rastermaps in place of edgemaps (see Planned), decided with Tord:

- **A band points at three lists** with an entry for each of its edges: positions at its top,
  positions at its bottom, 32 bits each, and the color right of each edge, 8 bits (an index
  into the colors of the rastermap, not a color). Lists are
  plain arrays, so bands share them: the bottom of a band is the top of the next where its
  edges go on, also where two of them cross in between, as the positions are the same and only
  the colors change. Where an edge begins or ends the count changes and nothing is shared.
- **The writer is as it was,** `addEdge()` with a top and a bottom, so generators and tests are
  unchanged. When a band ends its lists are looked for only where edges that go on would
  have them: its top in the bottom of the band before (at first also in its top, and its
  bottom in three places, until bands became 8 bytes, see below), colors in those of the
  band before. Nothing is searched for. A row that is the same as the one before
  is still kept once, compared by what its bands have.
- **A simple rastermap** (`Blueprint::edges`) is the samples and nothing else (at first, it
  has rows and bands as any rastermap since "one structure" below): for each of its
  rows + 1 samples the positions of its edges, and one list of colors. No bands and no table
  of rows are kept, `Rastermap::band()` makes them up. `setSamples()` writes any of the
  samples, kept in order and within the rastermap, `setEdgeColor()` the color right of an edge.
  This is what an edgemap has, in the same 4 bytes a sample. A complex rastermap takes neither.
- **Backends read both kinds the same way,** `rowBands()` and `band()`, so the kernels and
  ReferenceBackend have no knowledge of the kinds.
- **What it cost in size,** gfxdevicetester's figures, checkpoint against lists:

  | | bands | edges | before | lists | |
  |---|---|---|---|---|---|
  | Wave, simple | 480 | 1920 | 16.3 KB | 7.7 KB | -53% |
  | Wave, complex | 480 | 1920 | 16.3 KB | 17.8 KB | +9% |
  | Box | 481 | 962 | 2.0 KB | 2.5 KB | +24% |
  | Triangle | 458 | 916 | 10.1 KB | 13.3 KB | +32% |
  | Disc | 500 | 1000 | 10.9 KB | 14.4 KB | +32% |
  | Donut | 517 | 1548 | 14.2 KB | 16.9 KB | +19% |
  | Wires, 18 of them | 4464 | 8928 | 48.5 KB | 63.5 KB | +31% |
  | Landscape | 1222 | 15687 | 102 KB | 100 KB | -2% |
  | Icons | 1140 | 35630 | 221 KB | 198 KB | -10% |
  | Chart | 1304 | 39735 | 232 KB | 203 KB | -12% |
  | Mosaic | 9088 | 335847 | 2.06 MB | 1.83 MB | -11% |

  A band is 16 bytes and a row 5, where they were 4 and 6, and an edge is 4 bytes where its
  positions and color are shared (one new position), 5 where the colors are not and 9 where
  nothing is, where it was 6. So figures with two edges in a row grew by a third and figures
  of many edges shrank by a tenth: less than hoped for those, as 6 bytes was already tight.
  Measured on the mosaic: 1.2 positions are kept for each edge, 1.61 of its 1.83 MB, as
  nothing is shared where the number of edges changes. Colors are shared far more than
  positions: 67 KB there, 1780 different lists for 9088 bands, and 2 bytes for a triangle.
  Only the simple kind is clearly smaller.
- **What it cost in time,** SoftBackend, same session: drawing is within 3% either way for all
  47 tests. Writing is slower, by about 20 ns a band for collecting and comparing its lists: a
  donut generated and drawn 106 us where it took 93, a triangle 64 for 55, the wave written
  row by row and drawn 227 for 220. The wave as a simple rastermap with all samples set anew
  takes 211, the edgemap 198.
- **Bands are 8 bytes, where they were 16 when the lists came. Decided with Tord, his
  proposal:**
  - The bottom list of a band always comes right after its top list, so it needs no offset of
    its own. The top of a band can still be the bottom of the band before, as that bottom is
    the last list written and the new bottom lands after it. What is lost is upright edges
    having one list for top and bottom: at most 4% more positions in the test figures (Tight
    turns), 0.1% for the mosaic. Rows of one band after each other are then laid out as the
    samples of a simple rastermap are.
  - The other word of a band has where its colors are (18 bits), its number of edges (8) and
    its height - 1 (6). So a band has at most 255 edges and the lists of colors 262144
    entries together: hard limits, `maxBandEdges()` and `maxColorEntries()`. The most edges in
    a band of the test figures is 66 (Zigzags), 55 in the mosaic, which has 66728 entries of
    color, which is why the offset is not 16 bits. Other figures have a few thousand at most.
  - Content beyond a limit is refused as a whole: `endContent()` reports ResourceExhausted,
    leaves the rastermap empty and returns false. A band cannot be split sideways, so there
    is no way around 255 edges in a row: a chart of 130 bars or a line of small text as one
    figure would not fit. Simple rastermaps have no bands and neither limit.
  - Looked at and left: the band naming a numbered list of colors that has its own length,
    which has no limits and costs 8 bytes for each list and a lookup for each band.
  - Sizes, checkpoint / bands of 16 bytes / bands of 8: triangle 10.1 / 13.3 / 9.6 KB, disc
    10.9 / 14.4 / 10.4, donut 14.2 / 16.9 / 12.8, the 18 wires 48.5 / 63.5 / 50.0, landscape
    102 / 100 / 91, icons 221 / 198 / 191, chart 232 / 203 / 198, mosaic 2.06 / 1.83 / 1.75
    MB, the wave written row by row 16.3 / 17.8 / 13.9. Everything is at or under the
    checkpoint now except the wires, 3% over, and the box, 2.5 KB for 2.0, which is its 5
    bytes a row (4 since rows became one word, see below).
  - Drawing is within 1% of bands of 16 bytes, and writing a little faster with less to
    compare: a donut generated and drawn 100 us (106 with 16 bytes, 93 at the checkpoint), a
    triangle 59 (64, 55).
- **A row is one word of 32 bits, decided with Tord, his proposal:** how many bands it has in
  the low 8 bits and which its first one is in the other 24, where it was 4 bytes and 1 in
  two arrays. Rows that are the same have the same word and an empty row is 0, so
  `sameRows()` compares words. It saves a byte a row (the box 2.0 KB for 2.5, the triangle
  9.2 for 9.6) and makes no difference in time on SoftBackend: all 47 tests within 2.3%
  either way, 0.0% on average. Its point is the GPU, where everything but the lists of
  colors is then words of 32 bits that can be in one buffer, and a row is one fetch. A
  third hard limit comes with it, 16.7 million bands kept, `maxKeptBands()`, which is 134 MB
  of bands.
- **One structure for all rastermaps, and `Rastermap::Layout` for what one guarantees about
  it. Decided with Tord, his proposal,** so that tools, a saved format, the stream and GPU
  backends have one format to deal with, and perhaps one way to draw through a Warpmap. A
  simple rastermap has its word for each row and its bands as a complex one has, made when
  it is created and never changed, 12 bytes a row more than its samples: the wave is 13.5 KB
  where it was 7.7. That is taken for charts and scopes, as long as their samples can be set
  in part.
  - `Layout::Complex` guarantees nothing. `Layout::Simple` guarantees that row y has one
    band, which is band y and a whole row, that its top list is at y * edges, so the
    positions are a grid of (rows + 1) x edges and the bottom of a row is the top of the
    next, and that all bands have the one list of colors at 0. An enum and not a flag, as
    there may be other special cases. `Blueprint::layout`, with `Blueprint::edges` for Simple.
  - What draws or reads a rastermap may use a guarantee and need not. SoftBackend,
    LinearBackend and ReferenceBackend don't: they read rows and bands, and `Rastermap` has
    no branch on the layout in what they call.
  - The same edges written row by row with Layout::Complex end up laid out the same, to the
    byte, which a unit test holds to. So Simple is a Complex rastermap with a promise, and
    the right to set samples.
  - It has the limit of bands: 255 edges in a row, where it had 65535.
  - No difference in time: all 47 tests within 3% of before on SoftBackend, the wave as a
    simple rastermap 192 us upright and 56 along rows, as before.
- **Not done:** rows of a simple rastermap that are the same are not drawn together, as each
  has a band of its own. `Rastermap::maxWidth()` is still 16383, which the lists no longer
  need.

### Rastermaps: samples (2026-11-30)

Step 2 towards rastermaps in place of edgemaps (see Planned).

- **`Rastermap::importSamples()` takes a range of edges and a range of samples, with pitches
  for the source, as spx or as float,** as `Edgemap::importSamples()` does and with the same
  meaning of every parameter, so what imports into an edgemap today imports into a rastermap
  by leaving out the origo. `exportBounds()` is that of Edgemap, with rows for its columns.
  `setSamples()`, which took all edges of a range of samples, is gone.
- **No sample origo. Decided with Tord:** it was there to make charts easier to generate, and
  with edgemaps becoming a more generic class it belongs further up, with what calls them,
  where it is needed. Samples are spx from the left side of the rastermap, floats fractions
  of its width. Nothing in Wax or WonderGUI imports from anything but the top of an edgemap.
- **Samples may be outside the rastermap,** as those of an edgemap may be above and below it:
  an edge that leaves between two samples keeps its slope to where it leaves. Kept in place
  they were clamped to the rastermap at first, which bent such an edge in its last pixel, up
  to 12 levels off in gfxdevicetester's "Edgemap global flat tint". They are kept within
  `maxSamplePosition()`, a million pixels, which is what the kernels have room for in 24.8.
- **Edges are kept in order when imported, not when drawn.** The lists of positions are in
  order from the left for all rastermaps, which those that read them count on. An edgemap
  keeps what it is given and has every backend push an edge that is above the one before it
  down to it, for each pixel. A rastermap does it once:
  - Among edges imported together, an edge left of the one before it is moved to it. That
    is the rule of edgemaps, and all edges in one call gives the pixels of the edgemap.
  - Edges not imported give way to those that are: one before them that is further right is
    moved left to the first of them, one after them that is further left is moved right to
    the last. So edges that are in order when all are in end up as given whatever order
    and portions they come in, which unit tests hold to for four orders of five edges.
    "Edges before win" instead, as edgemaps have it, would get that wrong: an edge imported
    before the one before it, when both move left, would stop at where that one was.
  - **Where this differs from edgemaps:** edges that cross, imported in more than one call.
    The edgemap has the earlier edge win, the rastermap the one imported last, and an edge
    that has given way doesn't come back when the other moves away, as its sample is gone.
    **Decided with Tord: it stays.** Edges are not allowed to cross, and what is done with
    those that do is error handling, not a feature. The one exception is EdgemapWave, where
    the top and the bottom of a wave may change places: that is for EdgemapWave to sort out
    when it makes the edges, before they are imported. It imports the edges of its top line
    and of its bottom line in two calls today, which would have the lines the other way
    around where they cross. Looked at and left: keeping the samples as given beside the
    positions (4 bytes a sample more), and having everything that reads a rastermap push
    edges, as backends do for edgemaps.
- **Drawn as edgemaps.** A unit test imports the same samples into a SoftEdgemap and a
  rastermap in the same portions and has SoftBackend draw both within 2 levels of each other
  and of ReferenceBackend's edgemap: all twelve flips, new samples for some edges and
  columns, edges that cross, edges that leave, and a first segment with a color.
  gfxdevicetester has RastermapEdgemapTests, the tests of EdgemapTests with flat colors that
  don't tile, drawn by rastermaps: the pictures are the same on ReferenceBackend and a level
  apart at most on SoftBackend. In time: 663 us for 666 (SPX topdown), 381 for 367 (rot90),
  14.5 for 13.6 (flat tint), and the wave with all samples new 211 for 199.
- **The flip of a rastermap for a flip of the edgemap it stands in for,** rows for columns:
  None is Rot90FlipX, FlipX is Rot90, FlipY is Rot270, Rot90 is FlipX, Rot90FlipX is None,
  Rot90FlipY is Rot180, Rot180 is Rot90FlipY, Rot180FlipX is Rot270, Rot180FlipY is Rot90,
  Rot270 is FlipY, Rot270FlipX is Rot180 and Rot270FlipY is None. Found by drawing both.
- **The first segment of an edgemap,** above its first edge, is what a rastermap has left of
  its first edge, where it has no color. An edgemap with a color there is a rastermap with
  an edge more, at its left side.

### Rastermaps: tints (2026-11-30)

Step 3 towards rastermaps in place of edgemaps (see Planned), as proposed to Tord and agreed.

- **A color of a rastermap is a flat color or a Tint,** `setTints()`, whichever was set last.
  The Tint is over the rectangle of the rastermap as it is before any flip, as that of a
  segment is over its edgemap, so it follows the rastermap when turned. The tint of the
  device is on top, over the canvas, and is no longer made one color.
- **For a figure of many shapes the rectangle is that of the figure,** not of a shape. A
  gradient over one shape is for what builds the figure to express, later, in RastermapFigure.
  Not in the format.
- **ReferenceBackend has the definition:** the Tint of the color at the center of the pixel of
  the rastermap, times the tint of the device at the center of the pixel of the canvas.
- **SoftBackend and LinearBackend sort each color into a kind for the draw,** by how it comes
  out along the strips, and do no more for it than that needs:
  - Fixed, the same for all strips: as before. A rastermap with nothing but those, which is
    most, goes a short way through the setup and is as fast as before tints.
  - PerStrip, the same along a strip and not from one to the next: what it is for each row
    drawn is made in one go, and its eight values set for each strip that has it. The same
    kernel as for Fixed.
  - Row, different along a strip and the same for all: a row of colors, made once.
  - RowPerStrip, different both ways: a row of colors made for each strip, and only for the
    pixels the color has in it, from the first edge it is after to the end of the edge after
    the last. Making all of the row was 2.2 ms for "gradients XY" where it is 1.05 now.
  - The tint of the device, where it varies: a row of its own if it varies along the strips
    or a color has a row, multiplied in once for each pixel after its colors are added up,
    as all of them get the same. Otherwise part of each color, which are PerStrip then.
  Only colors that are in the row being drawn are made for it, as there can be 255.
- **A second kernel, for colors for each pixel,** `_draw_rastermap_strip<true, ...>`, used when
  a color has a row or the tint of the device has. What is the same for a run (where the
  color is from, written or blended) is settled before its pixels are gone through: with it
  asked for each pixel "grad Y rot90" took 696 us where it now takes 548.
- **What is the same for all rows of a draw goes to the kernels in a struct,**
  `SoftBackend::RastermapStrips`, and what differs as arguments. The two pointers more for
  rows of colors cost every call about 3 ns as arguments, 6% of drawing a small polyline.
- **Timed against the edgemaps of EdgemapTests,** the same tests drawn by rastermaps in
  RastermapEdgemapTests, SoftBackend, edgemap / rastermap in us: gradients X 761 / 802, Y
  742 / 775, XY 948 / 1050, X rot90 395 / 433, Y rot90 535 / 548, XY rot90 748 / 786, global
  tint 14.6 / 16.4, global flat tint 13.5 / 14.4. So 2 to 11% slower, 12% on the smallest.
  Flat rastermaps are within 3% of before tints. The pictures are the same on
  ReferenceBackend and within 2 levels on SoftBackend, all 14 tests that don't tile.
- **Tints were prepared for each draw at first,** `SoftTint::set()` with its table of colors,
  about 5% of the time of a draw with eight of them, until rastermaps got objects of the
  backends, see "Rastermaps: factories".
- **For what draws an edgemap today:** the Tint of a segment is turned over with the
  rastermap, x and y of where its gradient begins and ends changing places.

### Rastermaps: tiling (2026-11-30)

- **`Device::tileRastermap()` and `flipTileRastermap()` fill a rectangle with a rastermap,**
  repeated along x and y, one copy at `dest.pos() - shift`, as `tileEdgemap()` does.
  `Command::TileRastermap`, laid out as DrawRastermap.
- **Any rastermap can be repeated,** where an edgemap has to be made as tiling. What
  `Blueprint::tiling` does is for Layout::Simple only: a sample for each row and no more, with
  the edges going from the last sample back to the first through the last row, so copies
  fit together. The first sample is kept once more after the last, as Edgemap keeps its
  first column, so the bottom of the last row is where the bottom of any row is and nothing
  that reads the lists knows of tiling.
- **SoftBackend and LinearBackend draw each copy that reaches into a clip rectangle as a
  rastermap of its own,** `_tileRastermap()`. ReferenceBackend has each pixel in the copy it
  falls in.
- **Against the tiling tests of EdgemapTests,** by rastermap in RastermapEdgemapTests, edgemap
  / rastermap in us: tile 804 / 666, tile rot90 shifted 436 / 574, tile gradients XY 1063 /
  1186, tile global tint 2105 / 1342. The slower ones have strips of 40 pixels, a call of the
  kernel for each copy of each row: a strip could go through all copies in one call.
- **The pictures of those four differ from the edgemaps' in about 200 pixels, by up to 27
  levels, also on ReferenceBackend:** the second and third edge of the tests cross, for a few
  columns of each copy (20 + 8 sin 2a against 32 + 5 cos 3a), which is the error handling
  that was decided to differ, see "Rastermaps: samples". A unit test with edges that don't
  cross has a tiling rastermap within 2 levels of the tiling edgemap. SoftBackend is within
  1 level of ReferenceBackend for the rastermaps, 7 for the edgemaps.

### Rastermaps: factories (2026-11-30)

- **Rastermaps are made by a factory of the backend that draws them,** as surfaces and
  edgemaps are: `RastermapFactory`, `Backend::rastermapFactory()` and
  `Device::rastermapFactory()`. `Rastermap::create()` is gone. Not asked of Tord: it is how
  every other resource is made, and what a backend needs to keep data of its own with a
  rastermap, which the GPU backends will.
- **SoftRastermap,** made by SoftRastermapFactory, is that of SoftBackend, LinearBackend and
  ReferenceBackend. It keeps a SoftTint for each color that has a Tint, prepared when colors
  are set (`Rastermap::_colorsUpdated()`), where they were prepared for each draw. With that
  the gradient tests of RastermapEdgemapTests are 3% faster to 6% slower than the edgemaps
  of EdgemapTests (they were 2 to 11% slower). SoftBackend reports an error for a rastermap
  that is not a SoftRastermap. ReferenceBackend draws any, as it only reads what Rastermap
  has.
- **`Backend::rastermapFactory()` is null unless a backend has one,** so the backends that
  don't draw rastermaps yet are as they were. `Base::defaultRastermapFactory()` is what
  RastermapPolyline and RastermapFigure make their rastermap with, unless given one in their
  blueprint, as EdgemapWave has it. WonderApp sets it where it sets up a software backend.
- **The color of the device is no longer part of a prepared tint,** as that is kept. Colors
  made from a Tint are multiplied by it when it is not white.

### Rastermaps: render edges (2026-12-01)

- **`Rastermap::setRenderEdges()`, decided with Tord, in place of
  `Edgemap::setRenderSegments()`:** a rastermap, most often a simple one, is made with room
  for many edges and has as many of them drawn as are needed at the time, without being made
  anew and without the others being gone through, which matters most on GPU. Used as
  min(edges of the band, render edges), for any layout.
- **It is applied where bands are read,** `Rastermap::band()`, whose nEdges is what is to be
  drawn while its bottom list is where it was, after all edges of the top list. So the lists
  and the bands are untouched and all edges can be imported whatever is drawn. The color
  right of the last edge drawn goes on to the right side, as the last render segment of an
  edgemap goes on to its bottom: n render edges are n + 1 render segments, which a unit test
  draws both of.

### Rastermaps: GPU backends, Vulkan first (2026-12-01)

Decided with Tord, see Planned: Vulkan first, a strip for each edge worked out beforehand, all
edges of a row gone through.

- **GpuRastermap is what all GPU backends build theirs on,** as GpuEdgemap: it fills one buffer
  of float4 entries from what Rastermap has in main memory, and a subclass only makes the
  buffer. A header, a row entry for each row, a band entry for each band kept, a strip for
  each edge of each band (where it begins, the coverage it gains a pixel, what its first and
  last pixel add: the four values GpuEdgemap has for an edge of a column, by the same
  arithmetic), the color indexes four to an entry at the places Rastermap has them, flat
  colors, the tint table and a slot of tint block for each color that has a Tint.
- **`Rastermap` tells its subclass what has changed:** `_contentUpdated()`,
  `_samplesUpdated()`, `_edgeColorsUpdated()` and `_colorsUpdated()`. Content written anew
  and another set of colors with Tints make a new buffer. Samples imported have the strips
  of the rows on both sides of them written into the buffer there is.
- **One pixel shader for all layouts,** `ps_rastermap.hlsl`, with the vertex shader of
  edgemaps: what a column is to an edgemap a row is to a rastermap. For the row of the
  pixel it goes through the bands, and through the edges of each up to the render edges,
  adding up the colors by what each has of the pixel and how much they cover together,
  which goes to `writeOutput()` as shapes have it. So a part with no color leaves the canvas
  as it is in every blend mode. Tiling wraps the position, as for edgemaps.
- **The shared backend draws it as it draws an edgemap,** `GpuBackend::_drawRastermap()` and
  `PipelineKind::Rastermap`, with its buffer bound where that of an edgemap goes. A backend
  without rastermaps yet has `_isNativeRastermap()` false and reports the rastermap as not
  its own. A rastermap draw counts as an edgemap draw in SessionInfo, as it needs the same.
- **VulkanRastermap and VulkanRastermapFactory,** with `create()` as all classes of
  rastermap have. The shaders are compiled by `vulkangfx/compile_shaders.py`.
- **An edge that ends just where a pixel does** was the one thing wrong at first: a few
  pixels in a picture up to 135 levels off, where the pixel before the end got what the one
  after should. The position of the pixel comes interpolated and not quite whole, and the
  test for the last pixel of an edge is a sum that is 1 there. The shader now takes the
  position as the whole number it is and gives the test a margin. GPU edgemaps have the
  same in `ps_segments.hlsl` and are left as they are: their wave in EdgemapCompareTests has
  7 such pixels, the rastermaps none. Figures with corners on whole pixels met it often.
- **gfxdevicetester on Vulkan, Intel UHD 770:** all 65 tests of the rastermap suites are
  within 14 levels of ReferenceBackend (BlendModes; the others within 7), none with stray
  pixels. The twins of EdgemapTests have the differences the edgemaps have.
- **Timed there, edgemap / rastermap in us:** SPX topdown 452 / 397, gradients X, Y and XY
  1955 / 615 (the edgemap shader works out the Tint of every segment for every pixel, the
  rastermap one those the pixel has), tile 220 / 257, tile gradients XY 962 / 576, global
  flat tint 4.7 / 5.5, the wave of EdgemapCompareTests 168 / 145 upright and 160 / 138 along
  rows.
- **Figures of many edges are slow on the GPU,** as every pixel goes through all edges of its
  row: landscape 2.3 ms (0.5 on SoftBackend), icons 4.4 (0.76), chart 5.1 (0.59), mosaic 37
  (4.9). And a rastermap is drawn as its whole rectangle: 18 wires across the canvas take
  1.3 ms (0.25), most of it pixels with nothing in them. The lists being in order allows a
  search for the edges at a pixel, which is the thing to do if such figures are to be drawn
  on GPU.
- **SdlGpuBackend has them too,** SdlGpuRastermap and its factory, as SdlGpuEdgemap: the
  content in memory, uploaded whole when a session that draws it ends if it has changed. Its
  shaders come out of `sdlgpugfx/compile_shaders.py` for Vulkan, Metal and D3D12, of which
  only Vulkan is run here: all tests as on VulkanBackend. So rastermaps can be tried on
  Metal and D3D12 through SDL_GPU, untested there, before MetalBackend and DX12Backend have
  them.
- **GlBackend has them,** GlRastermap and its factory, as GlEdgemap: a buffer texture uploaded
  when a draw that reads it is rendered. All tests as on VulkanBackend, on the same GPU.
- **DX12Backend has them, built and run by Tord on Windows** (Intel Arc, 2026-12-01):
  DX12Rastermap and its factory, made from DX12Edgemap line for line (a buffer of
  DX12BufferPool that is let go of and made anew when the device is replaced). Its shaders
  are made by FXC, on Windows only: `dx12gfx/compile_shaders.py` has to be run there when
  the HLSL has changed, and until it had been, every rastermap test differed, drawn in
  0.05 us. With them all 89 tests of the suites named in step 6 of the plan are as on
  VulkanBackend here, the rastermap ones to the level. FXC took the shaders as they were
  written for DXC. Time, edgemap and rastermap with the same samples:

      |                         | Edgemap  | Rastermap |
      |-------------------------|----------|-----------|
      | SPX topdown             | 16.8 us  | 13.0 us   |
      | Gradients (10 tests)    |   68 us  |   22 us   |
      | Global tint             | 0.46 us  | 0.43 us   |
      | Tile                    | 8.96 us  | 9.75 us   |
      | Tile rot90 shifted      | 9.05 us  | 10.1 us   |
      | Tile gradients XY       | 34.5 us  | 21.8 us   |
      | Tile global tint        | 14.6 us  | 15.2 us   |
      | RoundedBox              | 9.81 us  | 7.24 us   |
      | BoxBetweenPixels        | 8.22 us  | 6.21 us   |
      | Pill                    | 1.64 us  | 1.27 us   |
      | Warped, wave in a ring  | 7.94 us  | 16.5 us   |
      | Warped, in perspective  | 4.46 us  | 9.77 us   |

  Faster but for tiling without gradients (4-11% more) and Warpmaps (2.1-2.2 times, where
  it is 1.4 times on the UHD 770). Neither is looked into. The rings take 10.6, 9.1, 12.4
  and 7.4 us, with nothing to compare with as EdgemapRingTests wasn't run, the chart 112 us
  and the mosaic of 300 triangles 0.82 ms, a donut 7.7 us where `drawRing()` takes 8.5.
  This is with the shaders as they were before the color indexes were read where needed,
  see "Rastermaps: the generators ported".
- **MetalBackend has them written and not compiled,** as it doesn't build here:
  MetalRastermap and its factory, made from MetalEdgemap line for line (a shared buffer),
  and the backend binding it where an edgemap goes. The Metal shaders are made here, by
  `metalgfx/compile_shaders.py`, the shaders that were there coming out as they were. To
  be built and run by Tord.
- Being drawn through a Warpmap: see the next section.

### Rastermaps: through a Warpmap (2026-12-01)

- **Bands are stacked from the top of their row in the order they are written. Decided with
  Tord.** Drawn as it is, what a row has of a color in a pixel is what its bands have, added
  up, wherever they are. Through a Warpmap a pixel may be less or more than a row, and a
  point has to be in a band. What the heights of the bands leave is at the bottom of the row.
  The alternative, a place for each band, does not fit in a band of 8 bytes.
- **RastermapOutline writes a band without edges where there is nothing above a band, or
  between two,** so that the bands of a figure are where the figure has them. 8 bytes for
  each, in the rows where a shape begins with nothing above it. Not after the last band.
  What is written by hand, as in tests, has to do the same to be right through a Warpmap.
- **`Device::warpDrawRastermap()` and `flipWarpDrawRastermap()`,** `Command::WarpDrawRastermap`,
  as `warpDrawEdgemap()` with a flip: what the Warpmap has positions in is the rastermap as
  flipped. An edgemap has no flip there, and a rastermap that stands in for one needs it, as
  its rows are the columns of the edgemap.
- **ReferenceBackend has the definition,** in `_warp()` beside that of edgemaps: the color at
  each of the points a pixel is sampled at, `_rastermapColorAt()`, by row, band and edges at
  that height. Then as a rastermap drawn as it is: the colors of the pixel by how much of it
  each has, blended once, where there is no color nothing covered, and Tints at the center
  of the pixel, in the rastermap.
- **A unit test has a simple rastermap through a ring and a card in perspective within 1 level
  of the edgemap with its samples through the same Warpmaps,** with and without a Tint, on
  ReferenceBackend. And a figure that begins inside a row, has a notch and a part below a
  gap, magnified four times through a Warpmap, within 8 levels of the same figure made four
  times as large: spx are four times as large in the magnified one.
- **The GPU backends have one shader for it, `ps_warp_rastermap.hlsl`,** on VulkanBackend,
  SdlGpuBackend and GlBackend here, on DX12Backend at Tord's (2.1-2.2 times the edgemap on
  an Intel Arc, see "Rastermaps: GPU backends"), and written but not compiled for
  MetalBackend. For each
  pixel it goes through the rows the pixel reaches, at most the row of its center and the one
  above and below, and in each their bands and edges, read from the positions GpuRastermap
  now keeps beside its strips (8 bytes more an edge). What the pixel has of a band is the
  difference of two half planes, as for the sides of the source. What it has right of an edge
  within that is worked out on four lines across the strip of the pixel that is at the
  height of the band, each line by how much of it that is inside the pixel is right of the
  edge. Measured beforehand in a model of a pixel turned every way against 16x16 samples:
  taking the edge as going on through all of the pixel is up to 47% of a pixel wrong for a
  band that is a small part of a row, a rectangle for the strip up to 15%, the four lines 4%.
- **The left and right side of the rastermap are edges with nothing outside them,** not a
  coverage multiplied in as the first and last row are: an edge that is on a side would be
  smoothed twice else, which was 51 levels in a figure in perspective. Where the Warpmap has
  a period along the rows, the copies to the left and right are gone through as well, when
  the pixel reaches them.
- **Layout::Simple has a shortcut in the same shader:** only the row of the center, with its
  edges taken as going on through all of the pixel, which is how an edgemap is drawn through
  a Warpmap. Its edges go on from row to row, so what is lost is where an edge turns between
  two rows, as for edgemaps. Without it a wave took 2.8-3 times as long as the edgemap,
  with it 1.5 times (Intel UHD 770, VulkanBackend, 480x480): in a ring 0.31 ms against 0.21,
  in perspective 0.20 against 0.13. What is left is in what is read for each edge: its
  positions and its color index, where the edgemap has one read for an edge.
- **Two things were taken out of each edge that is not in the pixel:** a test before the four
  lines, and the copies only where the pixel reaches them. A tinted figure in a ring with a
  period went from 4.2 ms to 1.6 by that.
- **And the edges of a band are left at the first one that nothing of the strip is right
  of,** as in the shader that draws a rastermap as it is: 9-16% off all of
  RastermapWarpTests, the waves to 0.28 and 0.18 ms, which is 1.4 times the edgemap, the
  tinted figure in a ring to 1.35 ms. The same pixels.
- **gfxdevicetester's RastermapWarpTests** has a wave in a ring and in perspective by edgemap
  and by rastermap, and figures in perspective, magnified and tinted in a ring. All within
  specks of ReferenceBackend on the three backends: the wave by rastermap max 41 and 76
  levels in 2 and 12 pixels where the edgemap has 47 and 80 in 3 and 13, the figures max
  17-31 in 4-25 pixels.
- **SoftBackend and LinearBackend draw it with what they draw edgemaps through a Warpmap
  with,** in `wax_softbackend_warp.cpp`: spans along each row of pixels that are outside,
  all in one color or mixed. Where a rastermap has no color is as outside, so nothing is
  gone through there. A span or a triangle is in one color if the box of its positions in
  the rastermap is, right of where an edge is at most and left of where the next is at
  least in every band the box reaches, `_warpRastermapSolid()`. Rows that are the same as
  one looked at are passed over.
- **What a pixel of a mixed span has of each color is areas, without sampling,**
  `_warpRastermapCoverage()`. The rastermap is taken as straight over the pixel, as for
  edgemaps. A band is then a strip of the pixel between two lines, and what is right of an
  edge in it what a third line leaves of the strip: a polygon of at most seven corners, cut
  out in integers, whose area is exact. Where the band has all of the pixel that is the
  half plane edgemaps use. Most edges are not in the pixel, which one comparison tells. The
  rows, the sides, the copies and the shortcut for Layout::Simple are as in the shader.
- **On SoftBackend it is closer to ReferenceBackend than the shader is:** the figures in
  perspective, magnified and tinted in a ring are within 13, 13 and 6 levels in every
  pixel, where the shader with its four lines has 17-31 in 4-25 pixels. The wave by
  rastermap comes out as by edgemap: max 46 and 80 levels in 2 and 14 pixels both ways.
- **A wave through a Warpmap takes 5-10% longer by rastermap than by edgemap on
  SoftBackend** (Core i5-12500T, 480x480): in a ring 1.32 ms against 1.20, in perspective
  1.23 against 1.18. It was 1.5 times at first, 1.68 against 1.17. Callgrind had the two
  causes, in instructions for a frame: finding whether a span is in one color took 10.5
  million against 5.9 for the edgemap, with each edge shifted and compared twice, and what
  the pixels of mixed spans have took 6.5 million against 3.2, as half of them were not
  found to be in one color by the test on the box of the pixel in two rows. The edges are
  now compared in spx as they are, and Layout::Simple has the test edgemaps have, on the
  row of the center with the slope of each edge.
- **What edgemaps and blits through a Warpmap take is as before:** WarpTests on SoftBackend
  between 1.4% less and 2.4% more for each test, which is what two runs differ by. The
  colors of a draw went from arrays of 16 in the backend to one array as long as the draw
  needs, as a rastermap has up to 255.
- **The unit test has SoftBackend draw the rastermap and the edgemap through the same
  Warpmaps within 1 level of each other,** the magnified figure within 8 of the large one,
  and LinearBackend the same pixels as SoftBackend for all of it.

### Rastermaps: C API (2026-12-01)

- **`wax_c_rastermap.h` and `wax_c_rastermapfactory.h` have what the classes have, call for
  call:** colors and Tints, the bands written row by row, samples imported and bounds
  exported, render edges, and bands read back as `wax_rastermapBand`. `wax_c_device.h` has
  the six draws, `wax_rastermapFactory()` and its like for backend and base. The blueprint
  is `wax_rastermapBP`, the layout `wax_rastermapLayout`.
- **A unit test makes, writes and draws a complex and a simple rastermap through the C API
  and through the C++ one,** as they are, flipped, tiled and through Warpmaps, and gets the
  same content and the same pixels.
- **The content of a rastermap as a whole is the lists as they are kept. Decided with
  Tord,** over the calls that wrote them, packed: it is small and direct, and one format for
  a stream, a plugin and a file. `Rastermap::content()` gives the rows, the bands (two words
  each) and the lists of positions and colors, and `importContent()` takes them into a
  rastermap of the same size with Layout::Complex. What comes in is checked before any of
  it is taken: every row has its bands among the bands, every band its lists inside the
  lists, no more bands or entries of color than a rastermap keeps. Positions are kept
  within the rastermap, as when written. The order of edges is not checked, as it is not
  when written. Content that does not hold is refused with an error and leaves the
  rastermap empty. So the layout of the lists is a format now, which what reads it depends
  on. `wax_rastermapGetContent()` and `wax_importRastermapContent()` in the C API.

### Rastermaps: plugins (2026-12-01)

- **PluginRastermap is the host's rastermap, kept on both sides,** as PluginEdgemap and
  PluginWarpmap are: the host's for drawing, the plugin's for what is read back, such as the
  bounds an AreaChart asks its wave for. What is set or written in the plugin is passed
  on: colors and Tints as they are set, samples as they are imported (the samples as the
  plugin has them afterwards, in order), the color right of an edge, how many edges are
  drawn, and the content of a complex one as a whole each time it has been written.
- **`PluginGfxDevice::rastermapFactory()` wraps the factory of the host's device,** made
  when first asked for, as its Warpmap factory is. A plugin sets it as its default
  rastermap factory if it uses AreaChart or anything else that takes the default.
- **The plugin interface has `wg_rastermap_calls` and `wg_rastermapfactory_calls`,** and
  seven calls more at the end of `wg_gfxdevice_calls`. A plugin built with them needs a host
  that has them, as with every addition before.
- **A unit test runs it in one process, through the interface a plugin gets:** a figure, a
  wave with a Tint and samples and colors changed after it was made, a ring updated, a
  tiling rastermap with a color and its render edges set, drawn as they are, flipped,
  tiled and through a Warpmap by a PluginGfxDevice around the host's device. The same
  pixels as when made with the host's factory and drawn by the host. pluginworkbench is
  built with it, not run: it needs a window.

### Rastermaps: streams (2026-12-01)

- **StreamRastermap sends what is set and written,** as StreamEdgemap does, and keeps the
  content itself for what reads it. `StreamBackend::rastermapFactory()` makes them, and the
  object table of a session has their ids. The draws are commands like any other and need
  nothing of the stream.
- **Eight chunks, 36 to 43,** and the stream says it is version 3.6:
  - `CreateRastermap`: what the blueprint has. The receiving end makes its rastermap from
    that, so nothing more is sent until something is set.
  - `SetRastermapColors`, at most 128 colors a chunk as a rastermap has up to 255, and
    `SetRastermapTint` for each color that has a Tint.
  - `RastermapUpdate` says what the `RastermapData` chunks after it hold, with four
    numbers. Content: how many rows, bands, positions and entries of color, and the data is
    those lists as they are kept, one after another. Samples: the first and the one after
    the last, and the data is all edges of them as they are after the import.
  - `SetRastermapEdgeColors`, `SetRastermapRenderEdges` and `DeleteRastermap`.
- **StreamPlayer makes its rastermaps with the factory of its backend,** as it does
  Warpmaps, so its `create()` is as it was. What a stream says is not trusted: an update is
  only taken if its data is as many bytes as its numbers say, samples only where there are
  samples, colors only as many as the chunk holds, and content is checked by the rastermap
  as it takes it. What does not hold is reported and dropped, and the player goes on.
- **Not compressed.** Edgemap samples are not either. The lists are small for what they
  hold, but they are sent whole each time the content is written: see KNOWN_ISSUES.md.
- **StreamLogger prints the chunks,** and the C API has `wax_createStreamRastermapFactory()`.
- **Unit tests:** a scene of figures written once and anew, a wave with samples, Tints and
  colors changed, a ring, 200 colors, a tiling rastermap with edge colors and render edges,
  and two draws through a Warpmap comes out the same through a stream as drawn directly,
  twice through the same stream. And 15 chunks that do not hold, written by hand, are each
  reported once and change nothing, content that points outside itself leaves its
  rastermap empty, and content written by hand that holds is drawn.

### Rastermaps: the generators ported (2026-12-01)

What is built on edgemaps gets a twin built on rastermaps, one at a time, with the edgemap one
left as it is until all are done and edgemaps go. Decided with Tord: the sample origo moves up
into the wave and the charts, a flip is for what draws to give, and the wave puts its lines in
order itself.

- **RastermapWave is EdgemapWave on a rastermap with Layout::Simple.** Same blueprint but for
  the factory and `flip`, which is gone: `draw()` takes a flip instead, and the wave keeps
  none. The wave is turned in its rastermap, a row for each column, so `rastermap()` is drawn
  with `RastermapWave::rastermapFlip(flip)`, which `draw()` does. `Blueprint::origo` is as
  before, converted by the wave. Its Tints are placed in the rectangle of the wave as
  before: the rastermap gets copies with x and y changed places.
- **The lines change places where they cross, and outlines are kept in order, before the
  samples are imported,** all edges in one import. EdgemapWave did the same but in two
  imports, which a rastermap would have let the edges give way to each other between.
- **By ReferenceBackend the two draw the same to the level** in all 62 cases of the unit test:
  with and without outlines, crossing lines, flat lines, each of the 12 flips with and without
  a Tint, six kinds of Tint on fill and outline, the four origos with spx and float samples,
  and samples set in portions. By SoftBackend within 1 level, but for a Tint along the wave,
  where they are 3 (fill) and 5 (outline) apart: each is within 2 and 3 of ReferenceBackend,
  on different sides. SoftBackend is never further from ReferenceBackend with the rastermap
  than with the edgemap.
- **gfxdevicetester's RastermapWaveTests has both side by side.** On VulkanBackend,
  SdlGpuBackend and GlBackend the rastermap one is within 7 levels of ReferenceBackend where
  the edgemap one has a pixel 29 off. Time for a 512x512 wave (Core i5-12500T, Intel UHD
  770), edgemap and rastermap:

      |                    | SoftBackend      | VulkanBackend    |
      |--------------------|------------------|------------------|
      | Drawn              | 0.278  0.293 ms  | 0.275  0.228 ms  |
      | All samples set    | 0.318  0.331 ms  | 0.283  0.241 ms  |
      | Tinted and turned  | 0.441  0.411 ms  | 0.457  0.315 ms  |

- **AreaChart and AreaScrollChart draw with RastermapWave.** The chart gives its flip to
  each draw, where it gave it to each wave it made. `Blueprint::edgemapFactory` is
  `Blueprint::rastermapFactory` for now, which the change of names makes `edgemapFactory`
  again. What the chart asks its wave for to know what to redraw, the bounds of its lines
  in sections, comes from the rastermap as it came from the edgemap. A unit test has an
  AreaChart of two entries, one with a Tint, come out as EdgemapWaves drawn where the chart
  has them, for each of the 12 flips. AreaScrollChart is changed the same way and builds,
  but nothing here draws one.
- **WgChart, WgChart2 and WgScrollChart of legacygui draw with RastermapWave** as well. They
  used no flip, so only the class and the factory changed. Built, not run: nothing here
  draws them but legacyworkbench, which needs a window.
- **A default rastermap factory is needed where a default edgemap factory was:** WonderApp,
  the workbench, legacyworkbench and the test plugin of pluginworkbench set one.
- **RastermapRing and RastermapBox are EdgemapRing and EdgemapBox with what they make
  changed,** on RastermapShape in place of EdgemapShape. How a ring or a box is worked out
  is as it was, to the line: pieces, rectangles with the same regions on all their lines,
  and samples of their edges for each line between rows. What is new is the last step: all
  pieces are written into one rastermap with Layout::Complex, a row having the edges of the
  pieces on it one after another from the left. So the shape is one rastermap and one draw
  where it was up to six edgemaps, and it has room for 64 slices in a quarter of a ring where
  an edgemap had segments for a dozen.
- **Where nothing is drawn the rastermap has no color,** so with BlendMode::Replace the
  corners around a ring and its hole are left alone, where the edgemaps wrote transparent
  over them. A unit test has that.
- **An edge is cut off at the sides of its piece,** which an edgemap did by being as large
  as the piece. EdgemapRing relies on it: where a circle reaches its top inside a row it
  places samples up to 256 pixels outside the piece, for the slope it gives the edge. A
  row is divided into bands where an edge crosses a side, at the nearest 64th, and in each
  band the end of the edge that is not at a side is placed so that the edge has what it is
  to have on its left. Without that last part an edge coming in during the last 64th of a
  row was a sliver through all of the row: 88 and 192 levels wrong in single pixels at the
  top of a circle and beside a line between slices, which is how it was found.
- **They draw what the edgemap ones draw within 1 level,** by ReferenceBackend and by
  SoftBackend, in 14 rings and 8 boxes: those the edgemap ones are tested with against
  `drawRing()` and `drawRoundedBox()`, circles that begin inside a row and on a pixel line,
  outlines and hub between pixels, small ones, boxes without outline and without fill.
  Against `drawRing()` a ring of 40 slices has the same pixels off by the same amounts
  either way, and 80 and 160 slices, which an EdgemapRing can't have, twice and four times
  as many.
- **Time, gfxdevicetester's RastermapRingTests and RastermapBoxTests** beside the edgemap
  ones (512x512, Core i5-12500T and Intel UHD 770), edgemap and rastermap:

      |                  | SoftBackend      | VulkanBackend    |
      |------------------|------------------|------------------|
      | OutlinedDonut    |  95   108 us     | 279   271 us     |
      | PieChart         |  96    97 us     | 177   243 us     |
      | DonutChart       | 121   130 us     | 305   332 us     |
      | Gauge            | 154   141 us     | 146   186 us     |
      | RoundedBox       |  30    30 us     | 243   174 us     |
      | BoxBetweenPixels |  32    32 us     | 204   149 us     |
      | Pill             | 6.4   7.2 us     |  31    24 us     |

  On SoftBackend the two are level. On GPU boxes are faster, and rings level to 1.4 times
  as slow: a row of the ring has the edges of both its halves, where a quarter in an
  edgemap of its own had its own few. The numbers are with the shader leaving a band at the
  first edge that has all of the pixel left of it, see the next point: before that the
  rings took 382, 341, 521 and 259 us, 1.4-1.9 times the edgemap ones. And they are
  from before the index of a color was read only where needed, further down, which has
  the rings at 0.8-1.2 times.
  On the three GPU backends that run here both are within 12 levels of ReferenceBackend in
  every pixel, where the edgemap ones have specks of 56 and 76.
- **The rastermap shader leaves a band at the first edge that has all of the pixel left of
  it,** as the edges after it have nothing of the pixel: one more condition in its loop.
  On VulkanBackend (Intel UHD 770) that took nothing from any of 61 rastermap tests (the
  most is +1.0%) and 28-36% off the rings, 13% off boxes and waves, 43% off the chart
  (5.0 to 2.9 ms) and the mosaic of 300 triangles (36.8 to 21.2 ms).
- **A search for the first edge that is not left of the pixel was tried in the same shader
  and taken out again.** Bands of more than 8 edges searched the positions GpuRastermap
  keeps for warps, in at most 8 steps. With it the chart took 1.3 ms and the mosaic 7.6,
  but everything of few edges 30-60% more than before: a triangle 193 us for 122, a wave
  322 for 226. Mesa says why (`INTEL_DEBUG=fs`): with the search in it the shader no longer
  compiles for 16 pixels at a time ("SIMD16 FS compile failed: Failure to register
  allocate") and runs 8 at a time, whether a band is searched or not. So a search is for a
  shader of its own, chosen for rastermaps of many edges in a band. Not done.
- **The index of a color is read where that color has part of the pixel,** in both
  rastermap shaders (2026-12-01). They read the index for every edge they passed, to have
  it for the next one, which is a read of the buffer for each edge left of the pixel and
  none of them used. Now it is read behind `part > 0`, and once after the loop for what is
  right of the last edge passed. VulkanBackend (Intel UHD 770), before and after: rings
  270, 242, 332 and 186 us to 229, 209, 273 and 160, which is 0.8-1.2 times the edgemap
  ones, boxes 175, 149 and 23.2 to 160, 138 and 21.8, a wave 196 to 179, the chart 2.9 to
  2.3 ms, the mosaic 21.0 to 15.9 ms, and the edgemap tests drawn by rastermap 2-17% less.
  Through a Warpmap it is within what can be measured for waves (283 to 281, 180 to 174)
  and 3-5% for figures (446 to 424, 560 to 543, 1340 to 1282). All tests as before on
  VulkanBackend, SdlGpuBackend and GlBackend. Not run on DX12Backend, whose bytecode has
  to be made again on Windows for it.
- **Tried with it and left out: a simple rastermap through a Warpmap working out where its
  band is,** in place of reading the row and the band, as all its rows have one band of
  the same number of edges. No gain: the waves the same, figures 1-5% more.
- **CircleSkin and PieMeterSkin draw with RastermapRing** when given a factory, which is
  `Blueprint::rastermapFactory` for now, left where `edgemapFactory` was as it gets that
  name back. A unit test has both come out as close to what they draw without a factory as
  a ring made into a rastermap is to `drawRing()`.
- **To do when the names change:** `rastermapFactory` of AreaChart and AreaScrollChart was
  moved to its place among the members of the blueprint, and goes back.
- **EdgemapDisplay needs no twin:** it draws an edgemap it is given and asks it for its size,
  which is the same with the class that takes over the name.
- **Left:** the names: edgemaps taken out, and rastermaps given their name.

### Rastermaps in place of edgemaps: the plan that was followed (2026-11-30 to 2026-12-02)

Rastermaps are to take the place of edgemaps and their name, once they do all edgemaps do. The
state before this work is the tag `rastermaps-checkpoint-1`, to go back to if it is a dead end.
Decided:

- **The Edgemap API may change,** what is wanted is that the same things can be done. New
  edgemaps go along rows, and turning them is for the widget that draws them.
- **Simple and complex, decided when the rastermap is created** and by nothing else: simple
  is what edgemaps are today, with edge data that can be changed, complex is the generic
  case. They are one structure, and simple is a guarantee about its layout, one value of an
  enum that may get more (`Rastermap::Layout`, see "Rastermaps: lists" under Decided). GPU
  backends may have a shader for each if that makes more than a little difference.
- **Positions are 32 bits.**

In this order:

1. **Done:** positions at the top and at the bottom of bands as separate lists, shared between
   bands and rows, see "Rastermaps: lists" under Decided.
2. **Done:** changing part of the edge data of a simple rastermap, as
   `Edgemap::importSamples()` does: a range of edges as well as of samples, and the existing
   tests for edgemaps that have flat colors and don't tile run against it, see "Rastermaps:
   samples" under Decided. For complex ones only if a use for it turns up.
3. **Done:** all tinting and gradients: a Tint for each color, and the tint of the device as it
   is where it varies, see "Rastermaps: tints" under Decided.
4. Asked for 2026-11-30, needed before the name can change, as edgemaps are to be replaced
   and removed in full: GPU backends, being drawn through a Warpmap, stream, C API and
   plugin. **Done of these:** tiling, factories, render edges, the GPU backends and being
   drawn through a Warpmap, the C API, plugins and streams, see under Decided.
   Decided with Tord 2026-12-01 for the GPU backends:
   - Vulkan, Metal and DX12 are the ones that matter most. Vulkan first, as it is the one of
     those that runs here, then the others from the same shaders.
   - One buffer for each rastermap with a strip worked out beforehand for each edge of each
     band, as GpuEdgemap has for each edge of each column, though they can't be shared
     between bands as the lists are: about 20 bytes an edge.
   - The shader goes through all edges of the bands of a row, to begin with. A search, which
     the lists being in order allows, if figures of many edges turn out to matter.
   - Every class of rastermap has `create()`, as surfaces and edgemaps have. Factories are
     for what is to work with any backend.

5. **Done:** what is built on edgemaps has twins built on rastermaps, and the widgets and
   skins draw with those, see "Rastermaps: the generators ported" under Decided.
6. **Done 2026-12-02:** edgemaps taken out, and rastermaps given their name, see "Edgemaps
   taken out, and rastermaps given their name" below. Decided with Tord 2026-12-01:
   - **Not before Tord has built and run MetalBackend and DX12Backend,** while the edgemap
     suites of gfxdevicetester are there to compare with. DX12Backend was run 2026-12-01,
     see "Rastermaps: GPU backends". For MetalBackend Tord said 2026-12-02 to go ahead and
     that he tests it later, so it has never been compiled with rastermaps.
   - **The plugin interface loses its edgemap calls and breaks:** `wg_edgemap_calls`,
     `wg_edgemapfactory_calls` and the edgemap draws of `wg_gfxdevice_calls` go, no stubs.
     Plugins are rebuilt.
   - **A StreamPlayer refuses older streams,** in place of skipping their edgemaps.

An edgemap is a rastermap turned a quarter: a row for each column, one band of a whole row, the
same number of edges in each, and each edge going from one sample to the next. gfxdevicetester's
EdgemapCompareTests writes the samples of a wave into both and gets the same pixels, within 2
levels. So rastermaps can hold all that edgemaps do, and what edgemaps can't: shapes that aren't
a height for each x, more than 16 segments, and rings and boxes in one piece where EdgemapRing
and EdgemapBox turn and mirror several.

What rastermaps lack to stand in for them:

- **`exportSamples()`,** which edgemaps declare and don't have. (A sample origo is left out for
  good, see "Rastermaps: samples" under Decided.)

Timed on SoftBackend (Core i5-12500T), the wave of 480 x 300 pixels with four edges, with the
rastermap strip kernel and turned drawing in place (see Decided):

- Upright, down columns: 181 us as edgemap, 192 as a simple rastermap turned. With new
  samples for every draw 198 and 211.
- Along rows, which is turned for the edgemap and as it is for the rastermap: 66 us as
  edgemap, 55 as rastermap.
- Upright as a RastermapFigure of three polygons, with rows across the wave: 153 us to draw,
  less than either, but 0.7 ms to generate, so not for a chart that moves.
- Size: 7.7 KB as edgemap, 13.5 KB as rastermap, simple or written row by row, of which 7.7
  are its samples. 32 KB as the upright figure.

Before the kernel the rastermap took 106 us along rows, and it couldn't be turned.

Edgemaps are in AreaChart, AreaScrollChart, EdgemapDisplay, the rings PieMeterSkin and
CircleSkin draw when given an edgemap factory, the legacy charts, the plugin interface, the
stream and all backends: about 2700 lines for backends, C API, plugin and shaders alone.

### Edgemaps taken out, and rastermaps given their name (2026-12-02)

Tord's go-ahead 2026-12-02, with MetalBackend to be tested by him later. Done in two commits:
the edgemaps that were taken out, with everything that drew, made, sent or tested them, and
then the names changed. The tag `rastermaps-checkpoint-3` is the state before, with both.

- **What went:** Edgemap, EdgemapFactory, EdgemapWave, EdgemapRing, EdgemapBox and EdgemapShape
  as they were, the edgemap classes and factories of every backend, GpuEdgemap, StreamEdgemap
  and PluginEdgemap with their factories, their part of the C API and of the plugin interface,
  `drawEdgemap()` and the other draws of Device, the commands DrawEdgemap, TileEdgemap and
  WarpDrawEdgemap of Backend with what drew them in every backend, the segment strip kernels
  of SoftBackend with `setSegmentStripKernel()`, the pixel shaders `ps_segments.hlsl` and
  `ps_warp_edgemap.hlsl`, the stream chunks 21 to 26 and 29, and their tests. About 16000
  lines.
- **The names:** every `Rastermap` is `Edgemap` and every `rastermap` is `edgemap`, in classes,
  functions, files and folders: Edgemap, EdgemapFactory, EdgemapFigure, EdgemapPolyline,
  EdgemapOutline, EdgemapWave, EdgemapShape, EdgemapRing, EdgemapBox, GpuEdgemap, SoftEdgemap
  and so on for the backends, StreamEdgemap, PluginEdgemap, `Device::drawEdgemap()`,
  `flipDrawEdgemap()`, `tileEdgemap()`, `flipTileEdgemap()`, `warpDrawEdgemap()` and
  `flipWarpDrawEdgemap()`, `Base::setDefaultEdgemapFactory()`, `wax_createEdgemap()`. The
  vertex shader the old pixel shader shared with the new one, `vs_segments.hlsl`, is
  `vs_edgemap.hlsl`. Most of what was written against the old class by name keeps its name
  and gets another class under it, see "Edgemaps" in MIGRATION_GUIDE.md for what to change.
- **`Blueprint::edgemapFactory`** of AreaChart, AreaScrollChart, CircleSkin and PieMeterSkin is
  what it was called before the generators were ported, at its place among the members.
- **The stream protocol is 3.7, and a StreamPlayer refuses what is older.** Tord decided
  that older streams are refused, not skipped through, and the number then was 3.6. But 3.6
  was what this branch wrote while it had both kinds, and with the old commands gone from
  `Backend::Command` those after them have other numbers, so a stream of 3.6 would be played
  wrong without a word. The chunks of the new edgemaps keep their numbers, 36 to 43. Those of
  the old, 21 to 26 and 29, are left out of use, so that a chunk number never means two things.
- **The plugin interface breaks, with no stubs,** as decided: `wg_edgemap_calls` and
  `wg_edgemapfactory_calls` are those of the new edgemaps, the old edgemap calls of
  `wg_gfxdevice_calls` are gone from the middle of it and the new ones are at its end.
  `PluginGfxDevice::create()` takes the factory of the new edgemaps where it took that of the
  old, and a plugin's `init()` gets its handle as before.
- **`StreamPlayer::create()` takes the factory to make edgemaps with,** as it did. While there
  were both it asked the backend for the factory of rastermaps.
- **The C API of the software backend and of the stream** had functions to make an edgemap
  without a factory, with and without samples. They are `wax_createSoftEdgemap()` and
  `wax_createStreamEdgemap()`, with a blueprint only.
- **`Backend::maxEdges()` is gone** (Tord, 2026-12-02), as it had nothing to tell any more:
  every backend draws any edgemap. With it `wax_backendMaxEdges()` and the `maxEdges` that
  StreamBackend and StreamDeviceFactory were made with, also in `wax_createStreamBackend()`.
  It was left at first, returning `Edgemap::maxBandEdges()` from every backend.
- **streamanalyzer lists the edgemaps of a stream** with EdgemapDisplay, which shows the new
  ones. It listed the old ones only.
- **gfxdevicetester:** the suites are EdgemapTests (the waves from samples, with the test names
  the suite of that name had), EdgemapPolylineTests, EdgemapFigureTests, EdgemapShapeTests,
  EdgemapWaveTests, EdgemapRingTests, EdgemapBoxTests, EdgemapWarpTests and EdgemapTintTests.
  The tests that drew an old edgemap among other things, BlendRuleTests, LayerRoundTripTests
  and WarpTests, draw the same picture with a new one, turned over and drawn turned back.
  TintTests and EdgemapTintTests have theirs along rows, so their pictures are others than
  they were.
- **Unit tests:** those of the old classes went, after what they tested that the new did not
  was moved: a ring and a box against `drawRing()` and `drawRoundedBox()`, with the bounds
  they had, and the middle of the rows where a circle begins. Where a rastermap was
  compared with an edgemap there is now something else that is known of it, see "What the
  unit tests compare with" in KNOWN_ISSUES.md. Measured for the bounds that are new:
  SoftBackend is within 2 levels of ReferenceBackend for a wave without Tints and up to 8
  with a radial Tint, which is the table SoftBackend has Tints in, while a Tint of a wave is
  within 1 level of the same Tint on the device. A wave is within 2 levels of the polygon
  between its lines made by EdgemapFigure. Through a Warpmap at most 40 values of a 128 x 128
  canvas are more than 8 levels from ReferenceBackend. A ring with slices is up to 78% off
  `drawRing()` in single pixels where lines between slices end, which the old rings were
  too: the test that had the two the same to the pixel said so.
- **What the old had that the new has not:** see KNOWN_ISSUES.md. No `exportSamples()`,
  which the old only declared, and no kernel by hand for RGB_565_sRGB.

Run after each of the two commits, on a Core i5-12500T with an Intel UHD 770 (Mesa):

- **unittester passes.**
- **gfxdevicetester on SoftBackend differs in 10 tests of 309,** the 10 it differed in of
  351 before: CanvasWithoutAlpha and PaintEdges of BlendRuleTests, BlendModes of
  RoundedBoxTests, Perspective of WarpTests and six of LineCapTests. By the same amounts
  but for the three that draw an edgemap, those of BlendRuleTests and WarpTests, which
  are a little closer than they were. The 42 tests fewer are
  the suites of the old edgemaps and the halves of tests that drew the same by both.
- **VulkanBackend and SdlGpuBackend differ in 4,** GlBackend in 5, which are those in
  KNOWN_ISSUES.md from before: Mipmapped_0.4, the two of ReadbackTests and
  CanvasWithoutAlpha, and DrawToRGB_565_linear on GL. Run after the names changed, with the
  shaders made again from the HLSL under its new names.
- **Not built here:** MetalBackend and DX12Backend, and what is only built on macOS or
  Windows. Their code was changed by the same edits as the others and read through. The
  Metal shaders are made again here. The DX12 bytecode is not, see KNOWN_ISSUES.md.
- **MetalBackend built and run by Tord the same day** (Cocoa/Metal): one error, MetalEdgemap
  reading a protected member of MetalBackend that the old class was a friend for (3bf8e00b),
  then all 309 tests of gfxdevicetester with the 4 differing that differ on VulkanBackend.
- **Timed on VulkanBackend, where it is as before the names changed:** rings 230, 208, 273
  and 161 us for 229, 209, 273 and 160, the chart 2.25 ms for 2.26, the mosaic 15.9 ms for
  15.9, boxes 161, 139 and 21.8 us for 160, 138 and 21.8, a wave 178 us for 179, and through
  a Warpmap 282, 176, 429, 546 and 1283 us for 281, 174, 424, 543 and 1282. Not timed on the
  software backends, whose kernels are those that drew rastermaps.

### Edgemaps on a RGB_565_sRGB canvas (2026-12-02)

Tord: edgemaps have to be drawn as fast as can be on an ARM Cortex-M7 with a canvas of 565
sRGB, and the kernel written by hand that the edgemaps before them had there is missed.
Measured on x86 (Core i5-12500T), by time and by instructions with callgrind, as there is
nothing to compile for ARM or run it with on the machine yet. Tord installs that later. The
table of what it comes to is in KNOWN_ISSUES.md.

- **What the kernel by hand gained was one thing:** in a run of a color that is not opaque, a
  pixel that was as the one before it got what that one became. Over a flat background it
  was 3.7 times as fast as the kernel of the kernel sets for it, over one where no pixel is
  as the one before only 1.2 times. With opaque colors the two were level.
- **The edgemap strip kernel does that now,** for every format of 1, 2 or 4 bytes and every
  blend mode: 64 us for 168 for a translucent wave on a flat canvas, 4-5% more where no
  pixel is as the one before.
- **No kernel by hand for the new edgemaps,** as that was what there was to gain by one.
- **A pixel an edge passes through is not clamped** when the edgemap kernel blends it with
  BlendMode::Blend on a canvas without alpha: its colors are added up by parts that are 4096
  together at most, each multiplied by its alpha, so what comes of it is within range. The
  kernel says so to `_blend_coverage_pixel()` with INRANGE. Shapes and warps are clamped as
  before. 5-7% of an opaque wave and a ring.
- **A row that is one band of all its height has a loop of its own in the kernel,** as every
  row of a wave is and most rows of other figures: the same without going through bands.
  4-7%.
- **Left out: one table for each channel when a 565 pixel is packed,** where there are two,
  to 8 bits and from that to 5 or 6. Tried: 1-2% of an opaque wave and 15% of a translucent
  one where every pixel is worked out, for four tables of 4 KB. Tord: it probably trashes
  the cache too much.
- **All of it draws the pixels it drew:** every test of gfxdevicetester on SoftBackend has
  the result it had, and unittester passes.
- **Counted as ARM code since 2026-12-02,** when Tord installed `qemu-user`,
  `qemu-system-arm`, `g++-arm-linux-gnueabihf` and `gcc-arm-none-eabi` with newlib. Wax, the
  software backend and the benchmark are compiled with
  `arm-linux-gnueabihf-g++ -O3 -mthumb -march=armv7-a+fp -mtune=cortex-m7`, linked static, and
  run by `qemu-arm -one-insn-per-tb -d exec,nochain`, whose log has a line for each
  instruction run: Ubuntu's QEMU has no plugins to count with. A frame is the difference
  between runs of 7 frames and of 2, less the same for the background alone. The same
  checksums of the canvas as on x86. Instructions for a frame, in thousands:

      |                              | Old, by hand | Before | Shortcut | Now  |
      |------------------------------|--------------|--------|----------|------|
      | Wave, opaque                 | 1014         | 1033   | 1034     |  972 |
      | Wave, translucent, flat back | 1255         | 2552   | 1384     | 1268 |
      | Wave, translucent, rows back | 2927         | 2553   | 2795     | 2574 |
      | Ring                         |  921         |  885   |  843     |  765 |

  "Before" is the kernel as it was when the names changed, "Shortcut" with a pixel that is
  as the one before it getting what that one became, "Now" also without clamps and with the
  loop for rows of one band. The shortcut costs 9% where no pixel is as the one before,
  more than the 4-5% it did on x86, and the other two take that back. The kernel by hand
  was the slowest of all there, and no faster than the kernel sets with opaque colors.
- **Not done: the same on bare metal,** with `arm-none-eabi-g++ -mcpu=cortex-m7` and
  `qemu-system-arm -M mps2-an500`, which is the code the target gets. Wax has to be built
  for newlib for that, with a start-up and a linker script for the board.


### EdgemapRing and EdgemapBox written row by row (2026-12-02)

Asked by Tord before the branch was merged: do the subclasses of EdgemapShape use edgemaps as
they can be used, with a figure in one part and bands for circles that are round? They did
not: they laid a shape out as pieces with the same regions on every row, took a sample where
each row begins and ends and had edges go straight between, which is what edgemaps of columns
took. Tord's decisions: rewrite before the merge, a tolerance of 4/64 pixel to start with, and
settable if that costs little in code and time. It is `Blueprint::tolerance` of both.

- **A subclass tells what regions a row meets,** `_regions(y)`, from left to right with where
  each ends, and EdgemapShape writes the rows. The regions on the line between two rows are
  worked out once for both. Those in the middle of a band tell if edges straight through it
  are within the tolerance of the shape, measured across the edge, and if not the band is
  halved, down to a 64th of a row. EdgemapShape is 700 lines where it was 830, EdgemapRing
  600 where it was 1250 and EdgemapBox 370 where it was 790, headers and licenses counted.
- **The same regions in every row.** An edge is drawn from where a region ends at the top of a
  band to where it ends at the bottom, so the rows of a band are to have the same regions.
  A region a row doesn't reach is given without width: the hub in a row above it, a slice
  whose lines the row meets outside the room for slices. Where that can't be kept the shape
  has an event, a height given to `_setShape()`: level edges, the center of a ring where rows
  turn from the slices above it to those below, and the top and bottom of each circle. A row
  is cut at an event on a 64th of it, with the regions a little above the event on one side
  and a little below on the other. An event between two 64ths has that 64th written with
  edges straight down.
- **Tried first: regions with a key, and rows compared.** Rows with other keys had something
  begin or end between them, and the 64th where was looked for by halving. No events to
  tell of, but each such place took 12 rows worked out, and a ring has two for every line
  between slices: 240 us to make a donut of 40 slices where the pieces took 77. It is 95 now.
- **Where a line between slices meets a circle is not an event.** It would cut the row there
  for every line. The slice ends where the line is, or where the room for slices begins or
  ends if the line is outside it, so its end turns sharply inside a band. An edge that turns
  is farthest from a straight one where it turns, up to twice what the middle of the band
  tells, so the regions count their turns (`Region::turns`) and a band where an end has
  turned once is held to half the tolerance, one where it has turned more is halved.
- **The top of a circle has to be an event.** Without, a band with the top inside it has an
  edge from nothing at its top to the width at its bottom, and the middle may tell nothing of
  it: 13% off in the pixels at the top and bottom of every circle that was between rows, at
  any tolerance. And an edge that leaves an event as a circle leaves its top is farthest from
  a straight one a quarter into the band, a fifth farther than in the middle, which bands
  next to an event are held to (`c_fromEvent`).
- **A ring row has no search in it.** The lines a row above the center meets are those pointing
  up, in the order they are met from the left, which is clockwise from 9 o'clock, and the
  other way around below. Both lists are made when the spec is set, with the slope of each
  line and the color left of it, so a row is a multiplication for each line. Before that each
  row was cut where it met anything, the cuts sorted and each part told what it was by its
  middle, with a division and a search through the slices: twice the time.
- **`lround()` was a quarter of the time,** called for both ends of every region of every
  band. Positions are not negative, so they are rounded by adding a half.
- **Measured** against `drawRing()` and `drawRoundedBox()` by ReferenceBackend, canvas of 256 x
  256, drawn by SoftBackend, Core i5-12500T, at the tolerance of 4/64. Worst pixel as a part
  of full difference, pixels more than 1/16 off, bytes of the edgemap, and time to make it
  and to draw it:

      |                             | Pieces                       | Row by row                   |
      |-----------------------------|------------------------------|------------------------------|
      | Disc with outline, 200 px   | 11%   52   7.3 KB  30  26 us |  4%  0   5.8 KB  20  26 us   |
      | Pie of 7 slices, 200 px     | 18%   23   7.2 KB  28  25 us |  4%  0   6.5 KB  29  26 us   |
      | The same between pixels     | 46%   24   8.7 KB  34  30 us |  5%  0   6.8 KB  31  28 us   |
      | Donut of 7, outline and hub | 25%  202  14.2 KB  48  44 us |  5%  0  10.6 KB  40  45 us   |
      | Thin ring, 200 px           | 11%   52   5.7 KB  27  22 us |  5%  0   5.8 KB  19  23 us   |
      | Donut of 40 slices          | 82%  163  21.0 KB  77  57 us |  3%  0  16.3 KB  95  55 us   |
      | Donut of 24 px              | 39%   52   3.0 KB  10   9 us |  5%  0   3.3 KB  12  11 us   |
      | Button 200 x 60             | 11%   16   0.8 KB   7   7 us |  4%  0   1.1 KB   6   8 us   |
      | Panel 220 x 180, off pixels | 42%  733   1.9 KB  17  16 us |  6%  1   2.1 KB  15  19 us   |
      | Pill 120 x 40, outline 1.5  | 50%  208   1.1 KB   5   8 us |  3%  0   1.4 KB   5   9 us   |
      | Box 24 x 24                 | 31%   67   0.5 KB   3   6 us |  6%  0   0.7 KB   3   6 us   |

  At a tolerance of 2/64 the worst pixel is 2-3% off, for up to 25% more bytes and time to
  make. At 1/64 it is 1-2%, which is what SoftBackend is from ReferenceBackend when it draws
  the ring itself, for up to 70% more bytes and 60% more time, small shapes the most. Boxes
  are 0.2-0.3 KB larger than as pieces and take up to 3 us more to draw, as their corners
  have two to three bands in a row where they had one. Unit tests hold rings and boxes to
  the tolerance (`c_within16th`, `toleranceTest`), and gfxdevicetester differs where it did:
  10 tests on SoftBackend, 4 on Vulkan and SDL_GPU, 5 on GL, of 309. DX12Backend and
  MetalBackend were built and run by Tord 2026-12-03, with the Tints below, DX12Backend with
  its shaders made again: 13 of 311 differ on DX12Backend, the four of Vulkan and the nine it
  had, and the four of Vulkan on MetalBackend, see KNOWN_ISSUES.md.
- **Tints of the spec** (asked by Tord the same day: "apply tint from the specs so tint can
  be set on every separate surface"). RingSpec and RoundedBoxSpec had a Tint for each color
  already: each slice, outline, hub and back, fill and outline. They were ignored. A subclass
  now gives EdgemapShape a Tint for each color and the rect they are placed in, and the
  edgemap gets a Tint of its own for each (`placedTint()`): the stops multiplied by the
  color, which is the Tint multiplied by the color as stops are interpolated straight, since
  an edgemap has a color or a Tint and not both. And the geometry moved from the rect of the
  spec to that of the edgemap, which is whole pixels and for a ring without back color only
  the circle: begin and end of a linear one so that the position along the gradient is the
  same at every point also when the rects differ more one way than the other, center and
  radius of a radial one. A mix is made of its parts made so. Drawn by ReferenceBackend, a
  ring and a box with Tints of every kind are within the tolerance of `drawRing()` and
  `drawRoundedBox()` by the same backend, on pixels, between them and in a rect wider than
  the ring (`tintsTest`). A Tint set, changed or taken away keeps the edgemap, as a color.
  EdgemapShape keeps the Tints, so those of `spec()` stay.
- **SoftBackend crashed on an edgemap without Tints drawn after one whose Tint varies down
  its rows only,** found by the tests of the above: the way through for edgemaps with nothing
  that varies left the count of colors with such Tints as the edgemap before had it. Fixed
  (`m_nEdgemapColumnSlots`), and in `tintsTest`.
- **Not done:** an update that writes only the rows that have changed. See KNOWN_ISSUES.md.

### Build setup (2026-11)

- **`CMakePresets.json` is the shared build setup,** with a configure preset per WonderApp
  framework and platform, read by VS Code, Visual Studio, CLion and `cmake --preset`. All of
  them build in `build/`, as the folder per platform (`tuxbuild/`, `vsbuild/`) was an accident of
  history. Linux builds with Ninja, in Debug or, with the `-release` presets, Release. Windows
  builds with Visual Studio and macOS with Xcode, both multi-config.
  Personal presets go in `CMakeUserPresets.json`, which is git-ignored.
- **`.vscode/` stays out of git.** Developers use different IDEs, and VS Code needs little: one
  launch configuration for the launch target picked in CMake Tools, run from the repository root,
  covers every tool, see `README`. CMake has no target property for a VS Code debugger, as it has
  for Visual Studio and Xcode in `target_working_directory()`.

### WonderApp on Wayland (2026-11)

- **wappsdl3gl windows render into a GlSurface of their own,** flipped into the back buffer and
  swapped in when something was drawn, as Wax only draws what changed and the back buffer doesn't
  keep its content. What is drawn into the front buffer never shows on Wayland. The bytes are
  copied as they are, as the window of an EGL context isn't sRGB-capable.
- **SDL3 windows present again when exposed.** The decorations SDL draws with libdecor only change
  when the window commits a frame, so without that the border of a resizable window keeps an input
  region over all of it and catches the pointer.

### gfxdevicetester timing (2026-11)

Three runs of all 294 tests on DX12Backend (Arc B580, `gfxdevicetester --performance`) are within
10% of each other for every test and within 5% for 289 of them, median 0.6%, after the first four
changes below. Before them two saved results differed by -83% to +90%. On GlBackend two runs are
within 10% for 250 of 257 tests, leaving out four suites drawing shapes that come at two speeds
there, see KNOWN_ISSUES.md.

- **A measurement ends with `Backend::waitForCompletion()`, not with reading back a pixel**
  (`sync_testee()`). The GPU backends read back the whole canvas for one pixel, which took 16-17 ms
  on DX12Backend (Arc B580) against 10 ms for the calls being timed and 0.2 ms for an empty render
  pass. Subtracting it as baseline wasn't the problem, leaving the GPU idle for 2/3 of the time
  was: it lowered its clocks, by how much depended on what had run before, and the same test came
  out anywhere from 1x to 6x its real time (Tile 2.7 us, measured as 7.6-17 us), differing by -83%
  to +90% between two saved results. Whatever is added to a measurement that isn't the test has to
  stay far below `c_perfTargetTime`.
- **A measurement is several frames sent off back to back, waiting only for the last**
  (`time_test()`, `c_perfFrames`). Waiting for every frame left the GPU idle while the next one
  was recorded, and its clocks went up and down in a sawtooth: the same measurement repeated back
  to back took anywhere from 7 to 12 ms. Sent off as an application would, the GPU works on one
  frame while the next is recorded. The time per run is therefore how much longer a frame takes to
  get through, the time of the calls or that of the GPU, whichever is longer, and not their sum
  as before. Results from before this can't be compared with new ones. A change on the side that
  isn't the bottleneck of a test doesn't show, timing the calls and the GPU separately would be
  the way to get at that.
- **A GPU gets a heater before each test** (`heat_testee()`): blended fills of the whole canvas,
  next to nothing to record and a lot to draw, run until they are as fast as we have seen them.
  A test that leaves the GPU with less to do lets it lower its clocks, be it one where recording
  takes longer than drawing or one with a slow `init()` or `exit()`, and the tests after it then
  took up to 9 times as long in all their measurements of a pass (PatchBlitTests, which come
  after CanvasFormatTests). Running the test itself for longer was no way out, since we don't
  know how fast it should be and the clocks come up in steps with plateaus of half a second. The
  heater is the same every time, so its time tells us where the clocks are.
- **Calibration settles for the same number of calls every time** (`calibrate_test()`). The time
  per run changes with the number of calls in a frame (BlitGridInter 180 us with 12 calls, 220 us
  with 100), and the number came from the time of a single call, which is mostly noise for a fast
  test, so it differed by up to 10 times between two runs of the tester. Now it only goes by
  measurements long enough to trust and is rounded to a few values per decade.
- **Performance runs keep to the fastest cores** (`FastCoresScope` in `gfxdevicetester.cpp`, Linux
  only so far). On a hybrid Intel CPU the scheduler moved the timing thread between performance and
  efficiency cores every second or so, which made tests bound by the CPU, like those generating
  Warpmaps, 20-70% slower for seconds at a time.
- **Clocks are left to the user.** Laptops lower their clocks once a power budget averaged over
  tens of seconds is spent, which halved the P-core clock of an i5-1245U after about half a
  minute of runs, at falling temperatures. Runs back to back don't let it recover. For comparable
  results, turn turbo off (`intel_pstate/no_turbo`) or cap the clock while timing.

### Shape shaders on GPUs (2026-11)

On GlBackend, rounded boxes took 1.8 times as long as on the old GlBackend with its own GLSL, on
Intel UHD 770 (Mesa). Rings and pie charts took 1.1 times as long, on Windows (Arc B580) all shapes
3-11 times as long. The shaders work the same, the time went to how the HLSL is turned into GLSL.
Now rounded boxes take 0.7 times as long as on the old GlBackend, rings and pie charts 0.8-0.95
times and line caps 0.25-0.4 times, and VulkanBackend gains about the same. On Windows (Arc B580)
line caps still took up to 4 times as long as on the old GlBackend after the first three changes
below, when the other shapes were level.

- **DXC compiles as HLSL 2018** (`-HV 2018`, all three compile_shaders.py). The default, HLSL
  2021, short-circuits `&&`, `||` and `?:`, so each became a branch, and a branch that reads a
  buffer isn't flattened by the drivers: the corner tests of a rounded box were a chain of
  branches each waiting for a read. FXC, which DX12Backend compiles with, never short-circuits, so
  the shaders already had to work without it. Rounded boxes 1.5 times as fast.
- **A pixel shader for each kind of shape** (`shape.hlsl` and `ps_shape_box.hlsl`,
  `ps_shape_ring.hlsl`, `ps_shape_line.hlsl`, `PipelineKind::ShapeBox`, `ShapeRing` and
  `ShapeLine`), as warps already had. With all three in one, rounded boxes, which need the least,
  took 1.6 times as long, rings and lines 5-10% longer: the driver gives a shader registers and
  threads by its largest part. Drawn boxes alone also get SIMD16 on Intel, all three together
  only SIMD8.
- **Plain min() and max() in the GLSL** (`plain_min_max()` in `openglgfx/compile_shaders.py`). DXC
  makes HLSL's min() and max() NMin and NMax, which SPIRV-Cross can only write in GLSL as two
  isnan() and two selects around each. About 10% for rings and rounded boxes.
- **Lines without arrays indexed at run time** (`ps_shape_line.hlsl`). The part of a pixel inside
  the planes of a line was found by clipping the pixel to each plane in turn, with the corners in
  arrays indexed by how many there were. Mesa read them through chains of selects, 4760
  instructions and only SIMD8, and drivers that can't keep such arrays in registers put them in
  scratch memory. Now the area comes from Green's theorem: each pixel edge and the line of each
  plane is clipped to the others as an interval, and the pixel is half the sum of each interval
  times how far it is from the pixel center. Indices are all constants once loops are unrolled.
  Most pixels are crossed by one plane at most, which `halfPlaneCoverage()` covers, and the
  others mostly by two or three, so only those planes are gathered for the intervals, which take
  about n * n steps. Four or more, in lines thinner than 1.4 pixels and at spears, take a loop
  over all six planes of a line, which turns them around one place per step instead of indexing
  them. Unrolled, that and working out both round ends the general way took too many registers
  for SIMD16 on Intel. Mesa makes about 2170 instructions of the shader now, most of them in
  branches a pixel doesn't take, and runs it as SIMD16. On Intel UHD 770
  (Mesa) line caps take 0.3-0.5 times as long as before on GlBackend and 0.2-0.45 times on
  VulkanBackend. Results are the same as before in all of gfxdevicetester on both: the area is
  exact both ways.
  Lines on top of each other need care: a pixel edge and a plane facing the same way count once,
  and planes facing each other both count, which cancels out. Lines less than 1e-6 apart in
  direction are taken as parallel, with the distance between them worked out the same from both,
  as normals that should be exactly opposite can be a little off, and a multiplication fused into
  an addition leaves the cross product of two of them a little off 0.
- **No pipeline for lines without caps unless there are some** (`GpuBackend::_drawLines()`). A
  line command set the pipeline of lines without caps first, then that of lines with caps, so
  one with only capped lines switched pipelines twice for nothing. On Windows (Arc B580) the line
  caps tests that draw each line in a clip of its own, one command per line, stayed at 4.6 times
  as long as on the old GlBackend after the new line shader, which made the others 1.5-13 times
  as fast. Those tests now take 0.65-0.9 times as long on GlBackend and 0.4-0.9 times on
  VulkanBackend on Intel UHD 770 (Mesa), where the shader takes most of their time.

Not yet timed on Windows, where the shapes were slowest, nor with DX12Backend and MetalBackend.
MetalBackend gets all but the plain min() and max(), which MSL has, DX12Backend only the shader
per kind, as FXC doesn't short-circuit.

### DX12Backend: surfaces (2026-11)

Compared with GlBackend on the same Windows machine (Arc B580), DX12Backend was level in all of
gfxdevicetester (median 1.01) but for tests making D3D12 objects or reading pixels with the CPU:
canvas layers 130-200 times as long, WarpTests making their Warpmaps for each run 5-17 times,
ReadbackTests twice. Timed with the changes below (2026-11-23): canvas layers 5-9 times as long,
ReadbackTests 1.7 times, and with canvases without a pixel buffer, see the section of that name
below, canvas layers 1.5-3 times as long. See "DX12Backend: canvas layers" in KNOWN_ISSUES.md for
what is left.

- **The pixels of a DX12Surface are in CPU cached memory** (`_createDeviceObjects()`, 95e05825),
  a custom heap with the properties of a READBACK heap, created in COMMON. The pixels are read as
  much as they are written: by whoever has a PixelBuffer, by `alpha()`, by the premultiplying copy
  for uploads and the unpremultiplying after readback. In the upload heap, write-combined on a GPU
  of its own, reading took around 60 ns per pixel. The GPU only ever copies from these pixels.
- **Premultiplying writes its buffer once and never reads it** (`GpuTools::convertAlpha()` from
  one buffer into another), as that buffer is in the upload heap. Uploads copy straight from the pixels when
  they are all opaque or transparent black, as a new canvas is, without a buffer of their own.
- **No buffers kept for Warpmaps that might be made.** Each DX12Warpmap makes a committed
  resource, about 250 us. Keeping the buffers of Warpmaps that go away for new ones, up to 32 MB,
  was tried and taken out again: Warpmaps are usually made once and kept for long, and memory
  shouldn't be held for what might come. Shared blocks, which GL drivers carve buffers out of,
  took the cost away since, see below. WarpTests make their Warpmaps in `init()`, as
  the other suites do with what they draw, so they compare drawing. "Cylinders made each run"
  makes them for each run.

### GPU surfaces on GpuSurface (2026-11)

Decided with Tord. DX12Surface and VulkanSurface were the same class twice on the CPU side, and
all four GPU surfaces had their own constructors, palette conversion and premultiplying.

- **GpuSurface (`wax/source/wax_gpusurface.h`) is the base of DX12Surface, VulkanSurface and
  MetalSurface.** It has the pixels the CPU reads and writes, which of pixels and texture is the
  newer and where (`m_dirtyRect`, `m_bBufferNeedsSync`), the palette, the pixels in plain memory
  of a surface the API gives nothing for, and the pixel buffer a canvas gets when its pixels are
  first asked for. A subclass picks the format of the texture, makes what is on the device and
  copies between pixels and texture: `_setTextureFormat()`, `_createDeviceObjects()`,
  `_createPixelBuffer()` and `_readBack()`, and `_waitForUpload()` and `_updatePending()` if its
  uploads need them. That follows the line of GpuBackend: lifetime of resources,
  synchronization and device loss stay with each backend, as does when an upload happens.
- **A surface is made by one sequence** (`GpuSurface::_setup()`), called by the constructor of the
  subclass as it calls what the subclass implements. The four `create()` of each class turn their
  arguments into a `PixelSource`, so each class has one constructor.
- **`create()` returns null for a blueprint that isn't valid or a format without a texture,** on
  all four, as GlSurface and MetalSurface did. DX12Surface and VulkanSurface gave a surface
  without a texture and an error. Pixels in plain memory are for when the device gives nothing:
  none set, lost, or out of memory.
- **Pixels are little endian,** as the texture formats are laid out by byte. DX12Surface and
  MetalSurface said native, which is the same on what they run on.
- **Premultiplying and the palette as the shaders read it are in GpuTools,** used by all four.
  What is sent to a texture gets no premultiplied copy when every pixel is opaque or transparent
  black, which only DX12Surface looked for.
- **MetalSurface sends pixels to its texture when it is used,** where `pullPixels()` committed a
  command buffer and waited for the GPU every time, and creating a surface with pixels did too.
  MetalBackend has it done before the surface is drawn from or into (`syncTexture()`), in a
  command buffer of its own committed there, so ahead of the session in the queue. The copy reads
  the pixels when the GPU gets to it, so `allocPixelBuffer()` waits for the last one. The palette
  is in plain memory, where it was in a Metal buffer nothing on the GPU read.
- **All three backends call `notifyRendered()` when they bind a surface as canvas** (Tord:
  consistency first, then fix what breaks). MetalBackend kept a list of the canvases of a session
  and marked them when the session had been committed, as reading a texture back doesn't wait for
  a session being recorded, which it does with DX12Backend and VulkanBackend. See "MetalSurface:
  pixels asked for during a session" in KNOWN_ISSUES.md for what that leaves. Changed after the
  test runs below, and not compiled.
- **GlSurface isn't built on GpuSurface.** It keeps no pixels unless `buffered`, palette based or
  `Alpha_8`: the texture is the only copy, `allocPixelBuffer()` makes a buffer for the call and
  `alpha()` reads an alpha map of a byte per pixel. That is the leanest of the four and another
  model, so a base class would only have been in its way. It uses the helpers in GpuTools. Making
  the other three as lean, which is what `buffered` says, is a decision of its own, taken since:
  see "GPU surfaces: pixels kept once" below, where GlSurface was put on GpuSurface after all.
- **Left in:** `unload()`, `reload()` and `isLoaded()` of GlSurface and MetalSurface and the two
  pixel counters of GlSurface. Nothing in the repository calls them, but they are public API, so
  taking them out belongs on breaking-changes.

Tested on Windows (Arc B580): gfxdevicetester gives the same results as before on all 262 tests
with DX12Backend and GlBackend, unittester passes, and in a Debug build 51 tests of canvases,
layers, readback, mipmaps, palettes and warps give the same with the device removed and replaced
before they run. VulkanBackend on Linux (Intel UHD 770 with Mesa, validation layer on and silent)
and MetalBackend on a Mac (x86_64, Debug) built as they were written and give the same results
as before on all 262 tests too, VulkanBackend also with garbage written to every new image and
pixel buffer. All at e4e1e9b5 against 50102486.

### DX12Surface: canvases without a pixel buffer (2026-11)

Decided with Tord, after timing where canvas layers spent their time: 2.4 of the 2.55 ms of
gfxdevicetester's CanvasLayerTest1 went to making the four DX12Surfaces of the layers, each a
texture (345 us), a buffer for its pixels (160 us), zeroes written to that buffer (17 us), all of
it read to see if it needed premultiplying (64 us) and then uploaded to the texture, which
DeviceGen2 clears with a fill right after.

- **A canvas that isn't `buffered` and is created without pixels or fill color has no pixel
  buffer** until its pixels are asked for: `allocPixelBuffer()`, `pushPixels()` and `alpha()` make
  it (`GpuSurface::_needPixels()`), marked as older than the texture, so it is read back into before it is
  read. That is what `buffered` of the Blueprint says, which DX12Surface didn't look at. It is
  half the memory of a canvas nobody reads, and with the upload gone CanvasLayerTest1 takes
  0.76 ms where it took 2.45 ms. Other surfaces are written by the CPU and keep their buffer, as
  does an indexed canvas, which can't be drawn to.
- **With a fill color the canvas gets its pixel buffer at once,** filled and uploaded as for any
  surface. Clearing the texture on the GPU instead would save that for a canvas nobody reads, but
  it has to be recorded by a DX12Backend, as uploads are. Left until something needs it: canvas
  layers are created without a fill color and cleared by DeviceGen2.
- **On the device is having a texture,** which `_evacuate()` and `_migrate()` went by the pixel
  buffer for. A canvas without one gets it when a working device is let go of, to read back into.
  When the device is lost it has nothing but what was rendered, which is gone, and it is marked
  as having lost its content like any canvas. Back on a device it has a pixel buffer, as its
  pixels come from plain memory then.
- **Not kept between canvas updates:** what is left of a canvas layer is making its texture,
  about 350 us at 512x512. Placed in a heap that is there already it takes 21 us, but Tord doesn't
  want canvases or memory for them kept behind the scenes. If it is to be solved, by layer
  surfaces that whoever owns the canvas supplies or keeps.
- VulkanSurface and MetalSurface have the same since they were built on GpuSurface, see "GPU
  surfaces on GpuSurface" below. VulkanSurface no longer sends the unspecified pixels of a new
  surface to its texture: an image nothing has been sent to stays in the layout it was created
  in, which VulkanBackend takes it out of like any other.

Tested on Windows (Arc B580): gfxdevicetester gives the same results as before on all 262 tests,
and in a Debug build the same for 43 tests of canvases, layers, readback, mipmaps and warps with
the device removed and replaced between starting up and running them, which takes the surfaces
made by then off the device and back, as without. That took holding the run back some frames, see
SUGGESTIONS.md. Not tested: the device removed while drawing, and a working device being let go
of, which is when a canvas without a pixel buffer gets one to read back into.

### GPU surfaces: staging and plain memory (2026-11)

Step 1 of "GPU surfaces: pixels kept once" below, decided with Tord 2026-11-24. It
replaces what "DX12Backend: surfaces", "GPU surfaces on GpuSurface" and "DX12Surface: canvases
without a pixel buffer" above say of where the pixels of a surface are and of the pixel buffer of
a canvas.

- **GpuSurface has the pixels of every surface but a canvas, in plain memory.** A subclass makes
  staging memory (`_allocStaging()`), has a rectangle of it copied to the texture (`_pull()`) and
  reads a rectangle of the texture back (`_readBack()`). It no longer has a buffer with our
  pixels, nor says how their lines are to be padded.
- **Lines of kept pixels start on four byte boundaries.** With D3D12 they were padded to 512
  bytes, as what a texture is copied from has to be, so a 16 x 16 icon had 8 KB of pixels where it
  now has 1 KB.
- **`buffered` of the Blueprint does nothing** for the three, until it goes.
- **A PixelBuffer of a canvas is staging memory of the rectangle asked for,** which the GPU
  copies from where it is. What needs premultiplying is copied by a second buffer. The surface
  keeps a list of what it has handed out, as `freePixelBuffer()` gets a pointer.
- **A canvas without a device has pixels like any surface,** and lets go of them when they are on
  their way to a texture again and no PixelBuffer points into them.
- **Reading back makes a buffer for the rectangle and lets go of it.** A DX12Surface kept the one
  it read back by, so a canvas that had been read had its pixels three times: texture, pixel
  buffer and that.
- **`alpha()` of a canvas reads a map of a byte for each pixel,** made by reading the canvas back
  when first asked for and again after it has been rendered into or written.
- **DX12Backend stages what a batch of surfaces has to send in one buffer**
  (`_stageUploadBatch()`), up to 64 MB a buffer unless one surface has more. That is one buffer
  made where each surface had one for its pixels, and nothing rounded up to 64 KB. It is in an
  UPLOAD heap, as it is written once. A PixelBuffer of a canvas is in the CPU cached memory the
  pixels of a DX12Surface were in.
- **Nothing waits for an upload with D3D12,** which `allocPixelBuffer()` did when the GPU hadn't
  read the pixels yet. Nothing on the GPU reads our pixels now.
- **A lost device takes nothing of a surface that keeps its pixels.** A canvas is read back if the
  device works, otherwise cleared and marked with `isContentLost()`, also one that was created
  with pixels or a fill color and never rendered into, which had them back before. With the
  device removed and replaced ahead of gfxdevicetester's tests, that is what shows: the three
  canvases of SurfaceFillTests come out cleared.
- **VulkanBackend records the uploads of a surface in its own command buffer**
  (`_recordUploads()`) when it is about to draw from or into it, outside the render pass and
  after having other backends submit what they have recorded. VulkanSurface submitted every
  backend and waited for the GPU before and after each upload. Reading back records what is to
  be uploaded in the command buffer it reads with, so it waits once. A rectangle starting at an
  offset that isn't a multiple of four goes by a buffer of its own, as Vulkan doesn't promise
  such a copy for every queue.
- **MetalSurface commits its uploads as before,** and nothing waits for them either. `unload()`
  reads a canvas back, where what was rendered into it was lost.
- **A PixelBuffer is the pixels of the surface or memory of its own,** so only what is pulled is
  written and only what is pushed has been read. That was so with GlSurface already, and is
  what the documentation of Surface says, but the first version of the test below filled a
  buffer before pushing part of it, which wrote the surface itself with the software renderer.
  For `resources/surfaces.md` of the guide, with step 2.

Tested on Windows (Arc B580): gfxdevicetester gives the same results as before on all 262 tests
with DX12Backend and GlBackend. "Rectangles" of ReadbackTests is new: it writes and reads parts
of canvases through parts of pixel buffers. With DX12Backend it differs where "Readback" does,
at the canvas D3D12 has as XRGB_8 for RGB_565. With GlBackend it differs for the one in
KNOWN_ISSUES.md, as GlSurface can't read part of a surface it has no pixels of. In a Debug build,
63 tests of canvases, layers, readback, mipmaps, palettes, blurs and warps give the same with the
device removed and replaced before they run, but for the three canvases above.

Timed with DX12Backend (two runs each): the median of the 262 tests is 1.000 of what it was.
"Readback" takes 5.3 ms where it took 3.2: each of its six canvases is read back twice a run,
for its pixels and for `alpha()`, and each time a buffer is made. "FillColor" of
SurfaceFillTests takes 0.9 ms where it took 9 us: it reads three canvases that are never
rendered into, which had their pixels at hand. See SUGGESTIONS.md.

Not done: VulkanSurface and MetalSurface are not compiled. What the debug layer of D3D12 says
hasn't been looked at. How long it takes to load the surfaces of an application hasn't been
timed. A working device being let go of was run with the next section.

### GPU surfaces: pixels kept once (2026-11)

Decided with Tord 2026-11-24 and built the same day, in three steps: staging and plain memory
(the section above), the restorer with `buffered` gone, and GlSurface onto GpuSurface. It
replaces what "GPU surfaces on GpuSurface" above says of GlSurface standing by itself and of
what was left in, and what the section above says of `buffered` and of canvases created with
pixels.

**The rule: a surface keeps its pixels unless it is promised them back.** The promise is a
restorer in its Blueprint, which is called when the texture is lost. A canvas is the other case:
the GPU writes it, so pixels kept would be old ones, and whoever rendered into it does that again.

| Surface | Kept in plain memory | After a lost device | Read by the CPU | Written by the CPU |
|---|---|---|---|---|
| Without restorer | All pixels | Sent again | At once, in place | In place, then copied to staging |
| With restorer | An alpha map, if not all is opaque | Restorer called | Read back, waits for the GPU | Straight into staging |
| `Alpha_8`, palette based | All pixels, restorer or not | Sent again | At once, in place | In place, then copied to staging |
| Canvas | Nothing | Restorer called if it has one, else `isContentLost()` | Read back, waits for the GPU | Straight into staging |

At rest an `ARGB_8` surface takes 8 bytes a pixel without restorer, 5 with one (4 if all of it is
opaque) and 4 as a canvas, 5 once `alpha()` has been asked. So for whoever makes a surface: give
a restorer to what is only written, and none to what is read.

Surfaces without pixels of their own:

- **`allocPixelBuffer()` hands out staging memory** of the rectangle asked for, and `pullPixels()`
  has just that region copied to the texture. That is the fast path for a stream: the producer
  writes straight into what the GPU copies from.
- **The whole rectangle must be written if `pushPixels()` is skipped.** In staging memory the
  rest is whatever was there.
- **`pushPixels()` reads the rectangle back and waits for the GPU.** Colors are unpremultiplied
  and lose precision where alpha is low, so what is read regularly should keep its pixels.
- **The alpha map is a byte for each pixel,** written with the pixels and not made as long as
  all that has been written is opaque. A canvas reads its texture back for it.
- **`Alpha_8` and palette based surfaces keep their pixels** with a restorer too, which is never
  called. An alpha map would take as much as the pixels of the 8 bit ones. `Index_16` is with
  them (mine): its alpha comes by the palette, which can change after the pixels were written.
  A side effect is that the glyph cache gets through a lost device by itself.
- **What a surface is created with is written to pixels it has until they are sent,** not
  straight to staging memory (mine). That is a copy more, but DX12Backend stages what a batch of
  surfaces has to send in one buffer, where each would have had a buffer of at least 64 KB made
  for it. A surface that is never drawn from keeps them, as it has nothing in its texture.

The restorer:

- **A `std::function`** that takes the surface and returns a bool, `Surface::Restorer` (Tord,
  2026-11-25). It was a pointer to a function for a day, as `finalizer` is one, which Tord had
  picked over an object with a `restore()` to override. A plain function has the surface to go
  by, with its `identity` and its `baggage`. A lambda captures what it needs, which is what a
  plugin takes, see below, and what the observers of a surface already had. It is a member of
  Surface, so every surface is larger for it on all backends: 64 bytes for a `std::function`
  with MSVC as I recall, not measured, where the pointer was 8.
- **What a restorer captures has to be there as long as the surface,** which can be longer than
  whoever made it: a font or what is about to be rendered may hold the surface.
  `Surface::dropRestorer()` is for that. The surface declines from then on and stays one with a
  restorer, as what it keeps in memory was settled when it was made.
- **Called when the device has been replaced,** between frames, by `DX12Surface::migrateAll()`
  once every surface is on the new device, as a restorer may use other surfaces. The surfaces to
  call are held by strong pointers meanwhile, as a restorer may let go of surfaces. Not when the
  surface is first used: that spreads the work, but runs code of the application from inside
  rendering. An application that wants it spread declines and writes the pixels in its own time.
- **It returns true when the content is back, false when it did nothing.** After false the surface
  is cleared to transparent black and says `isContentLost()`, which is how a canvas without
  restorer ends up too. Clearing is sending zeros, from pixels made for it and let go of when sent.
- **`isContentLost()` goes back to false** when the restorer returns true or all of the surface
  has been written by one `pullPixels()`. A canvas without restorer says it from when the device
  is let go of, a surface with one when it has declined.
- **`Surface::declineRestore()`** is the one ready-made restorer, for streams.
- **A working device that is let go of is as a lost one** to a surface with restorer (Tord).
  Canvases without are read back, into pixels they have until they are on a device again.
- **A canvas with a restorer has it called** in place of being read back or left lost (mine, it
  wasn't talked through). So CanvasCapsule and the like could repaint from one instead of
  looking at `isContentLost()`, which none of them does yet.
- **Without a device, a surface without pixels gets them when first read or written,** zeroed, as
  its content is lost by then. That is no memory for those that are left alone meanwhile.

`buffered` is gone from the Blueprint, the C API (`wax_surfaceBP`, and `WAX_SAVE_BUFFERED_FLAG`,
whose value 8 is left unused), SurfaceWriter, the C# wrapper and the surface factory of the
plugin. The header of `.surf` files keeps the bit as reserved, so files written with it load.
`wax_surfaceBP` got `restorer` and `restorerData`: a `wax_restorer_func` takes the surface and
the data, and the C API wraps the two in a lambda, as it does for the observers of a surface.
`wax_getSurfaceBlueprint()` gives no restorer, as a `std::function` can't be handed back as a
function of C. New calls are `wax_declineSurfaceRestore()`, `wax_dropSurfaceRestorer()` and
`wax_surfaceIsContentLost()`. The layout of `wax_surfaceBP` changed, as it did for `fillColor`,
so plugins have to be built again.

Plugins (2026-11-25). A surface of a plugin is a PluginSurface in the plugin, which passes
every call on to a surface in the host. The host can't call the restorer of the plugin, which
takes the PluginSurface, so:

- **The host gets `PluginSurface::_restoreFromHost()` as restorer and the PluginSurface as its
  data,** which calls the restorer of the Blueprint with the PluginSurface. A table from surfaces
  of the host to PluginSurfaces was the other way, with the restorer still a pointer (Tord asked
  why not a capture).
- **PluginSurfaceFactory makes the PluginSurface first** and attaches it to the surface of the
  host when that is made, as the host needs the pointer with the Blueprint. It was made from
  the host's surface before. A host that fails to make its surface now gives null, where the
  factory went on with a null object.
- **The destructor of a PluginSurface drops the restorer** of the host's surface, which may
  outlive it.
- **`isContentLost()` is virtual** and PluginSurface asks the host, so CanvasCapsule, Glow and
  the charts of a plugin see that their canvases were cleared.
- **`surfaceIsContentLost` and `dropSurfaceRestorer` are new at the end of `wg_surface_calls`,**
  so a plugin built with them doesn't start in a host from before.
- **The restorer of a plugin runs on the thread the host replaces its device on,** between
  frames, as the host calls it. That is where pluginworkbench calls the plugin anyway. Whether
  it is for every host hasn't been looked into.

Tested on Windows (Arc B580, 2026-11-25): gfxdevicetester gives the same results as before on
all 266 tests with DX12Backend and GlBackend, and unittester passes. Plugins were run with
pluginworkbench on wappwin32dx12 in a Debug build, with surfaces added to the test plugin as a
temporary change and the device removed every three seconds:

- The restorer of a surface, a lambda with a capture, was called with the PluginSurface and
  filled it. The surface read back as before the loss and said no lost content.
- A surface that declines and a canvas without restorer said `isContentLost()` and read back
  cleared. A surface without restorer never said it. Its pixels weren't read after the loss.
- A surface with a restorer that was let go of at once never had it called.
- A CanvasCapsule in the plugin didn't crash. Whether it painted again wasn't looked at.
- The debug layer of D3D12 said nothing but that the device was removed.

Not run: a surface of the host that outlives its PluginSurface, which is what dropping the
restorer is for (the call is made, with the surface going away right after), the C# wrapper,
which nothing here builds, and VulkanSurface, MetalSurface and SdlGpuSurface, which take the
restorer from GpuSurface. To get pluginworkbench to run a plugin on Win32, `Win32API` got its
`openLibrary()`, `loadSymbol()` and `closeLibrary()`, which were left to do. It then aborted in
its first frame for another reason, see "A surface with no height gets past
`_isBlueprintValid()`" in KNOWN_ISSUES.md.

GlSurface on GpuSurface:

- **It sends what is written when it is written,** as before, since `glTexSubImage2D()` has
  copied when it returns. GpuSurface gives such a subclass (`m_bPullsAtOnce`) pixels to copy from
  where they are, so nothing goes by staging memory but what has to be premultiplied.
- **Its pixels are little endian** like those of the others, where they were in the byte order
  of the Blueprint. A PixelBuffer says which it is.
- **It keeps its pixels unless it has a restorer,** where it kept none unless `buffered`. That is
  more memory for an application that gives none.
- **Part of a surface is read through a framebuffer,** made when first needed. If GL won't make
  one of the texture, which it doesn't promise for every format, all of it is read and the part
  copied. That fixes "Rectangles" of ReadbackTests.
- **`alpha()` of a canvas reads an alpha map,** read back whole when the canvas has been
  rendered into, where it read one pixel for each call. See SUGGESTIONS.md.
- **A Blob is copied from,** where a `buffered` surface took it over, and its pitch no longer
  has to be a multiple of four.
- **`unload()`, `reload()`, `isLoaded()` and the pixel counters are gone,** from MetalSurface
  the first three.

Tested on Windows (Arc B580): gfxdevicetester gives the same results as before on all 263 tests
with DX12Backend and GlBackend, but for "Rectangles" on GlBackend, which is right now.
ReadbackTests and SurfaceFillTests have a restorer where they had `buffered`. New in
ReadbackTests: "Restorer" writes and reads rectangles of surfaces with a restorer that fills
them again, two of them sRGB, and "WriteAll" and "WriteAllRestorer" write all of a 256 x 256
surface each run. All three give what the software renderer gives on both.

In a Debug build with DX12Backend, with temporary changes that ran the tests, replaced the
device and ran them again: with the device removed, "Restorer" gives the same after, as do the
other tests of ReadbackTests, canvas layers, mipmaps and palettes. Of SurfaceFillTests, the
surface whose restorer declines and the three canvases come back cleared, the first with alpha
0 from `alpha()`, and the surfaces that keep their pixels as they were. With a device that
worked, the two canvases without restorer were read back and came through, and the two surfaces
with a restorer that declines were cleared.

Everything builds for wappwin32dx12 and wappsdl3gl, and unittester passes.

Timed on Windows (Arc B580) with `gfxdevicetester --performance`, each backend against a build
of the commit before all three steps (7842e2ee), two runs of each taken in turn. Run to run, nine
tests of ten are within 1% on DX12Backend, and within 4% before and 14% after on GlBackend, whose
second run after was the uneven one.

- **DX12Backend: the median of the 262 tests is 1.002 of before.** The three blur tests take
  95-100 us where they took 181-187, "A8_Fills" 4.6 us where 7.5 and the four tests of drawing
  into a canvas 1.3 us where 1.6. That was there with step 1 already and taken for noise between
  sessions then. Why hasn't been looked into: all of them draw into canvases that are drawn from
  in turn.
- **Reading canvases costs more with DX12Backend,** as step 1 found: "Readback" 5.2 ms where it
  took 3.2, and "FillColor" 1.15 ms where it took 9 us, as four of its surfaces are read back
  each run where all seven had their pixels at hand.
- **GlBackend: the median is 0.995 of before.** "Readback" takes 2.9 ms where it took 2.2, as
  `alpha()` of a canvas now reads all of it back. The two canvas layer tests and "FillColor" take
  14-23% less, the first most likely as a canvas no longer gets a framebuffer for reading when
  it is made. "GradientBlur" took 13% more in both runs, where the other two blur tests didn't,
  which I take for noise.
- **Writing all of a 256 x 256 surface: "WriteAllRestorer" takes 150 us with DX12Backend and
  80 us with GlBackend.** With D3D12 that is the time it takes to make a buffer, which is made
  for each PixelBuffer of a surface without pixels. "WriteAll", without restorer, shows 5 us with
  DX12Backend and 80 us with GlBackend, but the 5 us is not what a stream pays: the tester runs
  a test many times in one canvas update, and DX12Backend sends what was written once for all of
  them, in a buffer it makes outside what is timed. A surface written once a frame pays for a
  buffer either way, and for one copy more without restorer. So with D3D12 a restorer gains
  memory and a copy, not the buffer, and with OpenGL memory only. Timing one write a frame takes
  another kind of test.

On Linux and on a Mac, at d9508fe6 (2026-11-25, Debug), all of it compiled with no fix:

- **Linux** (Intel UHD 770, GL on llvmpipe): all targets with `linux-wappsdl3vk`,
  `linux-wappsdl3gpu` and `linux-wappsdl3gl`, unittester passes with each. gfxdevicetester:
  VulkanBackend 4 differ and SdlGpuBackend the same 4, GlBackend 3, of 266. What was there before
  is unchanged, and of the new ReadbackTests Restorer, WriteAll and WriteAllRestorer are OK on all
  three. No messages from the validation layer of Vulkan, with VulkanBackend or with SDL_GPU in
  debug mode.
- **Mac** (x86_64): all targets with `macos-wappcocoametal`, `macos-wappsdl3metal` and
  `macos-wappsdl3gpu`, but for two bundle steps, see KNOWN_ISSUES.md. That is the first time
  MetalSurface compiled on GpuSurface. unittester passes with each. gfxdevicetester: MetalBackend
  13 differ of 266 with both frameworks, where the 261 tests of bcf58e51 are unchanged and the
  13th is Rectangles of the new ReadbackTests, and SdlGpuBackend 10, with ReadbackTests sheared
  until uploads on Metal had tight rows, see "SdlGpuBackend" under Decided.

Not done: of applications only pluginworkbench has been run with it, besides gfxdevicetester and
unittester, and that run is the only one where the debug layer of D3D12 was listened to, see
Plugins above. Restorers through a replaced device have only run with DX12Backend.

### GPU backends: no shaders compiled at startup (2026-11)

GlBackend made all its 28 programs when created, and the first DX12Backend compiled all shaders,
which an application drawing with a few of them waited for: 130 ms on GlBackend with the driver's
cache of compiled shaders warm, 2.4 s on DX12Backend (Windows, Arc B580, Release). Small
applications should start fast and not feel heavy. gfxdevicetester gives the same results as
before on both.

- **GlBackend makes a program the first time something is drawn with it** (`_program()`), which
  takes 1.5-17 ms each. `create()` doesn't fail on shaders that don't compile anymore, as it
  compiles none: it checks for OpenGL 3.3, and a program that can't be made is reported once and
  draws nothing.
- **Program binaries are kept per program, as each is compiled** (`s_programBinaries`), where
  those of all programs were fetched at startup. A second GlBackend loads its programs from them.
  `shaderBlob()` puts the ones there are in a blob an application can save, and `setShaderBlob()`
  takes them back the next time it starts. Run with OpenGL 4.1, as binaries need: 23 programs
  loaded in 105 ms, against 408 ms compiling them with a cold driver cache. A blob cut short or
  with binaries the driver turns down ends in compiling. No app framework saves the blob.
- **DX12Backend has its shaders compiled, as bytecode that is checked in**
  (`dx12gfx/wax_dx12shaders.cpp`, made by `dx12gfx/compile_shaders.py` with FXC), so it compiles
  nothing and no longer needs d3dcompiler_47.dll. Compiling each when first needed was tried
  first: fills and blits took 30-35 ms each, but rounded boxes 150 ms, rings 490 ms and lines with
  caps 650 ms, each a pause the first time something of the kind was drawn. A small test run went
  from 3.4 s to 0.95 s. The 37 shaders are 552 KB, 1.7 MB as source, written as 32-bit words to
  keep that down, where the HLSL was 314 KB.
- **Decided with Tord: checked in rather than compiled by FXC when building,** as the shaders
  of the other backends are, so that building needs no shader compiler and DX12Backend builds
  without CMake. The cost is that FXC only runs on Windows: shaders changed elsewhere leave the
  bytecode out of date. `wax_dx12shaders.cpp` says which sources it was made from,
  `compile_shaders.py --check` compares that with the HLSL, and CMake warns when configuring.
- **Debug builds draw with the same optimized shaders** as release builds, where DX12Backend
  compiled them unoptimized with debug information. For debugging a shader, compile it by hand.
- **One list of shaders,** that of `vulkangfx/compile_shaders.py`, which the DX12 script uses as
  the Metal and GL ones do. `wax_dx12shaders.cpp.template` and the Ruby step are gone.
  `GpuBackend::_vertexShaderName()` and `_pixelShaderName()` say which shaders a kind of pipeline
  has, used by all four backends since.


### DX12Backend: small buffers out of shared blocks (2026-11)

Each DX12Edgemap, DX12Warpmap and palette of a DX12Surface had a buffer that was a committed
resource of its own, which D3D12 makes at least 64 KB and takes about 250 us to create. Decided
with Tord: they keep a buffer of their own, but get it from DX12BufferPool
(`dx12gfx/wax_dx12bufferpool.h`), as a range of a block they share. D3D12 binds these buffers by
address, so nothing changes in shaders or in how they are bound.

- **Blocks are upload heap buffers of 64 KB,** mapped for as long as they exist and made when
  needed, so a small application has one block for all of them, what a single edgemap took.
  64 KB is the least D3D12 makes a buffer, so nothing is lost to rounding and a block with one
  buffer left in it holds little. Blocks first doubled in size up to 1 MB, which made fewer of
  them, but then one buffer left could hold 1 MB. Decided with Tord: the pool is there to save
  memory before time.
- **Buffers that don't fit a block get a resource of their own,** rounded up to 64 KB as all of
  them were before the pool. At default precision the Warpmaps of all generators but BallWarp
  stay under 42 KB up to 1024 pixels and most take a few KB, a ball passes 64 KB between 256 and
  512 pixels, and an edgemap takes about width * (segments - 1) * 32 bytes, so one of 1000
  pixels with three segments is at the limit. 128 KB blocks would pack those better and cost a
  small application 64 KB more.
- **A block is released when its last buffer is given back,** unless it is the only empty one.
  One empty block is kept, so a buffer made and let go of over and over doesn't take making a
  block each time, and there is never more than one. An application that makes and lets go of
  more than a block of buffers for each frame makes a block for each 64 KB over that, each frame.
  Accepted: resources are meant to be made once and kept.
- **What is taken of a block is kept track of outside it,** by RangeAllocator
  (`wax/source/wax_rangeallocator.h`): a list of the free ranges in ordinary memory, first fit,
  joined when given back, with unit tests. MemHeap wasn't used, as it keeps its bookkeeping in the
  memory it hands out, and the blocks are write-combined memory, which is very slow to read.
  RangeAllocator knows nothing of D3D12, so VulkanBackend can use it for its memory.
- **The buffers are only ever written.** That is why upload heap memory is right for them, where
  it was wrong for the pixels of surfaces, which are read. Two places did read them and no longer
  do: GpuEdgemap copied the old buffer into the new one when an edgemap got its first tint, and
  now fills the new one in from the samples, and the palette was premultiplied where it lay
  (`p[0] *= p[3]`), in VulkanSurface too, and is now worked out before it is written.
- **A range given back waits for the GPU** before it is handed out again, as draws recorded or
  on their way may still read it. One fence counts the submissions of all DX12Backends
  (`DX12BufferPool::submitted()`), and a range waits for the last one that may read it, which for
  one given back while a backend records is known once nothing is being recorded. This is how
  VulkanContext does it, on the thread that draws, without locks. So DX12Backend no longer holds
  these buffers for each submission, and replacing the buffer of an edgemap at its first tint no
  longer waits for the GPU. The thread pool that releases what DX12Backend holds is still there
  for textures and the buffers of frames.
- **Ranges are whole numbers of 192 bytes,** a multiple of the float4 of edgemaps and palettes,
  of the 24 bytes of a Warpmap vertex and of a cache line, so every kind can start at any range.
  The debug layer of D3D12 has nothing to say about buffers bound that way.
- **A device let go of takes the blocks with it.** Edgemaps and surfaces give their buffers back
  first and get new ones on the next device, as before. A DX12Warpmap, which wasn't moved to a new
  device before and held on to the old one, finds its buffer no longer valid and gets a new one
  when next drawn (`_prepare()`).
- **Surfaces stay as they are.** A small DX12Surface takes at least 128 KB, see KNOWN_ISSUES.md.
  Decided with Tord not to pool them: graphics is meant to be baked into larger surfaces anyway.

On Windows (Arc B580, Release): gfxdevicetester has 134 such buffers of 2.6 MB together, now in
27 blocks and nine resources of their own, 2.9 MB, where they took 8.6 MB or more. (Doubling
blocks took 3.1 MB in six.) A whole accuracy run makes 32 blocks and releases all but the one
kept. "Cylinders made each run" of WarpTests went from 848 us to 15 us, and the other 71 tests
of the edgemap, warp and palette suites take 0.85 to 1.01 times as long as before the pool,
median 1.00, the same with blocks of 64 KB as with doubling ones. All of gfxdevicetester gives
the same results as before on DX12Backend and GlBackend. A debug build, with the debug layer of
D3D12 on, gives the same results for the fill, edgemap, warp and palette suites after two
simulated device losses as without them.

### DX12Backend: the thread pool that releases resources stays (2026-11)

DX12Backend holds the textures and frame buffers that recorded draws use, and hands them to a
thread pool wait at each submission, which releases them when the GPU has passed the fence
(`_holdUntilDone()`, `_releaseWhenDone()`). Replacing it with a release on the thread that draws,
as VulkanContext and DX12BufferPool do, was suggested for being simpler. Decided with Tord to keep
it.

- **It releases without another frame being drawn.** Before it came (e9bf1670, 2026-10, from work
  on a plugin framework) resources were released in `beginRender()`, when their frame slot came
  round again. An editor of a plugin draws only when something changes, so what it let go of
  would stay until whenever that was. The reason wasn't written down then, this is what the diff
  says.
- **The thread that draws never waits for the GPU** or does the releasing.
- **What it costs is for hosts of plugins too:** the callbacks name our module as their library,
  so a host can't unload it while one runs, and the last backend and a lost device wait at most
  two seconds for callbacks still out, rather than hang the host.
- **Not for many instances as such.** Instances of one plugin share the statics of DX12Backend,
  and each plugin has a copy of its own. All DX12Backends of a module are taken to draw on one
  thread: `s_backends` and DX12BufferPool have no locks.


### SdlGpuBackend (2026-11)

A backend on the GPU API of SDL 3 (`wax/extensions/sdlgpugfx`), so that an application on SDL3
can use Wax without picking a backend for each platform: SDL_GPU draws with Vulkan, D3D12 or
Metal as it finds them. WonderApp has it as `wappsdl3gpu`, which renders each window into a canvas
of its own and copies that to the swap chain, as `wappsdl3gl` does. Built on GpuBackend,
GpuSurface and GpuEdgemap like the other GPU backends, with SdlGpuSurface, SdlGpuEdgemap,
SdlGpuWarpmap and their factories. All share one device, set by `SdlGpuBackend::setDevice()`.

- **A session is recorded and played back when it ends,** into a command buffer of its own,
  which is submitted then, as GlBackend plays back its sessions. SDL_GPU has no buffers the CPU
  writes to where the GPU reads them, and copies only in copy passes, outside render passes, so
  what a session writes and what has changed of the surfaces, edgemaps and Warpmaps it draws is
  uploaded in a copy pass in front of its render passes. That is when the Wax design says the
  objects are read. A command buffer per session also puts every session in front of what comes
  after it, so reading back needs no flushing of other backends. It costs about 0.1 ms per session
  more than VulkanBackend on Intel UHD 770, which otherwise is as fast. The render pass of a
  session on the default canvas can go into a command buffer of the application's instead, see
  "Drawing into a frame of the application's".
- **The same HLSL,** compiled to SPIR-V, DXIL and MSL by `sdlgpugfx/compile_shaders.py` and
  checked in, as for the other backends. Each platform has the formats SDL_GPU can have a device
  for there: SPIR-V everywhere but on Apple's, which have MSL, and DXIL too on Windows. SDL_GPU
  binds by slots of its own for each stage, kind and shader, so the script moves the registers to
  them and writes what each shader binds to `wax_sdlgpushaders.cpp`. The constants are the three
  cbuffers of DX12Backend as uniform buffers, as SDL_GPU has no push constants.
- **No dual-source blending:** Replace and Morph draw twice, the first taking away the part of
  the canvas the second color says, the second adding the color, see `hlsl/sdlgpu_dual.hlsl`.
  Multiply puts the two colors together in the shader and draws once: BlendModeMultiply of
  gfxdevicetester takes 18 us on Intel UHD 770, against 34 us on VulkanBackend. Two draws round twice and differ from one where triangles
  of a draw overlap, see KNOWN_ISSUES.md.
- **No swizzles, border colors or sampled integer textures,** so the shaders do what they are
  for on the other backends, see `hlsl/sdlgpu.hlsl`: Alpha_8 is R8 with the value moved to
  alpha, XRGB_8 reads alpha 1, clipping multiplies a texel clamped to the edge by the part of its
  footprint inside the source, which is what a transparent border gives, and palette indexes are
  in R8_UNORM or R16_UNORM, turned back into indexes by the largest index, which SdlGpuSurface
  puts in the header of the palette. The A8 of SDL_GPU wasn't an option: it is R8 with a swizzle
  on Vulkan, which a render target must not have, and Metal can't render into it.
- **Edgemaps and Warpmaps are uploaded whole when they have changed,** cycling the buffer, so
  sessions still in flight keep what they had, unlike on the other GPU backends.
- **Mipmaps** are made by SDL_GenerateMipmapsForGPUTexture(), as VulkanBackend blits them.
- **On Metal, uploads to textures come from rows as long as the region written.** The Metal
  driver of SDL_GPU (3.4.18) ignores `pixels_per_row` of SDL_UploadToGPUTexture() and takes the
  length of a row from the width of the region, which sheared every upload of a rectangle from a
  wider pixel buffer. So with that driver `SdlGpuContext::tightUploadRows()` is true, staging
  memory has no padding at the end of a row, and `SdlGpuSurface::_pull()` copies a rectangle
  narrower than its buffer to a buffer of its own, as it already does for offsets that aren't a
  multiple of four. Downloads are not affected. Other drivers are left as they were, so the copy
  is not made for them. If SDL fixes it, the flag can go.

gfxdevicetester on Linux, Release, with Vulkan: on Intel UHD 770 (Mesa) 266 tests, 4 differ, the
same ones and by the same amounts as on VulkanBackend: Mipmapped_0.4, ReplaceVerticalAndFlat,
Readback and Rectangles of ReadbackTests, see KNOWN_ISSUES.md. The same four on lavapipe. In debug
mode of SDL_GPU, with the validation layer of Vulkan, no messages.

With D3D12 and Metal, 2026-11-25:

- **D3D12** (Windows, Arc B580, Release, e5d6c4ae): 266 tests, 10 differ, none fail. The ten are
  the four above and the six of nearest sampling that DX12Backend and MetalBackend have, by the
  same amounts, see KNOWN_ISSUES.md. In debug mode the debug layer of D3D12 says nothing while
  drawing, only that objects are alive when the process ends. Before "GPU vertices without u and
  v" below it couldn't make the pipelines of shapes, which the Cybersim gen2 application found
  as the first to draw with it on D3D12, and worked around to draw its pages within 4 of 255 of
  SoftBackend.
- **Metal** (a Mac, x86_64, Debug, d9508fe6 and e5d6c4ae): 266 tests, 10 differ, none fail. The
  same ten by name. Readback and Rectangles differed by far more than anywhere else (max 170 and
  251), as uploads of rectangles were sheared, until the rows of uploads were made tight on Metal
  (see above). Since then they differ by max 28 as everywhere else, and no other line changed.
- **Vulkan on Windows** (the same Arc B580, e5d6c4ae): 13 differ, nine of them tests of blending
  that are OK with D3D12 on the same build and with Vulkan on Linux, see KNOWN_ISSUES.md.

### GPU vertices without u and v (2026-11-25)

A vertex of GpuBackend is a position, a color offset and an extras offset, 16 bytes. It had u and
v too, 24 bytes, which only edgemaps read. Decided with Tord 2026-11-25 ("Yes, remove it all"),
after SdlGpuBackend couldn't make the pipelines of shapes on D3D12: `vs_shape.hlsl` declared the
u and v it didn't read, D3D12 takes no pipeline whose layout lacks an input the vertex shader
declares, and shapes are given three inputs. DX12Backend offered all four to every shader, and for
the others the unused input was gone from what DXC and SPIRV-Cross made, so only DXIL showed it.

- **The column and the distance down it are worked out by `vs_segments.hlsl`,** from the
  position, as `vs_blit.hlsl` gets the place in its source: they are the offset from the top left
  corner run through the flip, the same for every patch of a draw. An edgemap draw has three
  extras entries for it where it had two: the two of a blit, and the offsets of its colors with
  the tile size, which had an entry each with half of it unused.
- **What it gives:** every quad is 96 bytes where it was 144, to write and to upload, at 16 bytes
  more for each edgemap drawn. `_addQuad()` takes no u and v, `_nbVertexAttributes()` is 2 for
  plain fills and 3 for the rest, and no vertex shader declares an input another kind lacks.
- **The values are the same:** whole pixels and a half, which a float holds exactly on either
  side. gfxdevicetester gives the same lines as before, the worst pixel aside, with DX12Backend
  and GlBackend on Windows (Arc B580, Release) and with VulkanBackend, SdlGpuBackend and GlBackend
  on Linux (Intel UHD 770 and llvmpipe, Debug), the validation layer of Vulkan silent. On a Mac
  (x86_64, Debug, e5d6c4ae) MetalBackend and SdlGpuBackend with Metal give the same lines as at
  d9508fe6.
- **Compiled in two places:** the shaders of DX12Backend on Windows, which has FXC, and the rest
  on Linux, which has DXC with SPIR-V and SPIRV-Cross (e5d6c4ae). Only segmentsVS changed, and
  shapeVS where the unused input had stayed: in the bytecode of FXC and in the DXIL.
- **Rule for the shaders,** in `hlsl/README.md`: a vertex shader declares only the inputs it
  reads.

### Drawing into a frame of the application's (2026-11-26)

An application with graphics of its own, such as a 3D view, wants its widgets drawn straight onto
its frame in the window, not into a texture that is then copied or blended there. Cybersim, which
renders with SDL_GPU, had to keep a frame texture and copy it to the window every frame, as
SdlGpuBackend couldn't draw into a texture of a swap chain. Decided with Tord 2026-11-26. The
application renders first and then has its root panel rendered with everything dirty, as nothing
of a frame is kept. What each backend has for it:

- **SdlGpuBackend: `setCommandBuffer()`.** A texture of a swap chain is only valid for the
  command buffer it was acquired with, and is presented when that one is submitted, so our draws
  have to go into the command buffer of the application. It is set before a render and forgotten
  by `endRender()`, as `autopresent()` of MetalBackend and the semaphores of VulkanBackend are.
- **Only the render pass of a session on the default canvas goes there** ("uploads kept apart",
  Tord). Its uploads, and everything of sessions on surfaces, are still in command buffers of
  ours, submitted when the session ends. So all that surfaces hold is on its way to the GPU when
  a session has ended, and pixels can be read back at any time. With everything in the
  application's command buffer, a read-back before it was submitted would have got pixels from
  before the frame, and could have put an older upload on top of a newer one. It costs a command
  buffer of ours per frame, about 0.1 ms on Intel UHD 770. What is left for the application to
  know: what it changes of a surface after the render and before it submits is what the window
  gets, a frame early, and we push uniform data to slots 0-3 of its command buffer.
- **Mip levels are made before the render pass,** for all that a session blits from, in every
  session. The pass was ended and begun again for each before. A session has one canvas and
  reads what it draws from when it ends, so nothing changes in between.
- **MetalBackend: `setMetalDevice()` takes the command queue** of the application. Command
  buffers only run in the order they were committed when they are on the same queue, and we had
  one of our own.
- **GlBackend: the default canvas is the framebuffer bound for drawing at `beginRender()`,** not
  always that of the window, for an application that renders its frame into a framebuffer of its
  own.
- **DX12Backend: `setDefaultCanvas()` takes the resting state** of the buffer, PRESENT unless
  given, as VulkanBackend takes a resting layout. With RENDER_TARGET an application that renders
  into the buffer first saves the two transitions.
- **VulkanBackend needed nothing:** it takes an image of the swap chain as default canvas, and
  has `commandBuffer()` and the semaphores.
- **`wappsdl3gpu` with `WAPP_GPU_DIRECT=1`** draws straight into the swap chain this way, with a
  clear where an application has its graphics, to have it run and tested.

On Windows (Arc B580, Release): gfxdevicetester gives the same lines as before with DX12Backend
(13 differ of 266), GlBackend (2) and SdlGpuBackend with D3D12 (10), and unittester passes with
SdlGpuBackend. With Vulkan the same 13 differ, by amounts that vary from run to run, see
KNOWN_ISSUES.md. With `WAPP_GPU_DIRECT=1` widgetbench, editera and helloworld show the same
window as without it, pixel for pixel as PrintWindow gives it, with D3D12 and with Vulkan, and
the debug layer of D3D12 says nothing while drawing. What the application has rendered stays
where the widgets don't draw: with the clear made magenta and only the left half of the window
redrawn each frame, the right half was magenta, with both drivers. GlBackend with a framebuffer
of the application's as default canvas showed the same window as before in widgetbench and
helloworld. The last two were tried with changes to `wappsdl3gpu` and `wappsdl3gl` that weren't
kept.

On Linux (7a50178a, Debug): all of `linux-wappsdl3gl`, `linux-wappsdl3vk` and
`linux-wappsdl3gpu` builds with no fix, unittester passes with each, and gfxdevicetester gives
the same lines as before: VulkanBackend and SdlGpuBackend 4 that differ of 266 (Intel UHD 770),
GlBackend 3 (llvmpipe). With `WAPP_GPU_DIRECT=1` widgetbench shows the same window as without
it, pixel for pixel, on lavapipe under Xvfb, which is the device there that can present, with
the validation layer of Vulkan silent. With GlBackend it shows the same window as at b3de9d77.

On a Mac (7a50178a, x86_64, Debug): `macos-wappcocoametal`, `macos-wappsdl3metal` and
`macos-wappsdl3gpu` build with no fix, but for the two bundle steps in KNOWN_ISSUES.md, and so
do gfxdevicetester and unittester of `macos-wappsdl3gl`. unittester passes with each.
gfxdevicetester gives the same lines as before: MetalBackend 13 that differ of 266 with both
frameworks, SdlGpuBackend with Metal 10. GlBackend has 16, at b3de9d77 too, the same lines but
for three tests that vary from run to run there, see KNOWN_ISSUES.md. With `WAPP_GPU_DIRECT=1`
widgetbench and editera show the same window as without it, pixel for pixel, also after the
window was resized, with the validation of Metal turned on and saying nothing. With a queue of
the application's given to `setMetalDevice()`, in a change to `cocoawindow_metal.mm` that wasn't
kept, `metalCommandQueue()` returned it, gfxdevicetester gave the same lines and the two
applications the same windows.

workbench was compared too, on Windows and Linux, which says nothing: it isn't built on WonderApp
and draws with SoftBackend.

Cybersim, the first application with graphics of its own (859d64aa, Windows, D3D12, Arc B580):
each frame has one command buffer, with the 3D view in a render pass with four samples resolved
into the texture of the swap chain (B8G8R8A8_UNORM_SRGB), then `setDefaultCanvas()`,
`setCommandBuffer()` and the root panel rendered with everything dirty, and the 3D shows where no
widget draws. Its frame texture and the copy to the window are gone. 13 pages and views drawn the
same way into a texture of its own are pixel for pixel what they were before. A second window,
of the debugger, with an SdlGpuBackend of its own on the same device, is drawn between the
acquire and the submit of the first, with fonts and skins on surfaces from the first backend's
factory. The debug mode of SDL_GPU said nothing. Not tried there: Vulkan, and a window that
changes size between the event and the acquire.

Not run: DX12Backend with RENDER_TARGET as resting state, direct mode on a display of an Intel
GPU on Linux, and an application that commits command buffers of its own to the queue it gives
MetalBackend. So of the backends, only SdlGpuBackend has drawn on top of an application's own
graphics.

### `Color` is the 12-bit color, the named colors with it (2026-11-26)

`HiColor` is renamed `Color`, decided with Tord 2026-11-26. `Color` used to be a typedef of
`Color8`, so this was done in two steps, to make code that says `Color` fail to compile instead of
silently getting the other class: breaking-changes removed the typedef, so code updating to it has
to write `HiColor` or `Color8`, and v4 then renamed `HiColor`. No `HiColor` alias is left.

- **The named colors of the web palette are in `Color`,** with 12-bit channels,
  `round(value / 255 * 4096)` as `scripts/colordef.rb` computes, the same values a conversion from
  `Color8` gives. `Color8` has none any more. They are constant-initialized, so unlike a conversion
  from `Color8` they can be used before `Base::init()` (see KNOWN_ISSUES). `LemonCiffon` is
  spelled `LemonChiffon`.
- **`WgColor` keeps its own,** as 8-bit `WgColor` constants under the old names, `LemonCiffon`
  too. It is a class derived from `Color8` instead of a typedef, so that legacy code with
  `WgColor::Black` still compiles.
- **Internal names that are about the 12-bit format keep "HiColor",** such as the kernels of
  SoftBackend that move pixels to and from 12-bit buffers (`m_pStraightMoveToHiColorKernels`,
  `bHiColorBlits`).
- **ReferenceBackend's own color in doubles is `LinearColor`,** as `Color` inside it would hide
  `wax::Color`.

### How WonderApp's windows get to the screen (2026-11-26)

All thirteen frameworks were read for steps they don't need between Wax and the screen. A window
of WonderApp is redrawn where it has changed only, which takes something to draw into that
keeps what it had. What a swap chain gives back decides how each framework does it:

- **wappwin32dx12 and wappsdl3dx12** draw the dirty rects straight into the back buffer and give
  them to `Present1()`: a flip-sequential swap chain keeps its buffers, and DXGI brings them up
  to date.
- **wappsdl3sw, wappsdl2sw and wappwin32sw** draw into the pixels of the window itself, and
  **wappsdl2gl** into the front buffer of a window with one buffer.
- **wappsdl3vk, the three with Metal, wappsdl3gl and wappsdl3gpu** draw into a canvas of their
  own and copy it to the window. **wappcocoasw** does the same in plain memory, copying what
  changed.

Decided with Tord 2026-11-26, for the canvases:

- **Vulkan keeps its canvas, and copies only what has changed.** An image of a swap chain keeps
  its content while it is presented, by the specification of `vkQueuePresentKHR`, and we are
  told which image we get. Drawing straight into the images would have saved the canvas, but
  each change would have been drawn once for every image ("so we don't have to redraw same
  widgets three times", Tord). So each image has a list of what has changed of the canvas since
  it was last copied to, and that is copied. An image that has never been copied to, or whose
  list has grown past 64 rects, gets all of it, taken from UNDEFINED, the others from
  PRESENT_SRC.
- **wappsdl3metal and wappsdl2metal copy with Replace.** They copy all of the canvas to a
  drawable for every change, with a Wax session that blits it. It did so with the blend mode a
  session starts with, onto a drawable whose content isn't loaded, so it read pixels that
  weren't there where the canvas wasn't opaque. A plain copy with a blit encoder was written in
  its place and dropped (Tord): it needs `framebufferOnly` turned off for the layer, which
  CAMetalLayer.h recommends against for most applications and Apple's page says is "at a cost
  to performance". They still copy everything, as nothing from Apple says that the texture of a
  drawable still has what was presented in it when it comes back.
- **Only documented ways** (Tord): nothing is built on how it happens to work on the machines we
  test on.
- **wappcocoametal draws into buffers of its own,** so that one framework on a Mac sends no more
  than what has changed (Tord: "Yes, build it"). The view has a plain CALayer, and no
  CAMetalLayer. Its contents is one of up to three IOSurfaces, each with a Metal texture on it
  and a list of what has changed since it was last drawn into. A frame takes a buffer that
  nobody reads, copies what it has missed from the one being shown, has Wax draw the dirty rects
  on top as the default canvas, waits for the GPU and gives the buffer to the layer. There is no
  canvas besides the buffers, a change is drawn once, and no more than the change is copied.
  What it stands on is in the headers of the macOS SDK (15.4, read on a Mac): CALayer.h names an
  IOSurfaceRef as what the contents of a layer typically is, MTLDevice makes a texture on one,
  and IOSurfaceRef.h has the use count and `IOSurfaceIsInUse()` for knowing when a surface in a
  pool can be taken again.
- **Two things about it are not in the headers,** and Tord took it with them. That Core Animation
  counts a surface as in use while a layer shows it: the header says CoreVideo "and other APIs"
  do. Were that wrong, a part being redrawn could show half done. And when what Metal has
  rendered can be seen by whoever shows the surface: a completed command buffer is the one point
  where the GPU is known to be done, so the window waits for it, which holds the main thread for
  as long as the GPU takes with the frame. Nothing holds it back to the rate of the display
  either, as `nextDrawable` does.
- **wappsdl3gl has a canvas without alpha,** XRGB_8, which is GL_SRGB8. Copied to the window it
  leaves alpha at 1, so the pass over the whole window that made it opaque after each copy is
  gone. Asking for a window without alpha was tried first and isn't the way: the Arc B580 gave a
  window with 10 bits for each color and 2 of alpha for it.
- **wappsdl3gpu is as it was.** SDL_GPU doesn't tell the textures of a swap chain apart either,
  so it is a canvas and a copy, or all widgets drawn for every change, which
  `WAPP_GPU_DIRECT=1` does and an application with few widgets on graphics of its own wants.

With wappsdl3gl on Windows (Arc B580, Release) widgetbench, helloworld and editera show the same
windows as before, pixel for pixel, gfxdevicetester gives the same lines and unittester passes.

On Linux (a7cd6fd0, Debug): `linux-wappsdl3vk` and `linux-wappsdl3gl` build with no fix,
unittester passes and gfxdevicetester gives the same lines as before, VulkanBackend 4 that differ
of 266 and GlBackend 3. With wappsdl3vk on lavapipe under Xvfb, where the swap chain has three
images, and the validation layer on and silent: widgetbench with clicks one at a time, clicks
faster than a frame, and more of both after a resize, gave 24 pictures that are each the same as
with wappsdl3vk of v4 and with wappsdl3gl, in three runs. editera with its blinking caret gave
90 pictures that are each one of two states, 15 pixels apart, the same ones as before. So no
picture had anything old in it. With wappsdl3gl the same pictures are as before, and llvmpipe
renders into GL_SRGB8.

- **The swap chain of wappsdl3vk is not clipped,** from the review of that run. A clipped swap
  chain, which it was, may leave the pixels of an image undefined where another window covered
  it when it was presented. Copying all of the canvas for every change hid that, and copying
  only what has changed would not. With `clipped` off an image owns all of its pixels, by the
  specification, and we do nothing in the images that clipping would have saved. With it
  (ba62f004) wappsdl3vk builds and gives the same pictures on Linux, the validation layer
  silent. A window covered by another while it is clicked, and uncovered again, shows what it
  should, but that says nothing of `clipped`: it does so with `clipped` on too, as lavapipe's
  images own their pixels either way, and as uncovering a window under X without a compositor
  sends an expose event, which has the whole window drawn again.

On a Mac (a874f953, x86_64, Debug, a display at scale 1), against wappcocoametal of v4:
`macos-wappcocoametal` builds with no fix, unittester passes and gfxdevicetester gives the same
lines, 13 that differ of 266, with the validation of Metal on and silent, also for widgetbench
and editera. Their windows are the same as before pixel for pixel: idle, at seven sizes, and
after a live resize by dragging a corner inwards, during which every picture had the content
laid out for its size. Clicking in widgetbench and the blinking caret of editera gave pictures
that are each one of the states v4 gives, never a mix, so nothing old was shown.

- **Core Animation does count a surface it shows as in use,** on that Mac, which is the reading
  the window stands on: `IOSurfaceIsInUse()` was true for the surface the layer showed, and for
  the one shown until then right after the layer got another, in every frame logged, and free
  again by the next frame. A Metal texture of ours on a surface doesn't make it in use. No
  frame had to wait for a buffer, in 134 logged.
- **Three buffers get made,** as the one shown before is still in use when the next frame comes
  soon after. That is what a CAMetalLayer has of drawables at most, and the canvas is saved.
- **The wait for the GPU** was 0.23 ms on average for a caret blink or a click, 0.79 ms at
  most, and 0.54 ms on average for a frame of a live resize.
- **A live resize makes new buffers for every step,** 54 in one drag. It looked the same as
  before; what making them costs was not timed.
- **Checked in the headers there:** `kIOSurfaceColorSpace` takes what
  `CGColorSpaceCopyPropertyList()` gives, as the window has it. Nothing says which storage mode
  a texture on an IOSurface should have, nor that copying with a blit encoder needs a usage, and
  the validation of Metal accepts them as they are.

Merged into v4, with the rename of HiColor to Color and with Replace in the two SDL Metal
windows (116593a2):

- **On Linux** `linux-wappsdl3vk`, `linux-wappsdl3gl` and `linux-wappsdl3gpu` build with no fix,
  unittester passes with each and gfxdevicetester gives the same lines as before, VulkanBackend
  4 that differ of 266, SdlGpuBackend 4 and GlBackend 3, the validation layer silent. With
  wappsdl3vk the 24 pictures of widgetbench are the same as before, and those of editera are
  each one of the same two states.
- **On the Mac** `macos-wappcocoametal`, `macos-wappsdl3metal` and `macos-wappsdl3gpu` build
  with no fix, unittester passes with each and gfxdevicetester gives the same lines as before,
  13 that differ of 266 with both Metal windows and 10 with SDL GPU on Metal, the validation
  of Metal silent.
- **Replace shows no difference in wappsdl3metal,** against the commit before it: of 62 pictures
  of widgetbench and editera, idle, clicked, resized and with the caret blinking, 61 are the
  same pixel for pixel, and the last is from the middle of a drag at a size the other run has
  no picture of, and is right. The canvas is opaque wherever these windows draw, so there was
  nothing for the blending to get wrong in them.
- **wappcocoametal is as it was before the merge:** 57 of 62 pictures are the same, one differs
  by the caret, and four are from the middle of a drag at sizes the other run has none of.
- **wappsdl2metal compiles and links** on the Mac, with both Replace lines. It has no preset
  there, `-G Xcode -DWAPPLIB=wappsdl2metal` configures it. It was not run.

Not run: wappsdl2metal, wappcocoametal on a Retina display or with a window dragged larger, and
wappsdl3vk on a display, or with a driver that leaves out what is covered.

Also seen, and not changed: the main loops wait a fixed time each turn, 10 ms with SDL3, which
keeps a window under 100 frames a second, 1 ms with Win32, and up to 10 ms for an event with
Cocoa, so all three wake many times a second with nothing to do.
