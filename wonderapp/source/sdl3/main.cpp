/*=========================================================================

                             >>> WonderGUI <<<

  This file is part of Tord Bärnfors' WonderGUI UI Toolkit and copyright
  Tord Bärnfors, Sweden [mail: first name AT barnfors DOT c_o_m].

                                -----------

  The WonderGUI UI Toolkit is free software; you can redistribute
  this file and/or modify it under the terms of the GNU General Public
  License as published by the Free Software Foundation; either
  version 2 of the License, or (at your option) any later version.

                                -----------

  The WonderGUI UI Toolkit is also available for use in commercial
  closed source projects under a separate license. Interested parties
  should contact Bärnfors Technology AB [www.barnfors.com] for details.

=========================================================================*/
#include <wonderapp.h>
#include <wondergui.h>
#include <wg_debugger.h>
#include <wax_freetypefont.h>
#include <wax_unicodetext.h>
#include <widgetkits/wg_oldskool.h>
#include <wappimageloader.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#ifdef WIN32
#	define NOMINMAX
#	include <Windows.h>
#	include <libloaderapi.h>
#elif __APPLE__
#	include <dlfcn.h>
#	include <unistd.h>
#else
#	include <dlfcn.h>
#endif


#include <fstream>
#include <iostream>
#include <mutex>
#include <atomic>

#include "sdlwindow.h"
#include "tinyfiledialogs.h"

using namespace wg;
using namespace wax;
using namespace wapp;

//____ MyAppAPI ________________________________________________________

class MyAppAPI : public wapp::API
{
public:

	std::vector<std::string> programArguments() const override;

	int64_t			time() override
	{
		return SDL_GetPerformanceCounter() * 1000000 / SDL_GetPerformanceFrequency();
	}

	Blob_p 			loadBlob(const std::string& path, bool bNullTerminate = false) override;
	Surface_p 		loadSurface(const std::string& path, SurfaceFactory* pFactory = nullptr, const Surface::Blueprint& bp = Surface::Blueprint() ) override;

	bool			initDefaultWidgetKit() override;

	bool			notifyPopup(const std::string& title, const std::string& message, wapp::IconType iconType) override;

	wapp::DialogButton	messageBox(	const std::string& title, const std::string& message, wapp::DialogType dialogType,
										wapp::IconType iconType, wapp::DialogButton defaultButton = wapp::DialogButton::Undefined) override;

	std::string		inputBox( const std::string& title, const std::string& message, const std::string& defaultInput) override;

	std::string		saveFileDialog(	const std::string& title, const std::string& defaultPath, const std::string& defaultFile,
									const std::vector<std::string>& filterPatterns,
									const std::string& singleFilterDescription) override;

	std::string		openFileDialog( const std::string& title, const std::string& defaultPath, const std::string& defaultFile,
									const std::vector<std::string>& filterPatterns,
									const std::string& singleFilterDescription) override;

	std::vector<std::string> openMultiFileDialog(	const std::string& title, const std::string& defaultPath, const std::string& defaultFile,
													const std::vector<std::string>& filterPatterns,
													const std::string& singleFilterDescription) override;

	std::string		selectFolderDialog(const std::string& title, const std::string& defaultPath) override;

	wapp::LibId		openLibrary(const std::string& path) override;
	void*			loadSymbol(wapp::LibId lib, const std::string& symbol) override;
	bool			closeLibrary(wapp::LibId lib) override;

	std::string		resourceDirectory() override;

	wapp::WindowAPI::Result _createWindow( wapp::Window * pAPI, wg::Placement origin, wg::Coord pos, wg::Size size, const std::string& title, bool resizable, bool open) override;

protected:

};

//____ MyHostBridge ___________________________________________________________

class MyHostBridge : public HostBridge
{
public:
	bool		hidePointer() override;
	bool		showPointer() override;

	bool		setPointerStyle( PointerStyle style ) override;

	bool		lockHidePointer() override;
	bool		unlockShowPointer() override;

	std::string	getClipboardText() override;
	bool		setClipboardText(const std::string& text) override;

	bool		requestFocus(uintptr_t windowRef) override;
	bool		yieldFocus(uintptr_t windowRef) override;

	bool		setTextInputArea(uintptr_t windowRef, const Rect& area, pts caretX) override;
};


//______________________________________________________________________________

bool		init_system();
void		exit_system();

bool		process_system_events(WonderApp* pApp);

bool		init_wondergui();
void		exit_wondergui();

bool		backend_specific_init();
void		backend_specific_exit();
void		backend_specific_update();

bool		init_debugger(MyAppAPI * pAPI);
void		exit_debugger();

SDLWindow * create_backend_specific_window(wapp::Window* pUserWindow, wg::Placement origin, wg::Coord pos, wg::Size size, const std::string& title, bool resizable, bool open);


MouseButton translateSDLMouseButton(Uint8 button);

Surface_p generateWindowSurface(SDL_Window* pWindow, int widht, int height);


float				g_scale;

MyHostBridge *		g_pHostBridge = nullptr;

wg::DebugFrontend_p	g_pDebugFrontend;
wg::DebugBackend_p	g_pDebugBackend;

