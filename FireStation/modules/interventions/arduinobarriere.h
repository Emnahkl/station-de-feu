#ifndef ARDUINOBARRIERE_H
#define ARDUINOBARRIERE_H

#include <QByteArray>
#include <QObject>
#include <QSerialPort>
#include <QTimer>

// =====================================================================================
//  Scénario Arduino AA4 – liaison série (USB) avec la barrière de la caserne
//
//  Protocole (une ligne = un message terminé par \n, 9600 bauds) :
//    Arduino -> Qt : PRET            (au démarrage de la carte)
//                    ID:<numéro>     (demande de départ après la touche #)
//                    INFO:<texte>    (information : saisie en cours, barrière refermée...)
//    Qt -> Arduino : AUTORISE / REFUSE
//
//  La classe ne connaît pas Oracle : elle transforme les lignes reçues en signaux
//  et envoie la réponse qu'on lui donne. La décision est prise par DepartCamion.
// =====================================================================================
class ArduinoBarriere : public QObject
{
    Q_OBJECT

public:
    explicit ArduinoBarriere(QObject *parent = nullptr);
    ~ArduinoBarriere();

    bool    estConnecte() const { return m_port.isOpen(); }
    QString nomPort() const     { return m_port.portName(); }

    // Envoie AUTORISE ou REFUSE à l'Arduino
    void envoyerReponse(bool autorise);

    // Port COM de l'Arduino (Arduino officiel, clone CH340 ou FTDI) ; vide si aucun
    static QString chercherPort();

public slots:
    void connecter();               // cherche le port et l'ouvre (appelé aussi toutes les 3 s si déconnecté)
    void deconnecter();

signals:
    void etatConnexion(bool connecte, const QString &port);
    void saisieChangee(const QString &saisie);      // chiffres tapés au clavier ("" = effacé)
    void demandeDepart(int idIntervention);         // l'utilisateur a validé avec #
    void information(const QString &texte);         // messages à afficher dans le journal

private slots:
    void lireDonnees();
    void erreurPort(QSerialPort::SerialPortError erreur);

private:
    void traiterLigne(const QString &ligne);

    QSerialPort m_port;
    QByteArray  m_tampon;           // octets reçus qui ne forment pas encore une ligne complète
    QTimer      m_reconnexion;      // essaie de se reconnecter quand la carte est débranchée
    QTimer      m_verification;     // la carte ouverte doit dire « PRET » (sinon : maquette flamme / RFID)
    bool        m_verifie = false;
    QString     m_derniereErreur;   // évite de répéter le même message toutes les 3 s
};

#endif // ARDUINOBARRIERE_H
