/*
   Copyright (C) 2017 Arto Hyvättinen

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

#include "kitupiikkisivu.h"

#include <QSizePolicy>

KitupiikkiSivu::KitupiikkiSivu(QWidget *parent) : QWidget(parent)
{
    // A page must not dictate the minimum size of the shared stacked host.
    // Its layout is responsible for reflowing inside the available viewport.
    setMinimumSize(0, 0);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
}

bool KitupiikkiSivu::poistuSivulta(int /* minne */)
{
    return true;
}