wapp::Window_p		g_pDebugWindow;

std::vector<SDLWindow*>	g_windows;

int			g_argc = 0;
char**		g_argv = nullptr;


static const char * iconNames[4] = { "info", "warning", "error", "question" };
static const char * dialogNames[4] = { "ok", "okcancel", "yesno", "yesnocancel" };


std::mutex g_winResizeEventMutex;
std::atomic<bool> g_bMainLoopHoldsResizeMutex = false;		// Set while the main loop updates, see eventWatcher().

SDL_Window*	g_pFocusedWindow = nullptr;

CoordF		g_lockedPointerPos;			// In window coordinates.
CoordF		g_relModeVirtualPos;		// In window coordinates.

SDL_Cursor * g_mousePointers[PointerStyle_size];



//____ main() _________________________________________________________________

int main(int argc, char *argv[] )
{
#ifdef __APPLE__
	sleep(1);
#endif

	g_argc = argc;
	g_argv = argv;

	g_scale = 1.f;

	if (!init_system() )
		return -1;

	if (!init_wondergui() )
		return -1;

	if( !backend_specific_init() )
		return -1;


	// Create app and visitor, make any app-specific initialization

	auto pApp = WonderApp::create();
	auto pAPI = new MyAppAPI();

	// Setup debugger

	init_debugger(pAPI);

	// Initialize the app

	// No events are processed until init() returns. A window shown before then
	// doesn't become key when macOS activates us, so it gets no mouse motion and
	// the first click only activates it. So we keep the windows hidden until init()
	// is done, then show them and raise the first app window to give it focus.

	SDLWindow::s_bHoldShow = true;

	bool bContinue = pApp->init( pAPI );

	SDLWindow::s_bHoldShow = false;

	bool bRaised = false;
	for (auto& pWin : g_windows)
	{
		if (!pWin)
			continue;

		pWin->showIfHeld();

		if (!bRaised && pWin->userWindow() != g_pDebugWindow && !(SDL_GetWindowFlags(pWin->SDLWindowPtr()) & SDL_WINDOW_HIDDEN))
		{
			SDL_RaiseWindow(pWin->SDLWindowPtr());
			bRaised = true;
		}
	}

	// Main loop

	while (bContinue)
	{
		// Handle system events

		bContinue = process_system_events(pApp);

		if (bContinue)
		{
			// Don't collide with eventWatcher.

			const std::lock_guard<std::mutex> lock(g_winResizeEventMutex);
			g_bMainLoopHoldsResizeMutex = true;

			// Uppdate the app

			bContinue = pApp->update();

			// Dispatch messages

			wg::Base::msgRouter()->dispatch();

			// Periodic update

			wg::Base::update(SDL_GetPerformanceCounter() * 1000000 / SDL_GetPerformanceFrequency());

			// Remove any windows pointers for erased windows.

			g_windows.erase(std::remove_if(g_windows.begin(), g_windows.end(), [](SDLWindow* p){ if( p->SDLWindowPtr() == nullptr ) { delete p; return true; } return false; }), g_windows.end());


			// Let the backend check its state, such as recovering from a lost device,
			// before we render.

			backend_specific_update();

			// Render. We do this outside the app since we might want to
			// handle updated rectangles in a system specific way.

			for (auto& pWin : g_windows )
			{
				pWin->render();
			}

			// Sleep for a while

			SDL_Delay(10);

			g_bMainLoopHoldsResizeMutex = false;
		}
	}

	// Exit the app

	pApp->exit();

	//

	pApp = nullptr;

	wg::Base::setErrorHandler(nullptr);		//TODO: WAPP-framework should have its own error-handler.

	g_windows.clear();

	delete pAPI;

	exit_debugger();
	backend_specific_exit();
	exit_wondergui();
	exit_system();
	return 0;
}


//____ init_wondergui() _______________________________________________________

