/*
   Copyright (C) 2026 AutoBook Oy

   This program is free software: you can redistribute it and/or modify
   it under the terms of the GNU General Public License as published by
   the Free Software Foundation, either version 3 of the License, or
   (at your option) any later version.
*/
#ifndef OPENSOURCELISENSSIDIALOGI_H
#define OPENSOURCELISENSSIDIALOGI_H

#include <QDialog>

/**
 * @brief Open-source licence / copyright dialog.
 *
 * Holds the full, unabridged copyright + GPLv3 notice that used to sit on the
 * start page. The welcome page now shows only a short summary and opens this
 * dialog when the user asks to read the complete licence.
 */
class OpenSourceLisenssiDialogi : public QDialog
{
    Q_OBJECT
public:
    explicit OpenSourceLisenssiDialogi(QWidget* parent = nullptr);
};

#endif // OPENSOURCELISENSSIDIALOGI_H
