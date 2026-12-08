#pragma once

#include <juce_core/juce_core.h>

// Starting RigBench when Windows logs in, and having Windows restart it after a crash or hang (README section 61).
// Opt-in (Setup > Start-up), off by default. Windows only: on other systems every call does nothing and
// supported() is false.
//
// The smallest approach that needs no second program:
//  - start at login: a value "RigBench" under HKEY_CURRENT_USER\...\CurrentVersion\Run, holding the path of this
//    RigBench.exe in quotes (no administrator rights needed; removed again when the switch is turned off);
//  - restart after a crash or hang: Windows' own Application Restart (RegisterApplicationRestart in kernel32).
//    Windows restarts the app with "--restarted" after a crash or a hang, but only if it had been running for at
//    least 60 seconds, so a crash at startup cannot loop. Not after a Windows update or reboot (those flags are set).
//
// THE WINDOWS BRANCH IS NOT COMPILED BY THE CHECKS HERE (they run on Linux); it is checked by the Windows build.
namespace autostart
{
    constexpr const char* restartedFlag = "--restarted";

#if JUCE_WINDOWS
    namespace detail
    {
        // Declared here rather than including <windows.h> (which clashes with names in JUCE code). The types are
        // those of the Windows SDK: HRESULT = long, PCWSTR = const wchar_t*, DWORD = unsigned long.
        extern "C" __declspec (dllimport) long __stdcall RegisterApplicationRestart (const wchar_t* commandLine, unsigned long flags);
        extern "C" __declspec (dllimport) long __stdcall UnregisterApplicationRestart();

        constexpr unsigned long restartNoPatch = 4, restartNoReboot = 8;   // RESTART_NO_PATCH, RESTART_NO_REBOOT

        inline juce::String runKey() { return "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\RigBench"; }

        inline juce::String exeCommand()
        {
            return juce::File::getSpecialLocation (juce::File::currentExecutableFile).getFullPathName().quoted();
        }
    }

    inline bool supported() { return true; }

    // Writes (or removes) the Run value. The path is rewritten every start while on, so a rebuilt or moved exe is
    // still the one started.
    inline bool setStartAtLogin (bool on)
    {
        if (on)
            return juce::WindowsRegistry::setValue (detail::runKey(), detail::exeCommand());

        return ! juce::WindowsRegistry::valueExists (detail::runKey()) || juce::WindowsRegistry::deleteValue (detail::runKey());
    }

    inline bool setRestartAfterCrash (bool on)
    {
        if (on)
            return detail::RegisterApplicationRestart (juce::String (restartedFlag).toWideCharPointer(),
                                                       detail::restartNoPatch | detail::restartNoReboot) == 0;   // S_OK
        detail::UnregisterApplicationRestart();
        return true;
    }
#else
    inline bool supported() { return false; }
    inline bool setStartAtLogin (bool) { return false; }
    inline bool setRestartAfterCrash (bool) { return false; }
#endif

    // Both at once, as the one switch on the Setup tab does. False if either could not be set.
    inline bool apply (bool on)
    {
        const bool login = setStartAtLogin (on);
        const bool restart = setRestartAfterCrash (on);
        return login && restart;
    }

    // This start was Windows restarting the app after a crash or hang.
    inline bool wasRestartedByWindows()
    {
        return juce::JUCEApplicationBase::getCommandLineParameters().contains (restartedFlag);
    }
}