bool init_wondergui()
{
	g_pHostBridge = new MyHostBridge();

	wg::Base::init(g_pHostBridge);
	wax::Unicode::setRules( wax::unicodeTextRules() );		// Bidi, graphemes and line breaks by the rules of Unicode.

	wg::Base::setErrorHandler([](Error& e)
	{
		std::cerr << "ERROR:" << e.message << std::endl;
	});

	InputHandler_p pInput = wg::Base::inputHandler();

	pInput->mapKey(SDLK_LEFT, Key::Left);
	pInput->mapKey(SDLK_RIGHT, Key::Right);
	pInput->mapKey(SDLK_UP, Key::Up);
	pInput->mapKey(SDLK_DOWN, Key::Down);
	pInput->mapKey(SDLK_BACKSPACE, Key::Backspace);
	pInput->mapKey(SDLK_DELETE, Key::Delete);
	pInput->mapKey(SDLK_END, Key::End);
	pInput->mapKey(SDLK_ESCAPE, Key::Escape);
	pInput->mapKey(SDLK_HOME, Key::Home);
	pInput->mapKey(SDLK_PAGEDOWN, Key::PageDown);
	pInput->mapKey(SDLK_PAGEUP, Key::PageUp);
	pInput->mapKey(SDLK_RETURN, Key::Return);
	pInput->mapKey(SDLK_SPACE, Key::Space);
	pInput->mapKey(SDLK_TAB, Key::Tab);
	pInput->mapKey(SDLK_F1, Key::F1);
	pInput->mapKey(SDLK_F2, Key::F2);
	pInput->mapKey(SDLK_F3, Key::F3);
	pInput->mapKey(SDLK_F4, Key::F4);
	pInput->mapKey(SDLK_F5, Key::F5);
	pInput->mapKey(SDLK_F6, Key::F6);
	pInput->mapKey(SDLK_F7, Key::F7);
	pInput->mapKey(SDLK_F8, Key::F8);
	pInput->mapKey(SDLK_F9, Key::F9);
	pInput->mapKey(SDLK_F10, Key::F10);
	pInput->mapKey(SDLK_F11, Key::F11);
	pInput->mapKey(SDLK_F12, Key::F12);


	pInput->mapKey(SDLK_LSHIFT, Key::Shift);
	pInput->mapKey(SDLK_RSHIFT, Key::Shift);

	pInput->mapKey(SDLK_LALT, Key::Alt);
	pInput->mapKey(SDLK_RALT, Key::Alt);

#ifdef __APPLE__
	pInput->mapKey(SDLK_LCTRL, Key::MacControl);
	pInput->mapKey(SDLK_RCTRL, Key::MacControl);

	pInput->mapKey(SDLK_LGUI, Key::Command);
	pInput->mapKey(SDLK_RGUI, Key::Command);
#else
	pInput->mapKey(SDLK_LCTRL, Key::StdControl);
	pInput->mapKey(SDLK_RCTRL, Key::StdControl);

	pInput->mapKey(SDLK_LGUI, Key::OSKey);
	pInput->mapKey(SDLK_RGUI, Key::OSKey);

#endif

	pInput->mapKey(SDLK_KP_ENTER, Key::Return);


	pInput->mapCommand(SDLK_X, ModKeys::Command, EditCmd::Cut);
	pInput->mapCommand(SDLK_C, ModKeys::Command, EditCmd::Copy);
	pInput->mapCommand(SDLK_V, ModKeys::Command, EditCmd::Paste);

	pInput->mapCommand(SDLK_A, ModKeys::Command, EditCmd::SelectAll);

	pInput->mapCommand(SDLK_Z, ModKeys::Command, EditCmd::Undo);
	pInput->mapCommand(SDLK_Z, ModKeys::CommandShift, EditCmd::Redo);

	pInput->mapCommand(SDLK_ESCAPE, ModKeys::None, EditCmd::Escape);

//	g_pRoot->setDebugMode(true);

	return true;
}

//____ exit_wondergui() _______________________________________________________

void exit_wondergui()
{
	wkit::exit();
	wg::Base::exit();
	delete g_pHostBridge;
	g_pHostBridge = nullptr;
}

//____ init_debugger() ________________________________________________________

bool init_debugger(MyAppAPI* pAPI)
{

	pAPI->initDefaultWidgetKit();

	g_pDebugBackend = DebugBackend::create();

	g_pDebugFrontend = WGCREATE(DebugFrontend, _.backend = g_pDebugBackend );

	wg::Base::msgRouter()->addRoute(MsgType::KeyPress, [pAPI](Msg * _pMsg) {

		KeyPressMsg * pMsg = static_cast<KeyPressMsg*>(_pMsg);

		if( pMsg->translatedKeyCode() == Key::F12 && (pMsg->modKeys() == ModKeys::MacCtrlAlt || pMsg->modKeys() == ModKeys::StdCtrlAlt) )
		{
			if( !g_pDebugWindow )
			{
				auto pFocusedWindow = g_pFocusedWindow;
				Size size = g_pDebugFrontend->size();		// In points, its spx size depends on the scale of the window it was last in.

				auto pWindow = wapp::Window::create(pAPI, { .debug = false, .size = size, .title = "Debugger"  });
				g_pDebugWindow = pWindow;

				pWindow->mainCapsule()->slot = g_pDebugFrontend;
				g_pDebugFrontend->activate();
			}
			else
			{
				g_pDebugWindow = nullptr;
				g_pDebugFrontend->deactivate();
			}
		}

	});

	return true;
}

//____ exitDebugger() _________________________________________________________

void exit_debugger()
{
	g_pDebugWindow = nullptr;
	g_pDebugFrontend = nullptr;
	g_pDebugBackend = nullptr;
}

//____ eventWatcher() _________________________________________________________

bool SDLCALL eventWatcher(void * pNull, SDL_Event* pEvent)
{
	//WARNING! This function could potentially run in another thread!

	// SDL calls us while a window is being resized, before the event reaches
	// the queue, so we can render the new size right away instead of after
	// the user lets go.

	if (pEvent->type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED)
	{
		// SDL also calls us synchronously from window calls the app makes while the
		// main loop holds the mutex, such as SDL_SetWindowSize(). Locking would then
		// deadlock. The event is queued as well and handled by process_system_events(),
		// so it is safe to skip here.

		if (g_bMainLoopHoldsResizeMutex)
			return true;

		const std::lock_guard<std::mutex> lock(g_winResizeEventMutex);

		for( int i = 0 ; i < g_windows.size() ; i++ )
		{
			if( g_windows[i] && g_windows[i]->SDLWindowId() == pEvent->window.windowID )
			{
				SDLWindow * pWindow = g_windows[i];

                pWindow->onWindowSizeUpdated();
				pWindow->render();
				break;
			}
		}
	}
	return true;
}

