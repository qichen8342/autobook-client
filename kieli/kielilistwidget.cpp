/*
   Copyright (C) 2019 Arto Hyvättinen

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
#include "kielilistwidget.h"

#include "monikielinen.h"
#include "kielet.h"

KieliListWidget::KieliListWidget(QWidget *parent) :
    QListWidget(parent)
{
    lataa(Monikielinen());
}

void KieliListWidget::naytaVainLaskukielet()
{
    rajattu_ = true;
    lataa(alkuperainen_);
}

QString KieliListWidget::perusKoodi(const QString &koodi)
{
    const QString k = koodi.toLower();
    return (k == "cn" || k.startsWith("zh")) ? QStringLiteral("zh") : k.left(2);
}

void KieliListWidget::lataa(const AbstraktiMonikielinen &monikielinen)
{
    clear();
    alkuperainen_ = Monikielinen(monikielinen.map());
    const QString uiKieli = perusKoodi(Kielet::instanssi()->uiKieli());
    for( const Kieli& kieli : Kielet::instanssi()->kielet()) {
        const QString koodi = perusKoodi(kieli.lyhenne());
        if( rajattu_ && koodi != "fi" && koodi != "sv" && koodi != "en" && koodi != uiKieli)
            continue;
        QString kaannos = monikielinen.kaannos(kieli.lyhenne());
        QListWidgetItem* item = new QListWidgetItem( QIcon(kieli.lippu()), kaannos , this  );
        item->setData(Qt::UserRole, kieli.lyhenne());
        item->setFlags( Qt::ItemIsEnabled | Qt::ItemIsEditable);
    }
}

Monikielinen KieliListWidget::tekstit() const
{
    // Näkymättömät kielet säilytetään sellaisinaan, näkyvät otetaan listasta
    Monikielinen data;
    if( rajattu_ ) {
        QMap<QString,bool> naytetyt;
        for(int i=0; i < count(); i++)
            naytetyt.insert( item(i)->data(Qt::UserRole).toString(), true);
        const QVariantMap vanhat = alkuperainen_.map();
        for( auto it = vanhat.constBegin(); it != vanhat.constEnd(); ++it)
            if( !naytetyt.contains(it.key()) && !it.value().toString().isEmpty())
                data.aseta(it.value().toString(), it.key());
    }
    for(int i=0; i < count(); i++) {
        QListWidgetItem *wi = item(i);
        if( !wi->text().isEmpty() )
            data.aseta(wi->text(), wi->data(Qt::UserRole).toString());
    }
    return data;
}
