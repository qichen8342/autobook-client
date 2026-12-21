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
#ifndef CRASHHANDLER_H
#define CRASHHANDLER_H

namespace CrashHandler {

/**
 * @brief Installs a process-wide unhandled-exception filter (Windows SEH).
 *
 * A true crash (access violation, stack overflow, etc.) happens below the
 * level C++ exceptions or Qt's event loop can safely catch -- the process
 * state is no longer trustworthy, so the only safe action is to exit. This
 * makes that exit graceful instead of a silent disappearance: it writes a
 * minidump (via DbgHelp's MiniDumpWriteDump) next to the executable, under
 * a "crashdumps" folder, then shows a plain Win32 MessageBoxW (not a Qt
 * dialog -- Qt's own state may be part of what crashed) telling the user
 * where the report was saved, before terminating.
 *
 * Call this once, as early as possible in main() -- before constructing
 * QApplication, so it also covers a crash during Qt's own startup.
 */
void install();

}

#endif // CRASHHANDLER_H