//____ init_system() _______________________________________________________

bool init_system()
{
	for( int i = 0 ; i < PointerStyle_size ; i++ )
		g_mousePointers[i] = NULL;


	// Text being composed in an input method (Chinese, Japanese...) comes as
	// SDL_EVENT_TEXT_EDITING and is shown in the text, the input method shows its candidates.

	SDL_SetHint(SDL_HINT_IME_IMPLEMENTED_UI, "composition");

	// initialize SDL video
	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		printf("Unable to init SDL: %s\n", SDL_GetError());
		return false;
	}

	SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");

	SDL_AddEventWatch(eventWatcher, nullptr);

	// make sure SDL cleans up before exit
	atexit(SDL_Quit);

	return true;
}

//____ exit_system() __________________________________________________________

void exit_system()
{
//	SDL_DelEventWatch(eventWatcher, nullptr);

	for( int i = 0 ; i < PointerStyle_size ; i++ )
	{
		if( g_mousePointers[i] != NULL )
			SDL_DestroyCursor(g_mousePointers[i]);
	}
}

//____ update_window_rects() __________________________________________________
/*
void update_window_rects(const Rect* pRects, int nRects)
{
	if (nRects == 0)
		return;

	std::vector<SDL_Rect>	rects;

	for (int i = 0; i < nRects; i++)
	{
		SDL_Rect r = { (int) pRects[i].x, (int) pRects[i].y, (int) pRects[i].w, (int) pRects[i].h };
		rects.push_back(r);
	}

	SDL_UpdateWindowSurfaceRects(g_pSDLWindow, &rects.front(), nRects);
}
*/


//____ process_system_events() ________________________________________________

bool process_system_events(WonderApp * pApp)
{
/*
	SDL_Event e;
	while (SDL_PollEvent(&e)) {

		switch (e.type)
		{
		case SDL_QUIT:
			return false;
		default:
			break;
		}
	}
*/

	// Process all the SDL events in a loop

	InputHandler_p pInput = wg::Base::inputHandler();

	SDL_Event e;
	while (SDL_PollEvent(&e)) {

		// Window events, mouse motion and keys all carry the window ID in the
		// same place.

		SDLWindow* pWindow = nullptr;

		for (auto& pWin : g_windows)
		{
			if (pWin && e.window.windowID == pWin->SDLWindowId())
			{
				pWindow = pWin;
				break;
			}
		}

		switch (e.type)
		{
		case SDL_EVENT_MOUSE_MOTION:
		{
			if (pWindow == nullptr)
				break;

			RootPanel* pRootPanel = pWindow->rootPanel();

			if (g_pFocusedWindow && SDL_GetWindowRelativeMouseMode(g_pFocusedWindow))
			{
				g_relModeVirtualPos.x += e.motion.xrel;
				g_relModeVirtualPos.y += e.motion.yrel;

				pInput->setPointer(pRootPanel, pWindow->windowCoordToPoints(g_relModeVirtualPos.x, g_relModeVirtualPos.y));
			}
			else
				pInput->setPointer(pRootPanel, pWindow->windowCoordToPoints(e.motion.x, e.motion.y));

			break;
		}

		case SDL_EVENT_MOUSE_BUTTON_DOWN:
			pInput->setButton(translateSDLMouseButton(e.button.button), true);
			break;

		case SDL_EVENT_MOUSE_BUTTON_UP:
			pInput->setButton(translateSDLMouseButton(e.button.button), false);
			break;

		case SDL_EVENT_MOUSE_WHEEL:
		{
			bool bInvertScroll = false;
			Coord distance(e.wheel.x, e.wheel.y);
			if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED)
			{
				bInvertScroll = true;
				distance *= -1;
			}

			if (e.wheel.y != 0)
				pInput->setWheelRoll(1, distance.y, bInvertScroll);

			if (e.wheel.x != 0)
				pInput->setWheelRoll(2, distance.x, bInvertScroll);
			break;
		}

		case SDL_EVENT_KEY_DOWN:
			pInput->setKey(e.key.key, true);
			break;

		case SDL_EVENT_KEY_UP:
			pInput->setKey(e.key.key, false);
			break;

		case SDL_EVENT_TEXT_INPUT:
			pInput->putText(e.text.text);
			break;

		case SDL_EVENT_TEXT_EDITING:
		{
			// SDL gives the cursor and selection in characters, WonderGUI in bytes.

			std::string_view text = e.edit.text ? e.edit.text : "";

			int cursor = e.edit.start < 0 ? int(text.size()) : Utf8::offsetOfCodepoint(text, e.edit.start);
			int selectionEnd = e.edit.length <= 0 ? cursor : Utf8::offsetOfCodepoint(text, std::max(0,e.edit.start) + e.edit.length);

			pInput->putComposition(text, cursor, selectionEnd - cursor);
			break;
		}

		case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
		case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
		{
			if (pWindow)
				pWindow->onWindowSizeUpdated();
			break;
		}

		// On Wayland the decorations SDL draws for us only change when the window commits
		// a frame, so a configure that changes nothing else still needs one. Until then the
		// border of a resizable window catches all pointer input.

		case SDL_EVENT_WINDOW_EXPOSED:
		{
			if (pWindow)
				pWindow->onExposed();
			break;
		}

		case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
		{
			if (pWindow == nullptr)
				break;

			bool bClose = pWindow->userWindow()->onClose();
			if( bClose )
			{
				if( pWindow->userWindow() == g_pDebugWindow )
				{
					g_pDebugWindow = nullptr;
					g_pDebugFrontend->deactivate();
				}
				else
					pApp->closeWindow(pWindow->userWindow());
			}
			break;
		}

		case SDL_EVENT_WINDOW_FOCUS_GAINED:
		{
			if (pWindow == nullptr)
				break;

			g_pFocusedWindow = pWindow->SDLWindowPtr();
			wg::Base::inputHandler()->setFocusedWindow(pWindow->rootPanel());
			break;
		}

		case SDL_EVENT_WINDOW_FOCUS_LOST:
		{
			g_pFocusedWindow = nullptr;
			wg::Base::inputHandler()->setFocusedWindow(nullptr);
			break;
		}

		default:
			break;
		}
	}

	return true;
}

