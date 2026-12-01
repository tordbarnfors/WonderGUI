// The constants (CanvasInfo, PixelInfo, WarpInfo) come from constants.hlsl. Here:
//
//   edgemapEdges: The most edges to draw of a band, see Rastermap::setRenderEdges().

// writeOutput() and premul() come from output.hlsl, the tint, tintColor() and the
// colors buffer from tint.hlsl, which are put in front of this file.

// The buffer of the rastermap, see GpuRastermap, where the buffer of an edgemap goes.

StructuredBuffer<float4> edgemap : register(t3);


// As segmentsVS gives it, which is the vertex shader here too. A row of the
// rastermap is what a column of an edgemap is to it.

struct PS_INPUT
{
    float4 position : SV_POSITION;
    float4 color : COLOR;
    float2 texUV : TEXCOORD0;                          // Row in x, distance along the row in y.
    nointerpolation uint2 segColorsOfs : TEXCOORD1;    // Not used.
    nointerpolation float2 tileSize : TEXCOORD2;       // Size of a tiled rastermap in rows and pixels, zero when not tiled.
};


// Position in the rastermap of a pixel of a tiled rastermap, which may be outside
// of it, wrapped into it. uv.y is half a pixel back, so it is whole at pixel centers.

float2 wrapUV(float2 uv, float2 tileSize)
{
    if (tileSize.x > 0.0f)
    {
        float2 cell = float2(floor(uv.x), floor(uv.y + 0.5f));
        uv += cell - tileSize * floor(cell / tileSize) - cell;
    }

    return uv;
}


// A color is flat or a tint placed in the rectangle of the rastermap. The tint
// table has the offset of the tint block of each color, -1 for a flat one. That one
// is kept from being read as an offset for the same reason as in tintColor().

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


PS_OUTPUT main(PS_INPUT input)
{
    // The bands of the row of the pixel, one at a time, and along each its edges
    // from the left. An edge says where it begins and how steeply it runs, which is
    // enough to tell how much of the pixel is right of it. What is between an edge
    // and the next belongs to the color right of the first, by the height of the
    // band. What is left of the first edge has no color, nor has what the bands
    // leave of the row. The colors are added up premultiplied, weighted by their
    // parts, with how much of the pixel they cover together.

    float2 texUV = wrapUV(input.texUV, input.tileSize);

    uint row = uint(texUV.x);

    // Where the pixel begins along the row. It is whole, as texUV.y is half a pixel back,
    // but for what interpolating it between the corners of the patch has done to it, which
    // is enough to get a pixel taken for the one next to it where an edge ends between them.

    float x = floor(texUV.y + 0.5f);

    // Pixel center in the rastermap, which is where the tints of colors are placed.

    float2 mpos = float2(x + 0.5f, floor(texUV.x) + 0.5f);

    float4 header = edgemap[0];

    uint colorIndexOfs = uint(header.x);
    uint flatColorsOfs = uint(header.y);
    uint tintTableOfs = uint(header.z);

    float4 rowEntry = edgemap[1u + row];

    uint bandOfs = uint(rowEntry.x);
    uint nBands = uint(rowEntry.y);

    float4 acc = float4(0.0f, 0.0f, 0.0f, 0.0f);
    float covered = 0.0f;

    [loop]
    for (uint b = 0u; b < nBands; b++)
    {
        float4 band = edgemap[bandOfs + b];

        uint stripOfs = uint(band.x);
        uint nEdges = min(uint(band.y), edgemapEdges);
        float weight = band.z;
        uint colorsAt = uint(band.w);

        float factor = 1.0f;
        uint visited = 0u;

        // The edges are in order from the left: once one has all of the pixel left of it,
        // those after it have nothing.

        [loop]
        for (uint i = 0u; i < nEdges && factor > 0.0f; i++)
        {
            float4 edge = edgemap[stripOfs + i];

            float p = (x - edge.r) * edge.g;

            float adder = edge.g / 2.0f;

            // The pixel the edge begins in, and the one it ends in. An edge that ends just
            // where a pixel does ends in the next one, with nothing of it there: the sum
            // below is 1 for the pixel before, give or take what floats do.

            if (p < 0.0f)
                adder = edge.b;
            else if (p + edge.g > 1.00001f)
                adder = edge.a;

            // The lists are in order, but an edge is never left of the one before it.

            float factor2 = min(clamp(p + adder, 0.0f, 1.0f), factor);

            // What is between this edge and the one before it has the color right of that
            // one, which is only looked up where there is any of it in the pixel.

            float part = (factor - factor2) * weight;

            [branch]
            if (i > 0u && part > 0.0f)
            {
                uint at = colorsAt + i - 1u;
                uint color = uint(edgemap[colorIndexOfs + (at >> 2u)][at & 3u]);

                [branch]
                if (color != 0u)
                {
                    acc += premul(rastermapColor(color, flatColorsOfs, tintTableOfs, mpos)) * part;
                    covered += part;
                }
            }

            factor = factor2;
            visited = i + 1u;
        }

        // What is right of the last edge gone through.

        float rest = factor * weight;

        [branch]
        if (visited > 0u && rest > 0.0f)
        {
            uint at = colorsAt + visited - 1u;
            uint color = uint(edgemap[colorIndexOfs + (at >> 2u)][at & 3u]);

            [branch]
            if (color != 0u)
            {
                acc += premul(rastermapColor(color, flatColorsOfs, tintTableOfs, mpos)) * rest;
                covered += rest;
            }
        }
    }

    return writeOutput(acc * premul(input.color * tintColor(input.position.xy)), covered);
}
