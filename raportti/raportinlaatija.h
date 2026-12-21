#ifndef RAPORTINLAATIJA_H
#define RAPORTINLAATIJA_H

#include <QObject>
#include <QString>

// ⚠️ 只做前置声明；不要在头里包含它们，避免循环展开
class RaporttiValinnat;
class RaportinKirjoittaja;
class LaatijanRaportti;

class RaportinLaatija : public QObject
{
    Q_OBJECT
public:
    explicit RaportinLaatija(QObject *parent = nullptr);

    // 启动报表生成；实现里读取 RaporttiValinnat::Kieli → kielikoodi_
    void laadi(const RaporttiValinnat& valinnat);

    // 报表生命周期回调
    void valmis(LaatijanRaportti* raportti);
    void tyhja(LaatijanRaportti* raportti);

    // 统一翻译接口：优先用当前报表语言 kielikoodi_
    QString kaanna(const QString& avain) const;

    // 子类读取当前报表语言
    QString kielikoodi() const { return kielikoodi_; }

signals:
    void raporttiValmis(const RaportinKirjoittaja& kirjoittaja, const RaporttiValinnat& valinnat);
    void tyhjaRaportti(const RaporttiValinnat& valinnat);

private:
    // 本次报表语言代码（由 RaporttiValinnat::Kieli 设置；空则回退 Kielet::nykyinen()）
    QString kielikoodi_;
};

#endif // RAPORTINLAATIJA_H
