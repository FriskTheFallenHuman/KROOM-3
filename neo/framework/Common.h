/*
===========================================================================

Doom 3 BFG Edition GPL Source Code
Copyright (C) 1993-2012 id Software LLC, a ZeniMax Media company.
Copyright (C) 2014-2025 Robert Beckebans
Copyright (C) 2014-2016 Kot in Action Creative Artel

This file is part of the Doom 3 BFG Edition GPL Source Code ("Doom 3 BFG Edition Source Code").

Doom 3 BFG Edition Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 BFG Edition Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 BFG Edition Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 BFG Edition Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 BFG Edition Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#ifndef __COMMON_H__
#define __COMMON_H__

/*
==============================================================

  Common

==============================================================
*/

extern float com_engineHz_latched;
extern const int64 com_engineHz_numerator;
extern int64 com_engineHz_denominator;

class idGame;
class idEntity;
class idRenderWorld;
class idSoundWorld;
class idSession;
class idDemoFile;
class idUserInterface;
class idSaveLoadParms;
class idMatchParameters;

struct lobbyConnectInfo_t;

ID_INLINE void BeginProfileNamedEventColor( uint32 color, VERIFY_FORMAT_STRING const char* szName )
{
}
ID_INLINE void EndProfileNamedEvent()
{
}

ID_INLINE void BeginProfileNamedEvent( VERIFY_FORMAT_STRING const char* szName )
{
	BeginProfileNamedEventColor( ( uint32 ) 0xFF00FF00, szName );
}

class idScopedProfileEvent
{
public:
	idScopedProfileEvent( const char* name )
	{
		BeginProfileNamedEvent( name );
	}
	~idScopedProfileEvent()
	{
		EndProfileNamedEvent();
	}
};

#define SCOPED_PROFILE_EVENT( x ) idScopedProfileEvent scopedProfileEvent_##__LINE__( x )

ID_INLINE bool BeginTraceRecording( const char* szName )
{
	return false;
}

ID_INLINE bool EndTraceRecording()
{
	return false;
}

typedef enum
{
	EDITOR_NONE					= 0,
	EDITOR_RADIANT				= BIT( 1 ),
	EDITOR_GUI					= BIT( 2 ),
	EDITOR_DEBUGGER				= BIT( 3 ),
	EDITOR_SCRIPT				= BIT( 4 ),
	EDITOR_LIGHT				= BIT( 5 ),
	EDITOR_SOUND				= BIT( 6 ),
	EDITOR_DECL					= BIT( 7 ),
	EDITOR_AF					= BIT( 8 ),
	EDITOR_PARTICLE				= BIT( 9 ),
	EDITOR_PDA					= BIT( 10 ),
	EDITOR_AAS					= BIT( 11 ),
	EDITOR_MATERIAL				= BIT( 12 ),
} toolFlag_t;

#define STRTABLE_ID				"#str_"
#define STRTABLE_ID_LENGTH		5

extern idCVar		com_version;
extern idCVar		com_developer;
extern idCVar		com_allowConsole;
extern idCVar		com_speeds;
extern idCVar		com_showFPS;
extern idCVar		com_showMemoryUsage;
extern idCVar		com_updateLoadSize;
extern idCVar		com_productionMode;
extern idCVar		com_enableDebuggerServer;
extern idCVar		com_dbgClientAdr;
extern idCVar		com_dbgServerAdr;
extern idCVar		com_engineHz;
extern idCVar		com_hiResClock;

extern int			com_editors;			// current active editor(s)
extern bool			com_editorActive;		// true if an editor has focus

#ifdef _WIN32
	const char			DMAP_MSGID[] = "DMAPOutput";
	const char			DMAP_DONE[] = "DMAPDone";
	extern HWND			com_hwndMsg;
	extern bool			com_outputMsg;
	extern unsigned int	com_msgID;

	bool FindEditor();
#endif

struct MemInfo_t
{
	idStr			filebase;

	int				total;
	int				assetTotals;

	// memory manager totals
	int				memoryManagerTotal;

	// subsystem totals
	int				gameSubsystemTotal;
	int				renderSubsystemTotal;