//____ translateSDLMouseButton() __________________________________________________
//
// Translate SDL mouse button enums to WonderGUI equivalents.
//
MouseButton translateSDLMouseButton(Uint8 button)
{
	switch (button)
	{
	default:
	case SDL_BUTTON_LEFT:
		return MouseButton::Left;
	case SDL_BUTTON_MIDDLE:
		return MouseButton::Middle;
	case SDL_BUTTON_RIGHT:
		return MouseButton::Right;
	case SDL_BUTTON_X1:
		return MouseButton::X1;
	case SDL_BUTTON_X2:
		return MouseButton::X2;
	}
}

//____ programArguments() _________________________________________________

std::vector<std::string> MyAppAPI::programArguments() const
{
	std::vector<std::string>	args;

	for (int i = 1; i < g_argc; i++)
		args.push_back(g_argv[i]);

	return args;
}

//____ loadBlob() _________________________________________________________

Blob_p MyAppAPI::loadBlob(const std::string& path, bool bNullTerminate)
{
	FILE* fp;

#ifdef WIN32
	errno_t err = fopen_s(&fp, path.c_str(), "rb");
#else
	fp = fopen(path.c_str(), "rb");
#endif
	if (!fp)
		return 0;

	fseek(fp, 0, SEEK_END);
	int size = (int)ftell(fp);
	fseek(fp, 0, SEEK_SET);

	Blob_p pBlob = Blob::create(size, bNullTerminate);

	int nRead = (int)fread(pBlob->data(), 1, size, fp);
	fclose(fp);

	if (nRead < size)
		return 0;

	return pBlob;
}

//____ loadSurface() ______________________________________________________

Surface_p MyAppAPI::loadSurface(const std::string& path, SurfaceFactory* pFactory, const Surface::Blueprint& _bp)
{
	return wappLoadSurface(path, pFactory, _bp);
}

//____ initDefaultWidgetKit() ____________________________________________________

bool MyAppAPI::initDefaultWidgetKit()
{
	if( !wkit::isInitialized() )
	{
		auto path = resourceDirectory();

		auto load = [&](std::string path, const std::vector<Font_p>& backupFonts = {}, int faceIndex = 0)
			{
				return FreeTypeFont::create(WAXBP(FreeTypeFont, _.backupFonts = backupFonts, _.blob = loadBlob(path), _.faceIndex = faceIndex));
			};

		auto pEmoji = load( path + "AppleColorEmoji_subset.otf");
		auto pHebrew = load( path + "NotoSansHebrew-Regular.ttf");
		auto pArabic = load( path + "NotoNaskhArabic-Regular.ttf");

		std::vector<Font_p> backupFonts = { pArabic, pHebrew, pEmoji };

		auto pFontNormal = load(path + "NotoSans-Regular.ttf", backupFonts);
		auto pFontBold = load( path + "NotoSans-Bold.ttf", backupFonts);
		auto pFontItalic = load( path + "NotoSans-Italic.ttf", backupFonts);
		auto pFontMono = load(path + "DroidSansMono.ttf", backupFonts);

		if (!wkit::init(pFontNormal, pFontBold, pFontItalic, pFontMono))
		{
			wg::Base::throwError(ErrorLevel::Error, ErrorCode::FailedPrerequisite, "Failed to init default widget kit", nullptr, nullptr, __func__, __FILE__, __LINE__);
			return false;
		}
	}

	return true;
}



//____ notifyPopup() __________________________________________________________

