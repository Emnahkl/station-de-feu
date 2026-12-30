#ifndef PORTSARDUINO_H
#define PORTSARDUINO_H

// =====================================================================================
//  Plusieurs cartes Arduino sur le même PC (ou une seule) : chaque module de l'application
//  ne garde QUE la carte qui lui envoie sa bannière de démarrage.
//
//    Maquette flamme   (Interventions) : « READY »      (puis FLAMME:, POMPE, FIN, TIMEOUT, RELANCE)
//    Barrière AA4      (Interventions) : « PRET »       (puis ID:, INFO:)
//    Badges RFID       (Employés)      : « RFID_PRET »  (puis UID:)
//
//  Quand un module ouvre un port, la carte redémarre (DTR) et envoie sa bannière en ~1 s.
//  Si c'est la carte d'un autre module, il la rend et ne la rouvre plus : le bon module la prend.
// =====================================================================================

#include <QString>
#include <QStringList>

namespace PortsArduino {

enum Carte { Inconnue = 0, Flamme, Barriere, Rfid };

QString nom(Carte c);                            // « maquette flamme », « barrière », « badges RFID »
Carte   carteDepuisLigne(const QString &ligne);  // reconnaît la carte d'après une ligne reçue
QStringList portsArduino();                      // ports USB-série qui ressemblent à un Arduino

// Prochain port à essayer pour ce module : pas pris par un autre module, pas reconnu comme
// une autre carte, pas « muet » depuis moins d'une minute. Vide si aucun.
QString prochainPort(Carte moi);

void prendre(const QString &port, Carte moi);    // le module ouvre ce port
void rendre(const QString &port, Carte moi);     // le module ferme ce port
void identifier(const QString &port, Carte c);   // la carte branchée sur ce port est connue
Carte identite(const QString &port);

} // namespace PortsArduino

#endif // PORTSARDUINO_H