	// asset totals
	int				imageAssetsTotal;
	int				modelAssetsTotal;
	int				soundAssetsTotal;
};

struct mpMap_t
{
	mpMap_t& operator=( mpMap_t&& src ) = default;

	void operator=( const mpMap_t& src )
	{
		mapFile = src.mapFile;
		mapName = src.mapName;
		supportedModes = src.supportedModes;
	}

	idStr			mapFile;
	idStr			mapName;
	uint32			supportedModes;
};

static const int	MAX_LOGGED_STATS = 60 * 120;		// log every half second

class idInterpreter;
class idProgram;
class idUserCmdMgr;

struct keyBindings_t
{
	idStr keyboard;
	idStr mouse;
	idStr gamepad;
};

typedef enum
{
	DS_FINISHED,
	DS_RENDER,
	DS_SOUND,
	DS_GAME,
	DS_VERSION
} demoSystem_t;

class idCommon
{
public:
	virtual						~idCommon() {}

	// Initialize everything.
	// if the OS allows, pass argc/argv directly (without executable name)
	// otherwise pass the command line in a single string (without executable name)
	virtual void				Init( int argc, const char* const* argv, const char* cmdline ) = 0;

	// Shuts down everything.
	virtual void				Shutdown() = 0;
	virtual bool				IsShuttingDown() const = 0;

	// Shuts down everything.
	virtual void				Quit() = 0;

	// Returns true if common initialization is complete.
	virtual bool				IsInitialized() const = 0;

	// Called repeatedly as the foreground thread for rendering and game logic.
	virtual void				Frame() = 0;

	// DG: added possibility to *not* release mouse in UpdateScreen(), it fucks up the view angle for screenshots
	// Redraws the screen, handling games, guis, console, etc
	// in a modal manner outside the normal frame loop
	virtual void				UpdateScreen( bool captureToImage, bool releaseMouse = true ) = 0;
	// DG end

	// Updates the pacifier for level loading.
	virtual void				UpdateLevelLoadPacifier() = 0;

	// Checks for and removes command line "+set var arg" constructs.
	// If match is NULL, all set commands will be executed, otherwise
	// only a set with the exact name.
	virtual void				StartupVariable( const char* match ) = 0;

	// Initializes a tool with the given dictionary.
	virtual void				InitTool( const toolFlag_t tool, const idDict* dict, idEntity* entity = NULL ) = 0;

	// Returns true if an editor has focus
	virtual bool				IsToolActive() const = 0;

	// Activates or deactivates a tool.
	virtual void				ActivateTool( bool active ) = 0;

	// Writes the user's configuration to a file
	virtual void				WriteConfigToFile( const char* filename ) = 0;

	// Writes cvars with the given flags to a file.
	virtual void				WriteFlaggedCVarsToFile( const char* filename, int flags, const char* setCmd ) = 0;

	// Debbugger hook to check if a breakpoint has been hit
	virtual void				DebuggerCheckBreakpoint( idInterpreter* interpreter, idProgram* program, int instructionPointer ) = 0;


	// Begins redirection of console output to the given buffer.
	virtual void				BeginRedirect( char* buffer, int buffersize, void ( *flush )( const char* ) ) = 0;

	// Stops redirection of console output.
	virtual void				EndRedirect() = 0;

	// Update the screen with every message printed.
	virtual void				SetRefreshOnPrint( bool set ) = 0;

	// Prints message to the console, which may cause a screen update if com_refreshOnPrint is set.
	virtual void				Printf( VERIFY_FORMAT_STRING const char* fmt, ... ) = 0;

	// Same as Printf, with a more usable API - Printf pipes to this.
	virtual void				VPrintf( const char* fmt, va_list arg ) = 0;

	// Prints message that only shows up if the "developer" cvar is set,
	// and NEVER forces a screen update, which could cause reentrancy problems.
	virtual void				DPrintf( VERIFY_FORMAT_STRING const char* fmt, ... ) = 0;

	// Prints WARNING %s message and adds the warning message to a queue for printing later on.
	virtual void				Warning( VERIFY_FORMAT_STRING const char* fmt, ... ) = 0;

