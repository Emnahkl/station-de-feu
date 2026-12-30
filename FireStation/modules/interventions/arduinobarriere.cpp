#include "arduinobarriere.h"

#include <QSerialPortInfo>

#include "../../core/portsarduino.h"

ArduinoBarriere::ArduinoBarriere(QObject *parent)
    : QObject(parent)
{
    connect(&m_port, &QSerialPort::readyRead, this, &ArduinoBarriere::lireDonnees);
    connect(&m_port, &QSerialPort::errorOccurred, this, &ArduinoBarriere::erreurPort);

    // Tant que l'Arduino n'est pas connecté, on réessaie toutes les 3 secondes
    m_reconnexion.setInterval(3000);
    connect(&m_reconnexion, &QTimer::timeout, this, [this]() {
        if (!m_port.isOpen())
            connecter();
    });
    m_reconnexion.start();

    // Plusieurs Arduino possibles sur le PC : la carte ouverte doit envoyer « PRET » en moins de 6 s
    m_verification.setSingleShot(true);
    m_verification.setInterval(6000);
    connect(&m_verification, &QTimer::timeout, this, [this]() {
        if (m_port.isOpen() && !m_verifie) {
            const QString nom = m_port.portName();
            PortsArduino::identifier(nom, PortsArduino::Inconnue);
            emit information(tr("%1 ne répond pas comme la barrière (pas de « PRET ») : autre port essayé.").arg(nom));
            deconnecter();
        }
    });
}

ArduinoBarriere::~ArduinoBarriere()
{
    if (m_port.isOpen()) {
        PortsArduino::rendre(m_port.portName(), PortsArduino::Barriere);
        m_port.close();
    }
}

// -------------------------------------------------------------------- Détection du port COM
QString ArduinoBarriere::chercherPort()
{
    // Arduino officiel, clone CH340, FTDI ou CP210x, en ignorant les cartes déjà reconnues
    // comme la maquette flamme ou le lecteur RFID (elles peuvent être branchées sur le même PC)
    return PortsArduino::prochainPort(PortsArduino::Barriere);
}

// -------------------------------------------------------------------- Connexion
void ArduinoBarriere::connecter()
{
    if (m_port.isOpen())
        return;
    const QString nom = chercherPort();
    if (nom.isEmpty()) {
        if (m_derniereErreur != "absent") {
            m_derniereErreur = "absent";
            emit etatConnexion(false, QString());
            emit information(tr("Arduino non détecté : vérifiez le câble USB."));
        }
        return;
    }

    m_port.setPortName(nom);
    m_port.setBaudRate(QSerialPort::Baud9600);     // même vitesse que Serial.begin(9600)
    m_port.setDataBits(QSerialPort::Data8);
    m_port.setParity(QSerialPort::NoParity);
    m_port.setStopBits(QSerialPort::OneStop);
    m_port.setFlowControl(QSerialPort::NoFlowControl);

    if (!m_port.open(QIODevice::ReadWrite)) {
        const QString cle = "ouverture:" + nom;
        if (m_derniereErreur != cle) {
            m_derniereErreur = cle;
            emit etatConnexion(false, nom);
            if (m_port.error() == QSerialPort::PermissionError)
                emit information(tr("%1 est déjà utilisé par un autre programme : fermez le Moniteur série "
                                    "d'Arduino IDE.").arg(nom));
            else
                emit information(tr("Impossible d'ouvrir %1 : %2").arg(nom, m_port.errorString()));
        }
        return;
    }

    // DTR actif : l'Arduino redémarre et envoie « PRET » quand il est prêt
    PortsArduino::prendre(nom, PortsArduino::Barriere);
    m_verifie = false;
    m_verification.start();
    m_port.setDataTerminalReady(true);
    m_tampon.clear();
    m_derniereErreur.clear();
    emit etatConnexion(true, nom);
    emit information(tr("Connecté à l'Arduino sur %1, en attente de « PRET »…").arg(nom));
}

void ArduinoBarriere::deconnecter()
{
    if (!m_port.isOpen())
        return;
    const QString nom = m_port.portName();
    m_verification.stop();
    m_verifie = false;
    PortsArduino::rendre(nom, PortsArduino::Barriere);
    m_port.close();
    m_tampon.clear();
    emit etatConnexion(false, nom);
}

void ArduinoBarriere::erreurPort(QSerialPort::SerialPortError erreur)
{
    // ResourceError = câble USB débranché pendant que le port était ouvert
    if (erreur == QSerialPort::ResourceError && m_port.isOpen()) {
        emit information(tr("Communication perdue avec l'Arduino (%1).").arg(m_port.portName()));
        deconnecter();
    }
}

// -------------------------------------------------------------------- Réception
void ArduinoBarriere::lireDonnees()
{
    m_tampon += m_port.readAll();
    int fin;
    while ((fin = m_tampon.indexOf('\n')) >= 0) {           // une ligne complète est arrivée
        const QString ligne = QString::fromLatin1(m_tampon.left(fin)).trimmed();
        m_tampon.remove(0, fin + 1);
        if (!ligne.isEmpty())
            traiterLigne(ligne);
    }
    if (m_tampon.size() > 256)                              // protection : jamais de ligne aussi longue
        m_tampon.clear();
}

void ArduinoBarriere::traiterLigne(const QString &ligne)
{
    // Quelle carte parle ? (maquette flamme, barrière ou lecteur RFID)
    const PortsArduino::Carte carte = PortsArduino::carteDepuisLigne(ligne);
    if (carte != PortsArduino::Inconnue) {
        PortsArduino::identifier(m_port.portName(), carte);
        if (carte != PortsArduino::Barriere) {
            emit information(tr("%1 est la carte « %2 » : ce n'est pas la barrière, autre port essayé.")
                                 .arg(m_port.portName(), PortsArduino::nom(carte)));
            deconnecter();
            return;
        }
        if (!m_verifie) {
            m_verifie = true;
            m_verification.stop();
        }
    }
    if (!m_verifie)
        return;

    if (ligne == "PRET") {
        emit saisieChangee(QString());
        emit information(tr("Arduino prêt : saisissez le numéro de l'intervention puis #."));
    }
    else if (ligne.startsWith("ID:")) {
        bool ok = false;
        const int id = ligne.mid(3).toInt(&ok);
        if (ok && id > 0) {
            emit demandeDepart(id);
        } else {
            emit information(tr("Identifiant reçu invalide (%1) : départ refusé.").arg(ligne.mid(3)));
            envoyerReponse(false);
        }
    }
    else if (ligne.startsWith("INFO:")) {
        const QString texte = ligne.mid(5);
        if (texte.startsWith("Saisie : "))
            emit saisieChangee(texte.mid(9));               // « Saisie : 12 » -> « 12 »
        else if (texte.startsWith("Saisie effacee"))
            emit saisieChangee(QString());
        else
            emit information(tr("Arduino : %1").arg(texte));
    }
    // les caractères parasites du redémarrage de la carte sont ignorés
}

// -------------------------------------------------------------------- Envoi
void ArduinoBarriere::envoyerReponse(bool autorise)
{
    if (!m_port.isOpen())
        return;
    m_port.write(autorise ? "AUTORISE\n" : "REFUSE\n");
    m_port.flush();
}
