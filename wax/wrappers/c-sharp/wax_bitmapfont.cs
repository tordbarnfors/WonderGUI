using System.Runtime.InteropServices;

namespace Wax;

public class BitmapFont : Font
{
    //____ Constructor ________________________________________________________
    // IMPORTANT!!! glyphSpec needs to be zero-terminated!!!

    public BitmapFont(Surface surface, in char[] glyphSpec, params Font[] backupFonts)
    {
        IntPtr[] handles = Array.ConvertAll(backupFonts, font => font.CHandle());
        _obj = wax_createBitmapFont(surface.CHandle(), glyphSpec, handles, handles.Length);
    }

    //____ DLL functions ______________________________________________________

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    protected static extern IntPtr wax_createBitmapFont( IntPtr surface, in char[] pGlyphSpec, IntPtr[] pBackupFonts, int nbBackupFonts );
/*
    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr wax_getBitmapFontSurface( IntPtr bitmapFont );
*/
}