	// Prints WARNING %s message in yellow that only shows up if the "developer" cvar is set.
	virtual void				DWarning( VERIFY_FORMAT_STRING const char* fmt, ... ) = 0;

	// Prints all queued warnings.
	virtual void				PrintWarnings() = 0;

	// Removes all queued warnings.
	virtual void				ClearWarnings( const char* reason ) = 0;

	// Issues a C++ throw. Normal errors just abort to the game loop,
	// which is appropriate for media or dynamic logic errors.
	virtual void				Error( VERIFY_FORMAT_STRING const char* fmt, ... ) ID_INSTANCE_ATTRIBUTE_PRINTF( 1, 2 ) = 0;

	// Fatal errors quit all the way to a system dialog box, which is appropriate for
	// static internal errors or cases where the system may be corrupted.
	virtual void                FatalError( VERIFY_FORMAT_STRING const char* fmt, ... ) ID_INSTANCE_ATTRIBUTE_PRINTF( 1, 2 ) = 0;

	// Returns the language dictionary, which is used for localization.
	virtual idLangDict* 		GetLanguageDictionary() = 0;

	// This is the inverse of StringToKeyNum, used for config files
	virtual const char* 		KeyNumToString( keyNum_t keyNum ) = 0;

	virtual bool				IsKeyDown( int keyNum ) = 0;
	virtual void				ClearStates() = 0;

	virtual void				SetBinding( int keynum, const char* binding ) = 0;
	virtual const char* 		GetBinding( int keyNum ) = 0;

	virtual bool				UnbindBinding( const char* bind ) = 0;
	virtual int					NumBinds( const char* binding ) = 0;
	virtual bool				KeyIsBoundTo( int keyNum, const char* binding ) = 0;

	virtual bool				ExecKeyBinding( int keyNum ) = 0;

	// Returns key bound to the command
	virtual const char* 		KeysFromBinding( const char* bind ) = 0;
	virtual keyBindings_t		KeyBindingsFromBinding( const char* bind, bool firstOnly = false, bool localized = false ) = 0;

	// Returns the binding bound to the key
	virtual const char* 		BindingFromKey( const char* key ) = 0;

	// Directly sample a button.
	virtual int					ButtonState( int key ) = 0;

	// Directly sample a keystate.
	virtual int					KeyState( int key ) = 0;

	// Returns true if a multiplayer game is running.
	// CVars and commands are checked differently in multiplayer mode.
	virtual bool				IsMultiplayer() = 0;
	virtual bool				IsServer() = 0;
	virtual bool				IsClient() = 0;

	// Returns true if the player has ever enabled the console
	virtual bool				GetConsoleUsed() = 0;

	// Returns the rate (in ms between snaps) that we want to generate snapshots
	virtual int					GetSnapRate() = 0;

	virtual void				NetReceiveReliable( int peer, int type, idBitMsg& msg ) = 0;
	virtual void				NetReceiveSnapshot( class idSnapShot& ss ) = 0;
	virtual void				NetReceiveUsercmds( int peer, idBitMsg& msg ) = 0;

	// Processes the given event.
	virtual	bool				ProcessEvent( const sysEvent_t* event ) = 0;

	virtual bool				LoadGame( const char* saveName ) = 0;
	virtual bool				SaveGame( const char* saveName ) = 0;

	virtual idDemoFile* 		ReadDemo() = 0;
	virtual idDemoFile* 		WriteDemo() = 0;

	virtual void				WriteDemoInt( int value ) = 0;
	virtual int					ReadDemoInt( int& var ) = 0;

	virtual idGame* 			Game() = 0;
	virtual idRenderWorld* 		RW() = 0;
	virtual idSoundWorld* 		SW() = 0;
	virtual idSoundWorld* 		MenuSW() = 0;
	virtual idSession* 			Session() = 0;

