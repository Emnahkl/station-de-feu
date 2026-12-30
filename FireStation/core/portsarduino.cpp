#include "portsarduino.h"

#include <QDateTime>
#include <QMap>
#include <QSerialPortInfo>

namespace PortsArduino {

namespace {
QMap<QString, Carte> g_pris;                          // port -> module qui l'a ouvert
struct Identite { Carte carte = Inconnue; QDateTime quand; };
QMap<QString, Identite> g_identite;                   // port -> carte reconnue (ou muette)
const int kMuetSecondes = 60;                         // une carte muette est réessayée après 1 min

bool ressembleArduino(const QSerialPortInfo &p)
{
    const quint16 vid = p.hasVendorIdentifier() ? p.vendorIdentifier() : 0;
    if (vid == 0x2341 || vid == 0x2A03 || vid == 0x1A86 || vid == 0x0403 || vid == 0x10C4)
        return true;                                  // Arduino, clone CH340, FTDI, CP210x
    const QString d = (p.description() + " " + p.manufacturer()).toLower();
    return d.contains("arduino") || d.contains("ch340") || d.contains("ch341") || d.contains("usb-serial")
        || d.contains("usb serial") || d.contains("cp210") || d.contains("ftdi");
}
} // namespace

QString nom(Carte c)
{
    switch (c) {
    case Flamme:   return QStringLiteral("maquette flamme");
    case Barriere: return QStringLiteral("barrière (clavier)");
    case Rfid:     return QStringLiteral("badges RFID");
    default:       return QStringLiteral("inconnue");
    }
}

Carte carteDepuisLigne(const QString &ligne)
{
    const QString l = ligne.trimmed().toUpper();
    if (l.startsWith("RFID") || l.startsWith("UID:"))
        return Rfid;
    if (l == "READY" || l.startsWith("FLAMME:") || l == "RELANCE" || l == "POMPE" || l == "FIN" || l == "TIMEOUT")
        return Flamme;
    if (l == "PRET" || l.startsWith("ID:") || l.startsWith("INFO:"))
        return Barriere;
    return Inconnue;
}

QStringList portsArduino()
{
    QStringList l;
    const QList<QSerialPortInfo> ports = QSerialPortInfo::availablePorts();
    for (const QSerialPortInfo &p : ports)
        if (ressembleArduino(p))
            l << p.portName();
    // ports débranchés : on oublie ce qu'on savait d'eux
    for (const QString &k : g_identite.keys())
        if (!l.contains(k))
            g_identite.remove(k);
    return l;
}

QString prochainPort(Carte moi)
{
    const QStringList ports = portsArduino();
    QString inconnu;
    for (const QString &p : ports) {
        if (g_pris.contains(p) && g_pris.value(p) != moi)
            continue;                                  // déjà ouvert par un autre module
        const Identite id = g_identite.value(p);
        if (id.quand.isValid()) {
            if (id.carte == moi)
                return p;                              // déjà reconnue comme ma carte : priorité
            if (id.carte != Inconnue)
                continue;                              // carte d'un autre module
            if (id.quand.secsTo(QDateTime::currentDateTime()) < kMuetSecondes)
                continue;                              // muette il y a peu : on attend
        }
        if (inconnu.isEmpty())
            inconnu = p;
    }
    return inconnu;
}

void prendre(const QString &port, Carte moi) { if (!port.isEmpty()) g_pris.insert(port, moi); }

void rendre(const QString &port, Carte moi)
{
    if (g_pris.value(port, Inconnue) == moi)
        g_pris.remove(port);
}

void identifier(const QString &port, Carte c)
{
    if (port.isEmpty()) return;
    Identite id;
    id.carte = c;
    id.quand = QDateTime::currentDateTime();
    g_identite.insert(port, id);
}

Carte identite(const QString &port) { return g_identite.value(port).carte; }

} // namespace PortsArduino