bool MyAppAPI::notifyPopup(const std::string& title, const std::string& message, wapp::IconType iconType)
{
	if( iconType == wapp::IconType::Question )
		return false;

	tinyfd_notifyPopup( title.c_str(), message.c_str(), iconNames[int(iconType)]);
	return true;
}

//____ messageBox() ___________________________________________________________

wapp::DialogButton	MyAppAPI::messageBox(	const std::string& title, const std::string& message,
											wapp::DialogType dialogType, wapp::IconType iconType,
											wapp::DialogButton defaultButton)
{
	int defaultButtonInt = 0;

	switch( dialogType )
	{
		case::wapp::DialogType::Ok:
		{
			if( defaultButton != wapp::DialogButton::Ok && defaultButton != wapp::DialogButton::Undefined )
				goto wrongDefaultButton;

			defaultButtonInt = 1;
			break;
		}

		case::wapp::DialogType::OkCancel:
		{
			if (defaultButton == wapp::DialogButton::Ok)
				defaultButtonInt = 1;
			else if (defaultButton != wapp::DialogButton::Cancel && defaultButton != wapp::DialogButton::Undefined)
				goto wrongDefaultButton;
			break;
		}

		case::wapp::DialogType::YesNo:
		{
			if (defaultButton == wapp::DialogButton::Yes)
				defaultButtonInt = 1;
			else if (defaultButton != wapp::DialogButton::No && defaultButton != wapp::DialogButton::Undefined)
				goto wrongDefaultButton;
			break;
		}

		case::wapp::DialogType::YesNoCancel:
		{
			if (defaultButton == wapp::DialogButton::Yes)
				defaultButtonInt = 1;
			else if (defaultButton == wapp::DialogButton::No)
				defaultButtonInt = 2;
			else if( defaultButton != wapp::DialogButton::Cancel && defaultButton != wapp::DialogButton::Undefined )
				goto wrongDefaultButton;
			break;
		}
	}

	{
		int retval = tinyfd_messageBox( title.c_str(), message.c_str(), dialogNames[int(dialogType)], iconNames[int(iconType)], defaultButtonInt);
		wapp::DialogButton selectedButton;

		switch( dialogType )
		{
			case::wapp::DialogType::Ok:
			{
				selectedButton = wapp::DialogButton::Ok;
				break;
			}

			case::wapp::DialogType::OkCancel:
			{
				selectedButton = retval == 1 ? wapp::DialogButton::Ok : wapp::DialogButton::Cancel;
				break;
			}

			case::wapp::DialogType::YesNo:
			{
				selectedButton = retval == 1 ? wapp::DialogButton::Yes : wapp::DialogButton::No;
				break;
			}

			default:
			case::wapp::DialogType::YesNoCancel:
			{
				if( retval == 0 )
					selectedButton = wapp::DialogButton::No;
				else if( retval == 1 )
					selectedButton = wapp::DialogButton::Yes;
				else
					selectedButton = wapp::DialogButton::Cancel;
				break;
			}
		}

		return selectedButton;
	}


wrongDefaultButton:

	wg::Base::throwError(ErrorLevel::Error, ErrorCode::InvalidParam, "Default button isn't a button of specified dialog type", nullptr, nullptr, __func__, __FILE__, __LINE__);

	return wapp::DialogButton::Undefined;

}

//____ inputBox() _____________________________________________________________

std::string MyAppAPI::inputBox(const std::string& title, const std::string& message, const std::string& defaultInput)
{
	return tinyfd_inputBox( title.c_str(), message.c_str(), defaultInput.c_str() );
}

//____ saveFileDialog() _______________________________________________________

std::string MyAppAPI::saveFileDialog(	const std::string& title, const std::string& defaultPath, const std::string& defaultFile,
										const std::vector<std::string>& filterPatterns,
										const std::string& singleFilterDescription)
{
	const char* pPatternPointers[64];
	const char** pPatterns = filterPatterns.empty() ? NULL : pPatternPointers;

	for (int i = 0; i < filterPatterns.size(); i++)
		pPatternPointers[i] = filterPatterns[i].c_str();

	std::string defaultPathAndFile = defaultPath;
	if (!defaultFile.empty())
	{
		if (!defaultPathAndFile.empty() && defaultPathAndFile.back() != '/' && defaultPathAndFile.back() != '\\')
			defaultPathAndFile += '/';
		defaultPathAndFile += defaultFile;
	}

	auto pResult = tinyfd_saveFileDialog( title.c_str(), defaultPathAndFile.c_str(), int(filterPatterns.size()), pPatterns, singleFilterDescription.c_str() );

	if(pResult == NULL)
		return std::string();
	else
		return std::string(pResult);
}

//____ openFileDialog() _______________________________________________________