	virtual void				OnSaveCompleted( idSaveLoadParms& parms ) = 0;
	virtual void				OnLoadCompleted( idSaveLoadParms& parms ) = 0;
	virtual void				OnLoadFilesCompleted( idSaveLoadParms& parms ) = 0;
	virtual void				OnEnumerationCompleted( idSaveLoadParms& parms ) = 0;
	virtual void				OnDeleteCompleted( idSaveLoadParms& parms ) = 0;
	virtual void				TriggerScreenWipe( const char* _wipeMaterial, bool hold ) = 0;

	virtual void				OnStartHosting( idMatchParameters& parms ) = 0;

	virtual int					GetGameFrame() = 0;

	virtual void				InitializeMPMapsModes() = 0;
	virtual const idStrList&	GetModeList() const = 0;
	virtual const idStrList&	GetModeDisplayList() const = 0;
	virtual const idList<mpMap_t>&	GetMapList() const = 0;

	virtual void				ResetPlayerInput( int playerIndex ) = 0;

	virtual void				QueueShowShell() = 0;		// Will activate the shell on the next frame.

	virtual idUserCmdMgr& 		GetUCmdMgr() = 0;

	virtual float				GetEngineHzLatched() = 0;
	virtual int64				GetEngineHzNumerator() = 0;
	virtual int64				GetEngineHzDenominator() = 0;

	// Headless Server
	virtual bool				GetServerDedicated() = 0;
	virtual void				SetServerDedicated( bool dedicated ) = 0;

	virtual void				SetQuitRequested( bool quitRequested ) = 0;

	// RB begin
	virtual void				LoadPacifierInfo( VERIFY_FORMAT_STRING const char* fmt, ... ) = 0;
	virtual void				LoadPacifierProgressTotal( int total ) = 0;
	virtual void				LoadPacifierProgressIncrement( int step ) = 0;
	virtual bool				LoadPacifierRunning() = 0;
	// RB end

	// foresthale 2014-05-30: a special binarize pacifier has to be shown in
	// some cases, which includes filename and ETA information, note that
	// the progress function takes 0-1 float, not 0-100, and can be called
	// very quickly (it will check that enough time has passed when updating)
	virtual void				LoadPacifierBinarizeFilename( const char* filename, const char* reason ) = 0;
	virtual void				LoadPacifierBinarizeInfo( const char* info ) = 0;
	virtual void				LoadPacifierBinarizeMiplevel( int level, int maxLevel ) = 0;
	virtual void				LoadPacifierBinarizeProgress( float progress ) = 0;
	virtual void				LoadPacifierBinarizeEnd() = 0;
	// for images in particular we can measure more accurately this way (to deal with mipmaps)
	virtual void				LoadPacifierBinarizeProgressTotal( int total ) = 0;
	virtual void				LoadPacifierBinarizeProgressIncrement( int step ) = 0;
};

extern idCommon* 		common;

// Returns the msec the frame starts on
ID_INLINE int FRAME_TO_MSEC( int64 frame )
{
	return ( int )( ( frame * common->GetEngineHzNumerator() ) / common->GetEngineHzDenominator() );
}

// Rounds DOWN to the nearest frame
ID_INLINE int MSEC_TO_FRAME_FLOOR( int msec )
{
	return ( int )( ( ( ( int64 )msec * common->GetEngineHzDenominator() ) + ( common->GetEngineHzDenominator() - 1 ) ) / common->GetEngineHzNumerator() );
}

// Rounds UP to the nearest frame
ID_INLINE int MSEC_TO_FRAME_CEIL( int msec )
{
	return ( int )( ( ( ( int64 )msec * common->GetEngineHzDenominator() ) + ( common->GetEngineHzNumerator() - 1 ) ) / common->GetEngineHzNumerator() );
}

// Aligns msec so it starts on a frame bondary
ID_INLINE int MSEC_ALIGN_TO_FRAME( int msec )
{
	return FRAME_TO_MSEC( MSEC_TO_FRAME_CEIL( msec ) );
}

#define ADD_DIALOG( ... ) if( dialogs ) { \
	dialogs->AddDialog( __VA_ARGS__ ); \
}

#define ADD_DYNAMIC_DIALOG( ... ) if( dialogs ) { \
	dialogs->AddDynamicDialog( __VA_ARGS__ ); \
}

#endif /* !__COMMON_H__ */
