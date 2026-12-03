using System.Runtime.InteropServices;

namespace Wax;


public class FreeTypeFont : Font
{

	//____ RenderMode _________________________________________________________
	public enum RenderMode
	{
		Monochrome,
		CrispEdges,
		BestShapes
	}

	//____ Blueprint __________________________________________________________
	public struct Blueprint
	{
		public Blueprint() { }

		public Font? BackupFont;
		public Blob? Blob;
		public BitmapCache? Cache;
		public int FaceIndex = 0;
		public int NamedInstance = 0;
		public RenderMode RenderMode = RenderMode.BestShapes;
		public bool StemDarkening = true;
		public int XDPI = 72;
		public int YDPI = 72;
		public FontVariation[]? Variations;
	}

	//____ Constructor ________________________________________________________
	public FreeTypeFont(in Blueprint bp)
	{
		wax_freeTypeFontBP cbp;

		cbp.backupFont = bp.BackupFont == null ? 0 : bp.BackupFont.CHandle();
		cbp.blob = bp.Blob == null ? 0 : bp.Blob.CHandle();
		cbp.cache = bp.Cache == null ? 0 : bp.Cache.CHandle();
		cbp.faceIndex = bp.FaceIndex;

		cbp.renderMode = bp.RenderMode;
		cbp.stemDarkening = bp.StemDarkening ? 1 : 0;
		cbp.xDPI = bp.XDPI;
		cbp.yDPI = bp.YDPI;
		cbp.namedInstance = bp.NamedInstance;

		GCHandle variations = default;
		if (bp.Variations != null)
		{
			variations = GCHandle.Alloc(bp.Variations, GCHandleType.Pinned);
			cbp.nbVariations = bp.Variations.Length;
			cbp.pVariations = variations.AddrOfPinnedObject();
		}

		_obj = wax_createFreeTypeFont(cbp);

		if (variations.IsAllocated)
			variations.Free();
	}


	[StructLayout(LayoutKind.Sequential)]
	struct wax_freeTypeFontBP
	{
		public IntPtr backupFont;
		public IntPtr blob;
		public IntPtr cache;
		public int faceIndex;
		public RenderMode renderMode;
		public int stemDarkening;
		public int xDPI;
		public int yDPI;
		public int namedInstance;
		public int nbVariations;
		public IntPtr pVariations;
	} 

    //____ DLL functions ______________________________________________________

	[DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
	private static extern IntPtr wax_createFreeTypeFont( wax_freeTypeFontBP blueprint );

	[DllImport(NativeLib, CallingConvention = CallingConvention.Cdecl)]
	private static extern IntPtr wax_getFreeTypeFontBitmapCache( IntPtr font );

}