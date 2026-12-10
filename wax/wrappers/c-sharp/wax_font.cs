using System.Runtime.InteropServices;

namespace Wax;

//____ FontMetrics ____________________________________________________________

[StructLayout(LayoutKind.Sequential)]
public struct FontMetrics
{
    public int      Ascend;
    public int      Descend;
    public int      LineGap;
    public int      MaxAdvance;
    public int      StrikethroughPos;
    public int      StrikethroughThickness;
    public int      UnderlinePos;
    public int      UnderlineThickness;
    public int      WhitespaceAdvance;
}

//____ FontVariation __________________________________________________________

[StructLayout(LayoutKind.Sequential)]
public struct FontVariation
{
    public uint     Axis;           // Four letters, the first in the most significant byte, like 'w' << 24 | 'g' << 16 | 'h' << 8 | 't'.
    public float    Value;
}

//____ Font ___________________________________________________________________

public class Font : Objekt
{

    public Font()
    {

    }

    //____ Metrics() __________________________________________________________

    public FontMetrics Metrics(int size)
    {
        FontMetrics metrics = new FontMetrics();
        wax_getFontMetrics(_obj, size, ref metrics);
        return metrics;
    }

    //____ LineMetrics() ______________________________________________________

    // With the largest ascend and descend of the font and its backup fonts.

    public FontMetrics LineMetrics(int size)
    {
        FontMetrics metrics = new FontMetrics();
        wax_getLineMetrics(_obj, size, ref metrics);
        return metrics;
    }

    //____ NominalGlyph() _____________________________________________________

    // The glyph the font or one of its backup fonts maps a character to, 0 if none.

    public uint NominalGlyph(uint character)
    {
        return wax_getNominalGlyph(_obj, character);
    }

    //____ Advance() __________________________________________________________

    public int Advance(uint glyph, int size)
    {
        return wax_getGlyphAdvance(_obj, glyph, size);
    }

    //____ Kerning() __________________________________________________________

    public int Kerning(uint left, uint right, int size)
    {
        return wax_getKerning(_obj, left, right, size);
    }

    //____ NbGlyphs() _________________________________________________________

    public int NbGlyphs()
    {
        return wax_nbGlyphs(_obj);
    }


    //____ DLL functions ______________________________________________________

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    private static extern void wax_getFontMetrics(IntPtr font, int size, ref FontMetrics metrics);

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    private static extern void wax_getLineMetrics(IntPtr font, int size, ref FontMetrics metrics);

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    private static extern uint wax_getNominalGlyph(IntPtr font, uint chr);

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    private static extern int wax_getGlyphAdvance(IntPtr font, uint glyph, int size);

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    private static extern int wax_getKerning(IntPtr font, uint left, uint right, int size);

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    private static extern int wax_nbGlyphs(IntPtr font);
}