std::string MyAppAPI::openFileDialog(	const std::string& title, const std::string& defaultPath, const std::string& defaultFile,
										const std::vector<std::string>& filterPatterns,
										const std::string& singleFilterDescription)
{
	std::string defaultPathAndFile = defaultPath;
	if (!defaultFile.empty())
	{
		if (!defaultPathAndFile.empty() && defaultPathAndFile.back() != '/' && defaultPathAndFile.back() != '\\')
			defaultPathAndFile += '/';
		defaultPathAndFile += defaultFile;
	}

	const char* pPatternPointers[64];
	const char** pPatterns = filterPatterns.empty() ? NULL : pPatternPointers;

	for (int i = 0; i < filterPatterns.size(); i++)
		pPatternPointers[i] = filterPatterns[i].c_str();

	auto pResult = tinyfd_openFileDialog( title.c_str(), defaultPathAndFile.c_str(), int(filterPatterns.size()), pPatterns, singleFilterDescription.c_str(), false);

	if (pResult == NULL)
		return std::string();
	else
		return std::string(pResult);
}

//____ openMultiFileDialog() _______________________________________________________

std::vector<std::string> MyAppAPI::openMultiFileDialog(	const std::string& title,
														const std::string& defaultPath, const std::string& defaultFile,
														const std::vector<std::string>& filterPatterns,
														const std::string& singleFilterDescription)
{
	std::string defaultPathAndFile = defaultPath;
	if (!defaultFile.empty())
	{
		if (!defaultPathAndFile.empty() && defaultPathAndFile.back() != '/' && defaultPathAndFile.back() != '\\')
			defaultPathAndFile += '/';
		defaultPathAndFile += defaultFile;
	}

	const char* pPatternPointers[64];
	const char** pPatterns = filterPatterns.empty() ? NULL : pPatternPointers;

	for (int i = 0; i < filterPatterns.size(); i++)
		pPatternPointers[i] = filterPatterns[i].c_str();

	auto pResult = tinyfd_openFileDialog(title.c_str(), defaultPathAndFile.c_str(), int(filterPatterns.size()), pPatterns, singleFilterDescription.c_str(), true);

	if (pResult == NULL)
		return std::vector<std::string>();
	else
	{
		std::vector<std::string> paths;

		char* pBeg = pResult;
		while (*pBeg != 0)
		{
			char* pEnd = pBeg;
			while (*pEnd != 0 && *pEnd != '|')
				pEnd++;

			paths.push_back(std::string(pBeg, pEnd - pBeg));

			pBeg = pEnd;
			if (*pBeg == '|')
				pBeg++;
		}

		return paths;
	}
}

//____ selectFolderDialog() ___________________________________________________

std::string MyAppAPI::selectFolderDialog(const std::string& title, const std::string& defaultPath)
{
	return tinyfd_selectFolderDialog( title.c_str(), defaultPath.c_str());

}

//____ createWindow() _________________________________________________________

WindowAPI::Result MyAppAPI::_createWindow( Window * pUserWindow, wg::Placement origin, wg::Coord pos, wg::Size size, const std::string& title, bool resizable, bool open)
{
	auto pSDLWindow = create_backend_specific_window(pUserWindow,origin,pos,size,title,resizable,open);

	g_windows.push_back(pSDLWindow);

	WindowAPI::Result result;

	result.pSysCalls = pSDLWindow;
	result.success = true;
	result.geo = {pos,size};
	result.root = pSDLWindow->rootPanel();
	result.debugger = g_pDebugFrontend;

	return result;
}

//____ openLibrary() __________________________________________________________

wapp::LibId MyAppAPI::openLibrary(const std::string& path)
{
#ifdef WIN32
	return (void*)LoadLibraryA(path.c_str());
#else														// Apple and Linux
#	ifdef __APPLE__
	std::string fullPath = "lib" + path + ".dylib";
#	else
	std::string fullPath = "lib" + path + ".so";
#	endif
	return dlopen(fullPath.c_str(), RTLD_LAZY | RTLD_LOCAL);
#endif
}

//____ loadSymbol() __________________________________________________________

void* MyAppAPI::loadSymbol(wapp::LibId lib, const std::string& symbol)
{
#ifdef WIN32
	return GetProcAddress((HMODULE)lib, symbol.c_str());
#else														// Apple and Linux
	return dlsym(lib, symbol.c_str());
#endif
}

//____ closeLibrary() _________________________________________________________

bool MyAppAPI::closeLibrary(wapp::LibId lib)
{
#ifdef WIN32
	return FreeLibrary((HMODULE)lib);
#else														// Apple and Linux
	return (dlclose(lib) == 0);
#endif
}

//____ resourceDirectory() ____________________________________________________

std::string MyAppAPI::resourceDirectory()
{
	return "resources/";
}

//____ hidePointer() __________________________________________________________

bool MyHostBridge::hidePointer()
{
	return SDL_HideCursor();
}

//____ showPointer() __________________________________________________________

bool MyHostBridge::showPointer()
{
	return SDL_ShowCursor();
}

//____ setPointerStyle() ______________________________________________________

