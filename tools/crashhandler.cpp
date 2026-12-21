/*
   Copyright (C) 2026 AutoBook Oy

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.

   This program is distributed in the hope that it will be useful,
   but WITHOUT ANY WARRANTY; without even the implied warranty of
   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
   GNU General Public License for more details.

   You should have received a copy of the GNU General Public License
   along with this program. If not, see <http://www.gnu.org/licenses/>.
*/
#include "crashhandler.h"

#include <windows.h>
#include <dbghelp.h>
#include <shlwapi.h>
#include <cwchar>

namespace {

// Deliberately plain WinAPI, not Qt, throughout this file: by the time the
// unhandled-exception filter runs, Qt's own internal state (event loop,
// object tree, translators) may be exactly what crashed, so this must not
// depend on any of it still working.

void kirjoitaHakemistoPolku(wchar_t* puskuri, DWORD puskurinKoko)
{
    GetModuleFileNameW(nullptr, puskuri, puskurinKoko);
    PathRemoveFileSpecW(puskuri);
    wcscat_s(puskuri, puskurinKoko, L"\\crashdumps");
    CreateDirectoryW(puskuri, nullptr);
}

LONG WINAPI kasitteleKaatuminen(EXCEPTION_POINTERS* poikkeustiedot)
{
    wchar_t hakemisto[MAX_PATH] = {0};
    kirjoitaHakemistoPolku(hakemisto, MAX_PATH);

    SYSTEMTIME aika;
    GetLocalTime(&aika);

    wchar_t dumpPolku[MAX_PATH] = {0};
    swprintf_s(dumpPolku, MAX_PATH, L"%s\\AutoBook-%04d%02d%02d-%02d%02d%02d.dmp",
               hakemisto, aika.wYear, aika.wMonth, aika.wDay,
               aika.wHour, aika.wMinute, aika.wSecond);

    HANDLE tiedosto = CreateFileW(dumpPolku, GENERIC_WRITE, 0, nullptr,
                                   CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if( tiedosto != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mdei;
        mdei.ThreadId = GetCurrentThreadId();
        mdei.ExceptionPointers = poikkeustiedot;
        mdei.ClientPointers = FALSE;

        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), tiedosto,
                           MiniDumpNormal, poikkeustiedot ? &mdei : nullptr,
                           nullptr, nullptr);
        CloseHandle(tiedosto);
    }

    // Plain MessageBoxW, not QMessageBox: Qt's own GUI thread/state may be
    // part of what just crashed, so this must not touch Qt at all.
    wchar_t viesti[MAX_PATH + 256];
    swprintf_s(viesti, MAX_PATH + 256,
               L"AutoBook kohtasi odottamattoman virheen ja joutuu sulkeutumaan.\n\n"
               L"Virheraportti tallennettiin tiedostoon:\n%s\n\n"
               L"AutoBook encountered an unexpected error and must close.\n"
               L"A crash report was saved to the file above.",
               dumpPolku);
    MessageBoxW(nullptr, viesti, L"AutoBook", MB_OK | MB_ICONERROR | MB_TASKMODAL);

    return EXCEPTION_EXECUTE_HANDLER;
}

} // namespace

namespace CrashHandler {

void install()
{
    SetUnhandledExceptionFilter(kasitteleKaatuminen);
}

}
