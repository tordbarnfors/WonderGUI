// Warped rastermaps. writeOutput() and premul() come from output.hlsl, tintColor() and
// evalTintBlock() from tint.hlsl and the warp functions from warp.hlsl, which are put
// in front of this file.
//
// Extras of the warp are as for other warps, see warp.hlsl, but the third one, which
// has the flip of the rastermap as a transform: what the Warpmap has positions in is
// the rastermap as flipped, and the first entry has the size of that.
//
// The part of the pixel that is inside the source along the rows of the rastermap, from
// its first row to its last, is worked out as for an edgemap. What that part has of
// each color is worked out in the rastermap, around the position at the center of the
// pixel: the bands the pixel reaches, each by how much of the pixel is at its height,
// and in each band its edges, with what is between two of them belonging to the color
// right of the first. The left and the right side of the rastermap are edges too, with
// nothing outside them, so an edge that is on one of them is not smoothed twice. Where
// the Warpmap has a period along the rows, the copies next to the nearest one are gone
// through as well. Bands are stacked from the top of their row, see Rastermap. Edges
// are read from the positions GpuRastermap keeps beside its strips.
//
// An edge is measured over the strip of the pixel that is at the height of its band,
// not over all of the pixel: a band can be a small part of a row with an edge that goes
// far along it, as at the top of a circle. Where the strip is all of the pixel that is
// warpHalfPlane() as it is. Where it is not, four lines are taken across the strip,
// evenly, each going along the pixel where y in the rastermap is the same. What a
// line has of the pixel, see stripChord(), is right of the edge from where the edge
// crosses it, which is exact, and the lines are added up by their lengths. Measured
// against areas counted out, for pixels turned and scaled any way: within 4% of the
// pixel, 1% for most. Taking the edge as going over all of the pixel is exact for an
// edge that goes straight on and up to 47% off for thin bands.


StructuredBuffer<float4> edgemap : register(t3);


// A color is flat or a tint placed in the rectangle of the rastermap, see
// ps_rastermap.hlsl.

float4 rastermapColor(uint color, uint flatColorsOfs, uint tintTableOfs, float2 mpos)
{
    float4 col;

    int blockOfs = int(edgemap[tintTableOfs + color].x);

    [branch]
    if (blockOfs < 0)
        col = edgemap[flatColorsOfs + color];
    else
        col = evalTintBlock(edgemap, uint(max(blockOfs, 0)), mpos);

    return col;
}


// The pixel, a square from -0.5 to 0.5 each way, along the line that is t across it the
// way of across (a unit vector): where the middle of what the line has of the pixel is
// along it, and how long that is.

float2 stripChord(float t, float2 across)
{
    float lo = -1000.0f;
    float hi = 1000.0f;

    if (abs(across.y) > 1.0f / 4096.0f)
    {
        float a = (t * across.x - 0.5f) / across.y;
        float b = (t * across.x + 0.5f) / across.y;

        lo = max(lo, min(a, b));
        hi = min(hi, max(a, b));
    }

    if (abs(across.x) > 1.0f / 4096.0f)
    {
        float a = (-0.5f - t * across.y) / across.x;
        float b = (0.5f - t * across.y) / across.x;

        lo = max(lo, min(a, b));
        hi = min(hi, max(a, b));
    }

    return float2(0.5f * (lo + hi), max(hi - lo, 0.0f));
}


// The strip of the pixel at the height of a band: whether it is all of the pixel, and
// otherwise the four lines across it, see above.

struct Strip
{
    bool    bAllOfPixel;
    float2  across;         // Across the pixel, the way y of the rastermap grows...
    float2  along;          // ...and along it.
    float   lineAt[4];
    float2  chords[4];
    float   chordSum;
};


// Part of the strip that is right of a line: atCenter is how far right of it the center
// of the pixel is, g how that changes along x and y of the canvas.

float stripRightOf(Strip strip, float atCenter, float2 g)
{
    float part;

    // Most lines are not in the pixel at all.

    float outside = 0.5f * (abs(g.x) + abs(g.y));

    [branch]
    if (abs(atCenter) >= outside)
        part = atCenter > 0.0f ? 1.0f : 0.0f;
    else if (strip.bAllOfPixel)
        part = warpHalfPlane(atCenter, g);
    else
    {
        // Along a line, how far right changes evenly, so what is right is a part of the
        // line from one end.

        float perAcross = dot(g, strip.across);
        float perAlong = dot(g, strip.along);

        float sum = 0.0f;

        [unroll]
        for (int k = 0; k < 4; k++)
        {
            float atMiddle = atCenter + perAcross * strip.lineAt[k] + perAlong * strip.chords[k].x;
            float overLine = max(abs(perAlong) * strip.chords[k].y, 1.0f / 1048576.0f);

            sum += saturate(0.5f + atMiddle / overLine) * strip.chords[k].y;
        }

        part = strip.chordSum > 0.0f ? sum / strip.chordSum : 0.0f;
    }

    return part;
}