bool MyHostBridge::setPointerStyle( PointerStyle style )
{

	if( g_mousePointers[(int)style] != NULL )
	{
		SDL_SetCursor(g_mousePointers[(int)style]);
		return true;
	}
	else
	{
		SDL_SystemCursor cursor;
		switch( style )
		{
			case PointerStyle::Arrow:
				cursor = SDL_SYSTEM_CURSOR_DEFAULT;
				break;

			case PointerStyle::Hourglass:
				cursor = SDL_SYSTEM_CURSOR_WAIT;
				break;

			case PointerStyle::Hand:
			case PointerStyle::OpenHand:
			case PointerStyle::ClosedHand:
				cursor = SDL_SYSTEM_CURSOR_POINTER;
				break;

			case PointerStyle::Crosshair:
				cursor = SDL_SYSTEM_CURSOR_CROSSHAIR;
				break;

			case PointerStyle::Ibeam:
				cursor = SDL_SYSTEM_CURSOR_TEXT;
				break;

			case PointerStyle::Stop:
				cursor = SDL_SYSTEM_CURSOR_NOT_ALLOWED;
				break;

			case PointerStyle::ResizeAll:
				cursor = SDL_SYSTEM_CURSOR_MOVE;
				break;

			case PointerStyle::ResizeNeSw:
				cursor = SDL_SYSTEM_CURSOR_NESW_RESIZE;
				break;

			case PointerStyle::ResizeNwSe:
				cursor = SDL_SYSTEM_CURSOR_NWSE_RESIZE;
				break;

			case PointerStyle::ResizeNS:
				cursor = SDL_SYSTEM_CURSOR_NS_RESIZE;
				break;

			case PointerStyle::ResizeWE:
				cursor = SDL_SYSTEM_CURSOR_EW_RESIZE;
				break;

			case PointerStyle::ResizeBeamNS:
				cursor = SDL_SYSTEM_CURSOR_NS_RESIZE;
				break;

			case PointerStyle::ResizeBeamWE:
				cursor = SDL_SYSTEM_CURSOR_EW_RESIZE;
				break;

			default:

				if( g_mousePointers[(int)PointerStyle::Arrow] == NULL )
					g_mousePointers[(int)PointerStyle::Arrow] = SDL_CreateSystemCursor(SDL_SYSTEM_CURSOR_DEFAULT);

				SDL_SetCursor(g_mousePointers[(int)PointerStyle::Arrow]);
				return false;
		}

		g_mousePointers[(int)style] = SDL_CreateSystemCursor(cursor);
		SDL_SetCursor(g_mousePointers[(int)style]);
		return true;

	}
}

//____ lockHidePointer() ______________________________________________________

bool MyHostBridge::lockHidePointer()
{
	if (!g_pFocusedWindow)
		return false;

	// Store mouse position so we can put it back when unlocked.

	SDL_GetMouseState(&g_lockedPointerPos.x, &g_lockedPointerPos.y);
	g_relModeVirtualPos = g_lockedPointerPos;

	return SDL_SetWindowRelativeMouseMode(g_pFocusedWindow, true);
}

//____ unlockShowPointer() ____________________________________________________

bool MyHostBridge::unlockShowPointer()
{
	if (!g_pFocusedWindow)
		return false;

	if (!SDL_SetWindowRelativeMouseMode(g_pFocusedWindow, false))
		return false;

	// Restore mouse position

	SDL_WarpMouseInWindow(g_pFocusedWindow, g_lockedPointerPos.x, g_lockedPointerPos.y);
	return true;
}


//____ getClipboardText() _____________________________________________________

std::string MyHostBridge::getClipboardText()
{
	char * pText = SDL_GetClipboardText();
	std::string text = pText;
	SDL_free(pText);
	return text;
}

//____ setClipboardText() _____________________________________________________

bool MyHostBridge::setClipboardText(const std::string& text )
{
	return SDL_SetClipboardText( text.c_str() );
}

//____ requestFocus() _________________________________________________________

bool MyHostBridge::setTextInputArea(uintptr_t windowRef, const Rect& area, pts caretX)
{
	auto pWindow = reinterpret_cast<SDLWindow*>(windowRef);
	if( !pWindow )
		return false;

	CoordF pos = pWindow->pointsToWindowCoord( area.pos() );
	CoordF size = pWindow->pointsToWindowCoord( Coord(area.w, area.h) );
	CoordF caret = pWindow->pointsToWindowCoord( Coord(caretX, 0) );

	SDL_Rect rect = { int(pos.x), int(pos.y), std::max(1, int(size.x)), std::max(1, int(size.y)) };
	return SDL_SetTextInputArea( pWindow->SDLWindowPtr(), &rect, int(caret.x) );
}

bool MyHostBridge::requestFocus(uintptr_t windowRef)
{
	auto pWindow = reinterpret_cast<SDLWindow*>(windowRef);

	if( pWindow )
	{
		auto pWin = pWindow->SDLWindowPtr();

		auto flags = SDL_GetWindowFlags(pWin);

		if( flags & SDL_WINDOW_HIDDEN )
		{
			SDL_ShowWindow(pWin);
//			printf( "Show window: %d\n", pWin);
		}
		if( flags & SDL_WINDOW_MINIMIZED )
		{
			SDL_RestoreWindow(pWin);
//			printf( "Restored window: %d\n", pWin);
		}
		SDL_RaiseWindow(pWin);
//		printf( "Raised window: %d\n", pWin);
		return true;
	}

	return false;
}

//____ yieldFocus() _________________________________________________________

bool MyHostBridge::yieldFocus(uintptr_t windowRef)
{
	return false;		// Window still has focus.
}
