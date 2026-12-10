using System.Runtime.InteropServices;

namespace Wax;


public class SysFont : Font
{
    //____ Constructor ________________________________________________________
 
    public SysFont(SurfaceFactory factory, params Font[] backupFonts)
    {
        IntPtr[] handles = Array.ConvertAll(backupFonts, font => font.CHandle());
        _obj = wax_createSysFont(factory.CHandle(), handles, handles.Length);
    }

    //____ DLL functions ______________________________________________________

    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr wax_createSysFont( IntPtr surfaceFactory, IntPtr[] pBackupFonts, int nbBackupFonts );
/*
    [DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
    public static extern IntPtr wax_getBitmapFontSurface( IntPtr bitmapFont );
*/
}