PS_OUTPUT main(PS_INPUT input)
{
    float2 dx, dy;
    float2 s = warpPosition(input.warpOfs, input.uvw, dx, dy);

    float4 e0 = extras[input.warpOfs];
    float4 e1 = extras[input.warpOfs + 1];
    float4 flip = extras[input.warpOfs + 2];

    float2 size = e0.xy;
    float2 period = e1.zw;
    float2 gx = float2(dx.x, dy.x);
    float2 gy = float2(dx.y, dy.y);

    uint maxEdges = uint(e0.z);
    bool bSimple = e0.w != 0.0f;                // Layout::Simple, see below.

    // The position in the nearest copy, and from there into the rastermap itself: this
    // far along its x and y from the corner the flip has it begin at.

    float2 sc = warpNearestCopy(s, size, period);

    bool bUpright = flip.x != 0.0f;             // x of the source is along the rows of the rastermap.

    float2 mapSize = bUpright ? size : size.yx;
    float2 mapPeriod = bUpright ? period : period.yx;

    float2 corner = float2((flip.x < 0.0f || flip.z < 0.0f) ? mapSize.x : 0.0f,
                           (flip.y < 0.0f || flip.w < 0.0f) ? mapSize.y : 0.0f);

    float2 m = corner + float2(sc.x * flip.x + sc.y * flip.z, sc.x * flip.y + sc.y * flip.w);

    float2 gmx = gx * flip.x + gy * flip.z;
    float2 gmy = gx * flip.y + gy * flip.w;

    // How much of the pixel is inside the source from its first row to its last.

    float inside = (bUpright ? warpAxisCoverage(s.y, gy, size.y, period.y) : warpAxisCoverage(s.x, gx, size.x, period.x)) * saturate(input.coverage);

    float4 header = edgemap[0];

    uint colorIndexOfs = uint(header.x);
    uint flatColorsOfs = uint(header.y);
    uint tintTableOfs = uint(header.z);
    uint positionsDelta = uint(header.w);

    float2 mcolor = clamp(m, float2(0.0f, 0.0f), mapSize - 1.0f / 256.0f);      // Where Tints are taken.

    float4 tint = premul(input.color * tintColor(input.position.xy));

    float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float colored = 0.0f;
    float reached = 0.0f;

    [branch]
    if (inside > 0.0f)
    {
        float my = clamp(m.y, 0.0f, mapSize.y - 1.0f / 256.0f);

        // The row of the center and those next to it, if the pixel reaches them.

        float ext = 0.5f * (abs(gmy.x) + abs(gmy.y));

        int rowBeg = max(max(int(floor(my - ext)), int(floor(my)) - 1), 0);
        int rowEnd = min(min(int(floor(my + ext)), int(floor(my)) + 1), int(mapSize.y) - 1);

        // A rastermap with Layout::Simple has one band in each row, and each of its edges
        // goes on where it ended in the row above. So the row of the center is taken to be
        // all the pixel has, with its edges going on as they are: as an edgemap is drawn.

        if (bSimple)
        {
            rowBeg = clamp(int(floor(my)), 0, int(mapSize.y) - 1);
            rowEnd = rowBeg;
        }

        // Across the pixel the way y of the rastermap grows, a step of 1 being this far in
        // y, and along it the way y stays the same. The pixel reaches half of reach each way.

        Strip strip;

        float gyLength = max(length(gmy), 1.0f / 65536.0f);
        float reach;

        strip.across = gmy / gyLength;
        strip.along = float2(-strip.across.y, strip.across.x);
        reach = abs(strip.across.x) + abs(strip.across.y);

        // Copies of the rastermap next to the nearest one along its rows, where there are
        // any and the pixel reaches them.

        float extAlong = 0.5f * (abs(gmx.x) + abs(gmx.y));

        int copyBeg = (mapPeriod.x > 0.0f && m.x - extAlong < mapSize.x - mapPeriod.x) ? -1 : 0;
        int copyEnd = (mapPeriod.x > 0.0f && m.x + extAlong > mapPeriod.x) ? 1 : 0;

        [loop]
        for (int row = rowBeg; row <= rowEnd; row++)
        {
            float rowTop = float(row);

            // What the pixel has of the row, which what it has of its bands is taken of.

            reached += bSimple ? 1.0f : warpHalfPlane(my - rowTop, gmy) - warpHalfPlane(my - rowTop - 1.0f, gmy);

            float4 rowEntry = edgemap[1u + uint(row)];

            uint bandOfs = uint(rowEntry.x);
            uint nBands = uint(rowEntry.y);

            float bandTop = rowTop;

            [loop]
            for (uint b = 0u; b < nBands; b++)
            {
                float4 band = edgemap[bandOfs + b];

                uint stripOfs = uint(band.x);
                uint nEdges = min(uint(band.y), maxEdges);
                float height = band.z;
                uint colorsAt = uint(band.w);

                float atHeight = bSimple ? 1.0f : warpHalfPlane(my - bandTop, gmy) - warpHalfPlane(my - bandTop - height, gmy);

                [branch]
                if (atHeight > 0.0f && nEdges > 0u)
                {
                    // The strip of the pixel at the height of the band: from where to where
                    // across the pixel, and the lines across it.

                    float stripBeg = max((bandTop - my) / gyLength, -0.5f * reach);
                    float stripEnd = min((bandTop + height - my) / gyLength, 0.5f * reach);
                    float stripWidth = max(stripEnd - stripBeg, 0.0f);

                    strip.bAllOfPixel = bSimple || stripWidth >= reach * 0.999f;
                    strip.chordSum = 0.0f;

                    [unroll]
                    for (int k = 0; k < 4; k++)
                    {
                        strip.lineAt[k] = 0.0f;
                        strip.chords[k] = float2(0.0f, 0.0f);
                    }

                    [branch]
                    if (!strip.bAllOfPixel)
                    {
                        [unroll]
                        for (int k = 0; k < 4; k++)
                        {
                            strip.lineAt[k] = stripBeg + (float(k) + 0.5f) * 0.25f * stripWidth;
                            strip.chords[k] = stripChord(strip.lineAt[k], strip.across);
                            strip.chordSum += strip.chords[k].y;
                        }
                    }

                    [loop]
                    for (int copy = copyBeg; copy <= copyEnd; copy++)
                    {
                        float mx = m.x - float(copy) * mapPeriod.x;

                        // From the left side of the rastermap, which nothing is left of, to
                        // its right side, which nothing is right of.

                        float right = stripRightOf(strip, mx, gmx);

                        // The edges are in order, so once nothing of the strip is right of one,
                        // nothing is right of those after it.

                        [loop]
                        for (uint i = 0u; i <= nEdges && right > 0.0f; i++)
                        {
                            float next;

                            [branch]
                            if (i < nEdges)
                            {
                                // Where the edge is at the top and at the bottom of its band, and
                                // so how far right of it the center is, on the line it is part of.

                                float2 tb = edgemap[stripOfs + positionsDelta + i].xy;
                                float slope = (tb.y - tb.x) / height;

                                next = min(right, stripRightOf(strip, mx - tb.x - slope * (my - bandTop), gmx - slope * gmy));
                            }
                            else
                                next = min(right, stripRightOf(strip, mx - mapSize.x, gmx));

                            // What is between this edge and the one before it has the color
                            // right of that one, looked up only where there is any of it.

                            float part = (right - next) * atHeight;

                            [branch]
                            if (i > 0u && part > 0.0f)
                            {
                                uint at = colorsAt + i - 1u;
                                uint color = uint(edgemap[colorIndexOfs + (at >> 2u)][at & 3u]);

                                [branch]
                                if (color != 0u)
                                {
                                    acc += premul(rastermapColor(color, flatColorsOfs, tintTableOfs, mcolor)) * part;
                                    colored += part;
                                }
                            }

                            right = next;
                        }
                    }
                }

                bandTop += height;
            }
        }
    }

    // What the pixel has of the rows looked at is all of it that is inside the source.

    float scale = reached > 0.0f ? inside / reached : 0.0f;

    float covered = colored * scale;

    if (covered < 1.0f / 256.0f)
        discard;

    return writeOutput(acc * tint * scale, covered);
}
